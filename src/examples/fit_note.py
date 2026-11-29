"""Fits additive synthesis to a recording of one note, and writes the stages
to .wav files to compare by ear:

    1_steady            harmonics at constant volumes, as an organ pipe
    2_harmonics         each harmonic's volume, and the pitch, over time
    3_harmonics_noise   with filtered noise for the bow and the attack
    4_ga_steady         as 1, the volumes found by a genetic algorithm
    5_ga_harmonics      as 2, the volumes found by it every 50 ms
    6_ga_harmonics_noise  as 3, with the volumes of 5
    7_harmonics_50ms    as 2, its volumes and pitch every 50 ms
    8_harmonics_50ms_noise  with the noise of 3
    9_harmonics_50ms_coarse_noise  with noise in up to 16 bands every 50 ms

Stages 1 to 3 and 7 to 9 measure each harmonic directly.  The genetic algorithm
searches for the volumes whose spectrum matches the recording's, and is given
the measured pitch.

    bazel run //src/examples:fit_note -- note.aif samples/fit/note
"""

import argparse
import dataclasses
import os

import numpy as np

import Nsound as ns

# The seconds between the values a harmonic's volume and the pitch are kept at.
FRAME_SECONDS = 0.01
# The highest harmonic fitted: this many, and below this part of the sample rate.
MOST_HARMONICS = 90
HIGHEST_FREQUENCY = 0.45
# The range of notes, in Hz.
LOWEST_PITCH = 55.0
HIGHEST_PITCH = 1000.0
# The periods of the note a harmonic's volume is measured over.  A Hann window
# of 4 periods passes one harmonic and none of the others.
PERIODS = 4
# The sound is where it is within this many dB of its loudest, and steady where
# within the second.
SOUND_DB = 45.0
STEADY_DB = 10.0
# The noise's spectrum: its window and step in samples, and bands.
NOISE_SIZE = 1024
NOISE_STEP = 256
NOISE_BANDS = 48
# The coarser table: the seconds between its volumes, pitch and noise powers,
# and its noise bands.
COARSE_SECONDS = 0.05
COARSE_BANDS = 16
# The fade at the ends of a steady tone.
FADE_SECONDS = 0.05

# The genetic algorithm: its window in samples, the seconds between the
# volumes it finds over time, the children in a generation, the generations for
# the first fit and for each one after, and a mutation's size.  Like fit-spec,
# a weight below SMALLEST_WEIGHT is 0, here 60 dB down rather than 40.
GA_SIZE = 4096
GA_SECONDS = 0.05
GA_CHILDREN = 64
GA_FIRST_GENERATIONS = 4000
GA_GENERATIONS = 400
GA_STEP = 0.5
SMALLEST_WEIGHT = 0.001


@dataclasses.dataclass
class Analysis:
    """What was measured in a note."""

    sample_rate: float
    pitch: np.ndarray       # Hz at each sample
    phase: np.ndarray       # the fundamental's, in radians, at each sample
    # Each harmonic's complex volume at each sample, [harmonic, sample]: its
    # magnitude, and how far its phase is from the fundamental's multiple.
    harmonics: np.ndarray
    steady: slice           # the samples near full volume

    def volumes(self) -> np.ndarray:
        """Returns each harmonic's volume at each sample."""
        return np.abs(self.harmonics)

    def exact(self) -> np.ndarray:
        """Returns the sum of the harmonics as measured, sample by sample."""
        total = np.zeros(len(self.phase))

        for k, harmonic in enumerate(self.harmonics, 1):
            total += np.real(harmonic * np.exp(1j * k * self.phase))

        return total

    def detune(self) -> np.ndarray:
        """Returns each harmonic's cents from a multiple of the pitch, over the
        steady part.
        """
        cents = []

        for k, harmonic in enumerate(self.harmonics, 1):
            turned = np.unwrap(np.angle(harmonic[self.steady]))
            slope = np.polyfit(np.arange(len(turned)), turned, 1)[0]
            offset = slope * self.sample_rate / (2.0 * np.pi)
            frequency = k * np.median(self.pitch[self.steady])
            cents.append(1200.0 * np.log2(1.0 + offset / frequency))

        return np.array(cents)


def loudness(sound: np.ndarray, step: int) -> np.ndarray:
    """Returns the RMS in dB of each step samples."""
    n = len(sound) // step
    power = np.mean(sound[:n * step].reshape(n, step) ** 2, axis=1)

    return 10.0 * np.log10(power + 1e-20)


def span(sound: np.ndarray, sample_rate: float, below: float) -> slice:
    """Returns the samples from the first to the last within below dB of the
    loudest.
    """
    step = int(FRAME_SECONDS * sample_rate)
    level = loudness(sound, step)
    loud = np.nonzero(level > level.max() - below)[0]

    return slice(loud[0] * step, (loud[-1] + 1) * step)


def spectrum(
    sound: np.ndarray, center: int, size: int, pad: int = 1
) -> np.ndarray:
    """Returns the magnitudes of the size samples around center in a Hann
    window, silence past the ends, in pad times as many bins.
    """
    part = np.zeros(size)
    start = center - size // 2
    low = max(0, start)
    high = min(len(sound), start + size)
    part[low - start:high - start] = sound[low:high]

    return np.abs(np.fft.rfft(part * np.hanning(size), pad * size))


def first_pitch(sound: np.ndarray, sample_rate: float) -> float:
    """Returns about the note's pitch in Hz, from the steady part's period."""
    steady = sound[span(sound, sample_rate, STEADY_DB)]
    size = min(len(steady), int(0.2 * sample_rate))
    start = (len(steady) - size) // 2
    part = steady[start:start + size]

    shortest = int(sample_rate / HIGHEST_PITCH)
    longest = int(sample_rate / LOWEST_PITCH) + 2

    power = np.abs(np.fft.rfft(part, 2 * size)) ** 2
    # How alike the sound is to itself a lag later, evened for the overlap.
    alike = np.fft.irfft(power)[:longest] / (size - np.arange(longest))

    peaks = [
        lag for lag in range(shortest, longest - 1)
        if alike[lag - 1] <= alike[lag] > alike[lag + 1]]
    best = max(alike[lag] for lag in peaks)
    # The shortest period nearly as good: its multiples are as good.
    lag = next(lag for lag in peaks if alike[lag] > 0.9 * best)

    before, at, after = alike[lag - 1:lag + 2]
    lag += 0.5 * (before - after) / (before - 2.0 * at + after)

    return sample_rate / lag


def track_pitch(
    sound: np.ndarray, sample_rate: float, pitch: float
) -> np.ndarray:
    """Returns the pitch in Hz at each sample, from the lower harmonics'
    frequencies near pitch.
    """
    size = int(16 * sample_rate / pitch)
    pad = 8
    bin_hz = sample_rate / (pad * size)
    step = int(FRAME_SECONDS * sample_rate)
    centers = np.arange(0, len(sound), step)
    found = []

    for center in centers:
        magnitudes = spectrum(sound, center, size, pad)
        total = 0.0
        weights = 0.0

        for k in range(1, 11):
            low = int((k - 0.25) * pitch / bin_hz)
            high = int((k + 0.25) * pitch / bin_hz) + 1

            if high >= len(magnitudes) - 1:
                break

            i = low + int(np.argmax(magnitudes[low:high]))
            before, at, after = np.log(magnitudes[i - 1:i + 2] + 1e-12)
            curve = before - 2.0 * at + after
            offset = 0.5 * (before - after) / curve if curve < 0.0 else 0.0
            weight = magnitudes[i] ** 2
            total += weight * (i + offset) * bin_hz / k
            weights += weight

        found.append(total / weights if weights else pitch)

    found = np.array(found)

    # Where the note is quiet, its pitch is the nearest loud part's.
    level = loudness(
        np.pad(sound, (0, len(centers) * step - len(sound))), step)
    loud = (level > level.max() - 30.0) & (np.abs(found / pitch - 1) < 0.05)

    return np.interp(np.arange(len(sound)), centers[loud], found[loud])


def smooth(values: np.ndarray, window: np.ndarray) -> np.ndarray:
    """Returns values convolved with window, centered, as long as values."""
    size = 1

    while size < len(values) + len(window):
        size *= 2

    out = np.fft.ifft(np.fft.fft(values, size) * np.fft.fft(window, size))
    start = len(window) // 2

    return out[start:start + len(values)]


def analyze(sound: np.ndarray, sample_rate: float) -> Analysis:
    """Measures a recording of one note."""
    pitch = track_pitch(sound, sample_rate, first_pitch(sound, sample_rate))
    phase = 2.0 * np.pi * np.cumsum(pitch) / sample_rate
    steady = span(sound, sample_rate, STEADY_DB)
    middle = np.median(pitch[steady])

    n_harmonics = min(
        MOST_HARMONICS, int(HIGHEST_FREQUENCY * sample_rate / middle))

    window = np.hanning(round(PERIODS * sample_rate / middle) + 1)
    window /= window.sum()

    # Shifting a harmonic to 0 Hz and smoothing leaves its volume, twice over.
    harmonics = np.array([
        2.0 * smooth(sound * np.exp(-1j * k * phase), window)
        for k in range(1, n_harmonics + 1)])

    return Analysis(sample_rate, pitch, phase, harmonics, steady)


def synthesize(
    sample_rate: float,
    times: np.ndarray,
    pitches: np.ndarray,
    volumes: np.ndarray,
    phases: np.ndarray,
    n_samples: int,
) -> np.ndarray:
    """Returns the note a table describes: the pitch in Hz and each harmonic's
    volume, [harmonic, frame], at the frames' times in samples, ramping between
    them, and each harmonic's phase.
    """
    at = np.arange(n_samples)
    turned = 2.0 * np.pi * np.cumsum(
        np.interp(at, times, pitches)) / sample_rate
    total = np.zeros(n_samples)

    for k, (volume, phase) in enumerate(zip(volumes, phases), 1):
        total += np.interp(at, times, volume) * np.cos(k * turned + phase)

    return total


def steady_tone(
    analysis: Analysis, volumes: np.ndarray, phases: np.ndarray
) -> np.ndarray:
    """Returns a tone of constant volumes and pitch where the note sounds near
    full volume, faded in and out, silent around it.
    """
    n_samples = len(analysis.phase)
    start, stop = analysis.steady.start, analysis.steady.stop
    fade = int(FADE_SECONDS * analysis.sample_rate)
    times = np.array([start, start + fade, stop - fade, stop])
    shape = np.array([0.0, 1.0, 1.0, 0.0])
    pitch = np.median(analysis.pitch[analysis.steady])

    return synthesize(
        analysis.sample_rate, times, np.full(4, pitch),
        volumes[:, None] * shape, phases, n_samples)


def frame_times(n_samples: int, sample_rate: float, seconds: float):
    """Returns the samples a table's frames are at, seconds apart."""
    return np.arange(0, n_samples, int(seconds * sample_rate))


def stft(sound: np.ndarray) -> np.ndarray:
    """Returns the spectra of overlapping windows, [frame, bin]."""
    padded = np.pad(sound, (NOISE_SIZE, NOISE_SIZE))
    window = np.hanning(NOISE_SIZE)

    return np.array([
        np.fft.rfft(padded[i:i + NOISE_SIZE] * window)
        for i in range(0, len(padded) - NOISE_SIZE + 1, NOISE_STEP)])


def noise_bands(sample_rate: float, n_bands: int = NOISE_BANDS) -> np.ndarray:
    """Returns the bins where the noise's bands start, and where the last ends:
    up to n_bands, each a like part of an octave, or at least a bin.
    """
    edges = np.geomspace(50.0, sample_rate / 2.0, n_bands + 1)
    bins = np.round(edges * NOISE_SIZE / sample_rate).astype(int)
    bins[0] = 0
    bins[-1] = NOISE_SIZE // 2 + 1

    return np.unique(bins)


def measure_noise(
    noise: np.ndarray, sample_rate: float, n_bands: int = NOISE_BANDS
) -> np.ndarray:
    """Returns the noise's power in each frame and band, [frame, band]."""
    power = np.abs(stft(noise)) ** 2
    edges = noise_bands(sample_rate, n_bands)

    return np.stack(
        [power[:, low:high].mean(axis=1)
            for low, high in zip(edges, edges[1:])],
        axis=1)


def coarse_powers(powers: np.ndarray, sample_rate: float) -> tuple:
    """Returns the mean of the noise's powers over each COARSE_SECONDS, as
    (the frame each mean is at the middle of, powers [value, band]).
    """
    n_frames = max(1, round(COARSE_SECONDS * sample_rate / NOISE_STEP))
    starts = range(0, len(powers), n_frames)
    middles = np.array(
        [(start + min(start + n_frames, len(powers)) - 1) / 2.0
            for start in starts])
    means = np.array(
        [powers[start:start + n_frames].mean(axis=0) for start in starts])

    return middles, means


def spread_powers(
    middles: np.ndarray, means: np.ndarray, n_frames: int
) -> np.ndarray:
    """Returns a power for each of n_frames, ramping between coarse_powers()'s
    values.
    """
    frames = np.arange(n_frames)

    return np.stack(
        [np.interp(frames, middles, band) for band in means.T], axis=1)


def make_noise(
    powers: np.ndarray, sample_rate: float, n_samples: int, seed: int = 1,
    n_bands: int = NOISE_BANDS,
) -> np.ndarray:
    """Returns new noise with the powers measure_noise() found in n_bands."""
    white = np.random.default_rng(seed).standard_normal(n_samples)
    spectra = stft(white)
    edges = noise_bands(sample_rate, n_bands)
    window = np.hanning(NOISE_SIZE)

    # White noise of unit variance has this power in each bin.
    usual = np.sum(window ** 2)

    for band, (low, high) in enumerate(zip(edges, edges[1:])):
        spectra[:, low:high] *= np.sqrt(powers[:, band] / usual)[:, None]

    total = np.zeros(n_samples + 2 * NOISE_SIZE)
    weight = np.zeros_like(total)

    for frame, one in enumerate(spectra):
        start = frame * NOISE_STEP
        total[start:start + NOISE_SIZE] += np.fft.irfft(one) * window
        weight[start:start + NOISE_SIZE] += window ** 2

    out = total / np.maximum(weight, 1e-9)

    return out[NOISE_SIZE:NOISE_SIZE + n_samples]


class GeneticFit:
    """A genetic algorithm that finds the harmonics' weights whose spectrum
    best matches a recording's, as fit-spec.cc does.
    """

    def __init__(
        self, sample_rate: float, pitch: float, n_harmonics: int,
        seed: int = 1,
    ) -> None:
        """Draws each harmonic's spectrum at the pitch."""
        n_bins = int((n_harmonics + 0.5) * pitch * GA_SIZE / sample_rate) + 1
        times = np.arange(GA_SIZE) / sample_rate

        # [harmonic, bin], each of a cosine of volume 1.
        self.shapes = np.array([
            spectrum(
                np.cos(2.0 * np.pi * k * pitch * times),
                GA_SIZE // 2, GA_SIZE)[:n_bins]
            for k in range(1, n_harmonics + 1)], dtype=np.float32)
        self.random = np.random.default_rng(seed)

    def fit(
        self, target: np.ndarray, weights: np.ndarray, generations: int
    ) -> tuple:
        """Returns (weights, volumes) matching the target's magnitudes, starting
        from weights.
        """
        target = target[:self.shapes.shape[1]].astype(np.float32)
        loudest = target.max()

        if loudest <= 0.0:
            return weights, np.zeros(len(weights))

        target = target / loudest
        n_harmonics = len(weights)

        def judge(population: np.ndarray) -> tuple:
            """Returns each one's error and best overall scale."""
            drawn = population @ self.shapes
            power = np.sum(drawn * drawn, axis=1)
            scale = (drawn @ target) / np.maximum(power, 1e-12)
            error = np.sum((scale[:, None] * drawn - target) ** 2, axis=1)

            return error, scale

        best = weights.astype(np.float32)
        error, scale = judge(best[None, :])
        best_error, best_scale = error[0], scale[0]
        rows = np.arange(GA_CHILDREN)

        for _ in range(generations):
            children = np.tile(best, (GA_CHILDREN, 1))
            # Most change one harmonic, half as many two, and so on up to 10.
            counts = np.minimum(self.random.geometric(0.5, GA_CHILDREN), 10)

            for i in range(counts.max()):
                changed = rows[counts > i]
                which = self.random.integers(n_harmonics, size=len(changed))
                step = self.random.normal(0.0, GA_STEP, len(changed))
                # Smaller steps too, to finish a fit.
                step *= 10.0 ** -self.random.integers(3, size=len(changed))
                value = np.clip(children[changed, which] + step, 0.0, 1.0)
                value[value < SMALLEST_WEIGHT] = 0.0
                children[changed, which] = value

            error, scale = judge(children)
            winner = int(np.argmin(error))

            if error[winner] < best_error:
                best = children[winner]
                best_error, best_scale = error[winner], scale[winner]

        return best, best * best_scale * loudest


def genetic_stages(sound: np.ndarray, analysis: Analysis) -> tuple:
    """Returns the genetic algorithm's volumes for the steady part, and over
    time as (times, volumes [harmonic, frame]).
    """
    sample_rate = analysis.sample_rate
    n_harmonics = len(analysis.harmonics)
    pitch = np.median(analysis.pitch[analysis.steady])
    genetic = GeneticFit(sample_rate, pitch, n_harmonics)

    start = np.zeros(n_harmonics)
    start[0] = 1.0

    # The steady part's usual spectrum.
    centers = range(
        analysis.steady.start + GA_SIZE // 2,
        max(analysis.steady.stop - GA_SIZE // 2,
            analysis.steady.start + GA_SIZE // 2 + 1),
        GA_SIZE // 2)
    usual = np.median(
        [spectrum(sound, center, GA_SIZE) for center in centers], axis=0)

    first, steady = genetic.fit(usual, start, GA_FIRST_GENERATIONS)

    times = frame_times(len(sound), sample_rate, GA_SECONDS)
    volumes = []
    weights = first

    for center in times:
        weights, volume = genetic.fit(
            spectrum(sound, center, GA_SIZE), weights, GA_GENERATIONS)
        volumes.append(volume)

    return steady, (times, np.array(volumes).T)


def averaged(values: np.ndarray, times: np.ndarray) -> np.ndarray:
    """Returns the values, [..., sample], at each of the evenly spaced times: a
    mean weighted most there, falling to nothing at the next time on each side.
    """
    step = int(times[1] - times[0])
    weights = np.hanning(2 * step + 1)
    out = []

    for time in times:
        low = max(0, time - step)
        high = min(values.shape[-1], time + step + 1)
        part = weights[low - time + step:high - time + step]
        out.append(values[..., low:high] @ part / part.sum())

    return np.stack(out, axis=-1)


def fit(sound: np.ndarray, sample_rate: float) -> tuple:
    """Returns the Analysis, a dictionary of each stage's sound, and one of
    the numbers in some stages' tables.
    """
    analysis = analyze(sound, sample_rate)
    n_samples = len(sound)
    volumes = analysis.volumes()

    # Each harmonic starts at its phase where the note is loudest, which keeps
    # the wave's shape.
    reference = int(np.argmax(volumes.sum(axis=0)))
    phases = np.angle(analysis.harmonics[:, reference])

    times = frame_times(n_samples, sample_rate, FRAME_SECONDS)
    steady_volumes = np.median(volumes[:, analysis.steady], axis=1)

    noise = sound - analysis.exact()
    powers = measure_noise(noise, sample_rate)
    hiss = make_noise(powers, sample_rate, n_samples)

    stages = {}
    stages["1_steady"] = steady_tone(analysis, steady_volumes, phases)
    stages["2_harmonics"] = synthesize(
        sample_rate, times, analysis.pitch[times], volumes[:, times], phases,
        n_samples)
    stages["3_harmonics_noise"] = stages["2_harmonics"] + hiss

    ga_steady, (ga_times, ga_volumes) = genetic_stages(sound, analysis)
    stages["4_ga_steady"] = steady_tone(analysis, ga_steady, phases)
    stages["5_ga_harmonics"] = synthesize(
        sample_rate, ga_times, analysis.pitch[ga_times], ga_volumes, phases,
        n_samples)
    stages["6_ga_harmonics_noise"] = stages["5_ga_harmonics"] + hiss

    coarse = frame_times(n_samples, sample_rate, COARSE_SECONDS)
    coarse_volumes = averaged(volumes, coarse)
    coarse_pitch = averaged(analysis.pitch, coarse)
    stages["7_harmonics_50ms"] = synthesize(
        sample_rate, coarse, coarse_pitch, coarse_volumes, phases, n_samples)
    stages["8_harmonics_50ms_noise"] = stages["7_harmonics_50ms"] + hiss

    middles, means = coarse_powers(
        measure_noise(noise, sample_rate, COARSE_BANDS), sample_rate)
    coarse_hiss = make_noise(
        spread_powers(middles, means, len(powers)), sample_rate, n_samples,
        n_bands=COARSE_BANDS)
    stages["9_harmonics_50ms_coarse_noise"] = (
        stages["7_harmonics_50ms"] + coarse_hiss)

    # The volumes and pitch at each frame, and the noise's powers.
    harmonics = len(volumes) + 1
    sizes = {
        "3_harmonics_noise": harmonics * len(times) + powers.size,
        "8_harmonics_50ms_noise": harmonics * len(coarse) + powers.size,
        "9_harmonics_50ms_coarse_noise":
            harmonics * len(coarse) + means.size,
    }

    stages["noise_removed"] = noise

    return analysis, stages, sizes


def spectral_difference(
    original: np.ndarray, copy: np.ndarray, where: slice
) -> float:
    """Returns how far apart two sounds' spectra are over where, in dB: the
    mean difference of the parts within 60 dB of the original's loudest.
    """
    first = np.abs(stft(original[where]))
    second = np.abs(stft(copy[where]))
    floor = first.max() * 1e-3
    heard = first > floor

    difference = 20.0 * np.log10(
        np.maximum(second, floor) / np.maximum(first, floor))

    return float(np.mean(np.abs(difference[heard])))


def read(path: str) -> tuple:
    """Returns the file's channels as arrays, and its sample rate."""
    stream = ns.AudioStream(path)
    channels = [
        np.asarray(stream[i]) for i in range(stream.getNChannels())]

    return channels, stream.getSampleRate()


def write(path: str, sound: np.ndarray, sample_rate: float) -> None:
    """Writes one channel to a 16 bit .wav file."""
    stream = ns.AudioStream(sample_rate, 1)
    stream[0] = ns.Buffer.fromArray(np.clip(sound, -1.0, 1.0))
    stream >> path


def main(arguments: list = None) -> None:
    """Fits a recording and writes the stages."""
    parser = argparse.ArgumentParser(
        description="Fits additive synthesis to a recording of one note.")
    parser.add_argument("recording", help="a .wav or .aiff file of one note")
    parser.add_argument("folder", help="where the .wav files are written")
    parser.add_argument(
        "--channel", choices=("left", "right"), default="left",
        help="the channel of a stereo recording to fit, left by default")
    args = parser.parse_args(arguments)

    # `bazel run` starts in its own folder, paths are the repository's.
    os.chdir(os.environ.get("BUILD_WORKSPACE_DIRECTORY", "."))
    os.makedirs(args.folder, exist_ok=True)

    channels, sample_rate = read(args.recording)
    chosen = channels[min(args.channel == "right", len(channels) - 1)]

    # The note, with a little of the silence around it.
    note = span(chosen, sample_rate, SOUND_DB)
    margin = int(0.05 * sample_rate)
    note = slice(
        max(0, note.start - margin), min(len(chosen), note.stop + margin))
    sound = chosen[note]

    analysis, stages, sizes = fit(sound, sample_rate)

    originals = {"0_original": sound}

    if len(channels) > 1:
        originals = {
            "0_original": sound,
            "0_original_other_channel":
                channels[args.channel == "left"][note],
            "0_original_mono": sum(channels)[note] / len(channels),
        }

    for name, samples in {**originals, **stages}.items():
        write(
            os.path.join(args.folder, name + ".wav"), samples, sample_rate)

    pitch = analysis.pitch[analysis.steady]
    detune = analysis.detune()
    level = np.median(analysis.volumes()[:, analysis.steady], axis=1)
    heard = np.nonzero(level > level.max() * 1e-3)[0]
    noise = stages["noise_removed"][analysis.steady]

    print("%s, %s channel" % (os.path.basename(args.recording), args.channel))
    print("  pitch %.2f Hz, varying %.1f cents; %d harmonics fitted, the "
        "highest within 60 dB of the strongest is %d" % (
            np.median(pitch),
            1200.0 * np.log2(np.percentile(pitch, 95)
                / np.percentile(pitch, 5)),
            len(level), heard[-1] + 1))
    print("  the first 10 harmonics, dB: %s" % " ".join(
        "%.0f" % value
        for value in 20.0 * np.log10(level[:10] / level.max())))
    print("  their cents from multiples of the pitch: %s" % " ".join(
        "%+.1f" % value for value in detune[:10]))
    print("  noise: %.1f dB below the note" % (
        10.0 * np.log10(np.mean(sound[analysis.steady] ** 2)
            / np.mean(noise ** 2))))
    print("  spectral difference from the original where it is steady, "
        "smaller is closer:")

    for name in stages:
        if name[0].isdigit():
            print("    %-30s %5.2f dB%s" % (
                name,
                spectral_difference(sound, stages[name], analysis.steady),
                "   table of %d numbers" % sizes[name]
                if name in sizes else ""))

    print("Wrote %d files to %s" % (
        len(originals) + len(stages), args.folder))


if __name__ == "__main__":
    main()
