"""Makes Nsound::Cello's table, src/Nsound/CelloTable.cc, from recordings of
single notes: the University of Iowa's anechoic cello, arco ff.

    bazel run //src/examples:make_cello_table -- samples/cello \\
        src/Nsound/CelloTable.cc --listen samples/listen

Each note is fitted by fit_note.py, then shrunk:

- Values every 50 ms.
- Only the attack, up to 3 s of the steady sound, its slow swells evened out,
  and the release.
- Harmonics and noise more than 60 dB below the note's loudest are silent.
- A byte for each volume, noise power, pitch and phase.

--listen writes some of the notes to .wav files to compare: the recording, the
fit, and the fit as the bytes hold it.
"""

import argparse
import dataclasses
import os

import numpy as np

import fit_note

# The notes used from each string, lowest and highest.
STRINGS = (("C", "C2", "Gb2"), ("G", "G2", "Db3"), ("D", "D3", "Ab3"),
    ("A", "A3", "A5"))
STEPS = "C Db D Eb E F Gb G Ab A Bb B".split()
LISTEN = ("C2", "G2", "A3", "A4", "E5")

# The seconds between the table's frames.
FRAME_SECONDS = fit_note.COARSE_SECONDS
# A byte's steps: of a volume or a noise power below the note's loudest, in dB,
# 255 the loudest and 0 silent.  A pitch's step is a cent.
VOLUME_STEP_DB = 0.25
NOISE_STEP_DB = 0.5
# Below this much under the loudest is silent.
FLOOR_DB = 60.0
# Every note is scaled to this RMS of its harmonics over the steady part.
NOTE_RMS = 0.2
# In frames: the attack's shortest and longest, the steady part's shortest and
# longest, the frames its swells are averaged over to even them out, the frames
# the attack takes to reach its level, and the release's longest.
SHORTEST_ATTACK = 10
# The attack a note too short for that and the steady part keeps at least.
LEAST_ATTACK = 6
LONGEST_ATTACK = 20
SHORTEST_STEADY = 28
LONGEST_STEADY = 60
SWELL_FRAMES = 11
EASE_FRAMES = 6
LONGEST_RELEASE = 14
# The note starts, and its body is, within these dB of its loudest.
ONSET_DB = 30.0
BODY_DB = 6.0


@dataclasses.dataclass
class Fit:
    """A note's values at each frame, from the recording's start."""

    name: str
    sound: np.ndarray       # the recording, cut to the note
    sample_rate: float
    frequency: float        # the steady part's pitch in Hz
    times: np.ndarray       # each frame's sample
    volumes: np.ndarray     # [harmonic, frame]
    cents: np.ndarray       # the pitch's from frequency, at each frame
    noise: np.ndarray       # the noise's powers, [frame, band]
    phases: np.ndarray      # each harmonic's, in radians


@dataclasses.dataclass
class Entry:
    """A note of the table."""

    name: str
    frequency: float
    sustain_start: int      # frames [sustain_start, release_start) are steady,
    release_start: int      # the rest are the release
    level: float            # the volume of byte 255
    noise_level: float      # and the noise power of its byte 255
    volumes: np.ndarray     # bytes, [frame, harmonic]
    noise: np.ndarray       # bytes, [frame, band]
    cents: np.ndarray       # signed bytes
    phases: np.ndarray      # bytes, 256 a turn


def note_number(name: str) -> int:
    """Returns the MIDI number of a note such as "Gb2"."""
    return 12 * (int(name[-1]) + 1) + STEPS.index(name[:-1])


def recordings(folder: str) -> list:
    """Returns (note name, path) of each recording used, from the lowest."""
    found = []

    for string, low, high in STRINGS:
        for number in range(note_number(low), note_number(high) + 1):
            name = "%s%d" % (STEPS[number % 12], number // 12 - 1)
            found.append((name, os.path.join(
                folder, "Cello.arco.ff.sul%s.%s.stereo.aif" % (string, name))))

    return found


def noise_at(
    powers: np.ndarray, times: np.ndarray, sample_rate: float
) -> np.ndarray:
    """Returns the mean of the noise's powers around each time, from
    fit_note.measure_noise()'s.
    """
    # Each of its frames' middle sample.
    middles = (np.arange(len(powers)) * fit_note.NOISE_STEP
        - fit_note.NOISE_SIZE // 2)
    half = FRAME_SECONDS * sample_rate / 2.0

    return np.array(
        [powers[np.abs(middles - time) <= half].mean(axis=0)
            for time in times])


def fit_recording(name: str, sound: np.ndarray, sample_rate: float) -> Fit:
    """Fits a recording of a note."""
    analysis = fit_note.analyze(sound, sample_rate)
    volumes = analysis.volumes()
    times = fit_note.frame_times(len(sound), sample_rate, FRAME_SECONDS)
    frequency = float(np.median(analysis.pitch[analysis.steady]))
    pitch = fit_note.averaged(analysis.pitch, times)
    powers = fit_note.measure_noise(
        sound - analysis.exact(), sample_rate, fit_note.COARSE_BANDS)
    reference = int(np.argmax(volumes.sum(axis=0)))

    return Fit(
        name, sound, sample_rate, frequency, times,
        fit_note.averaged(volumes, times),
        1200.0 * np.log2(pitch / frequency),
        noise_at(powers, times, sample_rate),
        np.angle(analysis.harmonics[:, reference]))


def sections(volumes: np.ndarray) -> tuple:
    """Returns the frames the note starts at, its steady part starts and ends
    at, and its release starts at, from its volumes [harmonic, frame].
    """
    level = np.sqrt(np.sum(volumes ** 2, axis=0))
    loudest = level.max()
    onset = int(np.nonzero(level > loudest * 10 ** (-ONSET_DB / 20.0))[0][0])
    body = np.nonzero(level > loudest * 10 ** (-BODY_DB / 20.0))[0]
    # The release starts after the body.
    release = int(body[-1])

    start = max(int(body[0]), onset + SHORTEST_ATTACK)
    start = min(start, onset + LONGEST_ATTACK)
    # A short body reaches back into the attack, but not to its start.
    start = max(onset + LEAST_ATTACK, min(start, release - SHORTEST_STEADY))
    end = min(release, start + LONGEST_STEADY)

    return onset, start, end, release


def trend(values: np.ndarray) -> np.ndarray:
    """Returns the mean of the SWELL_FRAMES values around each, the end values
    standing in past the ends.
    """
    half = SWELL_FRAMES // 2
    padded = np.pad(values, (half, half), mode="edge")

    return np.convolve(
        padded, np.full(SWELL_FRAMES, 1.0 / SWELL_FRAMES), mode="valid")


def evening(
    volumes: np.ndarray, cents: np.ndarray, start: int, end: int
) -> tuple:
    """Returns each frame's gain and change of pitch that even out the slow
    swells of loudness and pitch in the steady frames [start, end), from the
    volumes [frame, harmonic] and cents.  The attack eases into them, the frames
    after keep the last one's.
    """
    level = np.sqrt(np.sum(volumes[start:end] ** 2, axis=1))
    gains = np.ones(len(volumes))
    shifts = np.zeros(len(volumes))
    gains[start:end] = level.mean() / trend(level)
    shifts[start:end] = cents[start:end].mean() - trend(cents[start:end])

    n = min(EASE_FRAMES, start)

    for values, usual in ((gains, 1.0), (shifts, 0.0)):
        values[start - n:start] = np.linspace(
            usual, values[start], n + 1)[:-1]
        values[end:] = values[end - 1]

    return gains, shifts


def to_bytes(values: np.ndarray, step_db: float, per_db: float) -> tuple:
    """Returns (the largest value, bytes of how far below it each is, in dB:
    per_db times the log of their ratio).
    """
    level = float(values.max())
    below = per_db * np.log10(np.maximum(values, level * 1e-20) / level)
    out = np.round(255 + below / step_db)
    out[below < -FLOOR_DB] = 0

    return level, np.clip(out, 0, 255).astype(np.uint8)


def from_bytes(
    level: float, values: np.ndarray, step_db: float, per_db: float
) -> np.ndarray:
    """Returns the values to_bytes() stored."""
    out = level * 10.0 ** ((values.astype(float) - 255) * step_db / per_db)
    out[values == 0] = 0.0

    return out


def shrink(note: Fit) -> Entry:
    """Returns the table's entry for a fitted note."""
    onset, start, end, release = sections(note.volumes)
    # The attack and steady part, then the release, to the end of the recording.
    stop = min(note.volumes.shape[1], release + LONGEST_RELEASE)
    kept = np.r_[onset:end, release:stop]
    start, end = start - onset, end - onset

    volumes = note.volumes.T[kept]
    noise = note.noise[kept]
    cents = note.cents[kept]

    gains, shifts = evening(volumes, cents, start, end)
    volumes = volumes * gains[:, None]
    noise = noise * gains[:, None] ** 2
    cents = cents + shifts

    # Silence ends the release.
    volumes = np.vstack([volumes, np.zeros(volumes.shape[1])])
    noise = np.vstack([noise, np.zeros(noise.shape[1])])
    cents = np.append(cents, cents[-1])

    rms = np.sqrt(np.mean(np.sum(volumes[start:end] ** 2, axis=1) / 2.0))
    gain = NOTE_RMS / rms

    level, volume_bytes = to_bytes(volumes * gain, VOLUME_STEP_DB, 20.0)
    noise_level, noise_bytes = to_bytes(
        noise * gain ** 2, NOISE_STEP_DB, 10.0)

    # Up to the highest harmonic ever heard.
    n_harmonics = int(np.nonzero(volume_bytes.any(axis=0))[0][-1]) + 1
    turns = note.phases[:n_harmonics] / (2.0 * np.pi)

    return Entry(
        note.name, note.frequency, start, end, level, noise_level,
        volume_bytes[:, :n_harmonics], noise_bytes,
        np.clip(np.round(cents), -127, 127).astype(np.int8),
        np.round(turns * 256).astype(int).astype(np.uint8))


def array(kind: str, name: str, values: np.ndarray) -> str:
    """Returns the C++ definition of an array."""
    flat = [str(int(value)) for value in np.ravel(values)]
    lines = []
    line = "   "

    for value in flat:
        if len(line) + len(value) + 2 > 79:
            lines.append(line)
            line = "   "

        line += " " + value + ","

    lines.append(line)

    return "static const %s %s[] = {\n%s\n};\n" % (kind, name, "\n".join(lines))


def table_source(entries: list, sample_rate: float) -> str:
    """Returns CelloTable.cc for the entries, from the lowest."""
    bands = fit_note.noise_bands(sample_rate, fit_note.COARSE_BANDS)
    edges = bands * sample_rate / fit_note.NOISE_SIZE

    parts = [
        "//" + "-" * 77,
        "//",
        "//  Nsound::Cello's table, made by src/examples/make_cello_table.py",
        "//  from the University of Iowa's anechoic cello recordings.  Don't",
        "//  edit it.",
        "//",
        "//" + "-" * 77,
        "",
        "#include <Nsound/CelloTable.h>",
        "",
        "namespace Nsound",
        "{",
        "",
    ]

    rows = []

    for entry in entries:
        name = entry.name
        parts += [
            "// %s, %.2f Hz" % (name, entry.frequency),
            array("uint8", name + "_volumes", entry.volumes),
            array("uint8", name + "_noise", entry.noise),
            array("int8", name + "_cents", entry.cents),
            array("uint8", name + "_phases", entry.phases),
        ]
        rows.append(
            "    {%.4f, %d, %d, %d, %d, %.8g, %.8g,\n"
            "        %s_volumes, %s_noise, %s_cents, %s_phases}," % (
                entry.frequency, entry.volumes.shape[1], len(entry.volumes),
                entry.sustain_start, entry.release_start, entry.level,
                entry.noise_level, name, name, name, name))

    parts += [
        "static const CelloNote notes[] = {",
        "\n".join(rows),
        "};",
        "",
        "static const float64 band_edges[] = {",
        "    " + ",\n    ".join("%.4f" % edge for edge in edges) + ",",
        "};",
        "",
        "const CelloTable cello_table = {",
        "    notes,",
        "    %d,         // notes" % len(entries),
        "    %.4f,     // seconds between frames" % (
            int(FRAME_SECONDS * sample_rate) / sample_rate),
        "    %.4f,       // a volume byte's dB" % VOLUME_STEP_DB,
        "    %.4f,       // a noise byte's dB" % NOISE_STEP_DB,
        "    band_edges,",
        "    %d,         // noise bands" % (len(edges) - 1),
        "    %.1f,    // the recordings' sample rate" % sample_rate,
        "    %d,       // the noise's window, in samples" % fit_note.NOISE_SIZE,
        "};",
        "",
        "} // namespace Nsound",
        "",
    ]

    return "\n".join(parts)


def listen(folder: str, note: Fit) -> None:
    """Writes the note's recording, fit and fit as bytes to .wav files."""
    sound = note.sound
    sample_rate = note.sample_rate
    n_frames = len(fit_note.stft(sound))
    # Where the table's frames are among the noise's.
    where = (note.times + fit_note.NOISE_SIZE // 2) / fit_note.NOISE_STEP

    def render(volumes, cents, noise) -> np.ndarray:
        hiss = fit_note.make_noise(
            fit_note.spread_powers(where, noise, n_frames), sample_rate,
            len(sound), n_bands=fit_note.COARSE_BANDS)

        return hiss + fit_note.synthesize(
            sample_rate, note.times,
            note.frequency * 2.0 ** (cents / 1200.0), volumes,
            note.phases[:len(volumes)], len(sound))

    level, volumes = to_bytes(note.volumes, VOLUME_STEP_DB, 20.0)
    noise_level, noise = to_bytes(note.noise, NOISE_STEP_DB, 10.0)
    sounds = {
        "0_original": sound,
        "1_fit": render(note.volumes, note.cents, note.noise),
        "2_bytes": render(
            from_bytes(level, volumes, VOLUME_STEP_DB, 20.0),
            np.round(note.cents),
            from_bytes(noise_level, noise, NOISE_STEP_DB, 10.0)),
    }

    for name, samples in sounds.items():
        fit_note.write(
            os.path.join(folder, "%s_%s.wav" % (note.name, name)), samples,
            sample_rate)


def main(arguments: list = None) -> None:
    """Fits the recordings and writes the table."""
    parser = argparse.ArgumentParser(
        description="Makes Nsound::Cello's table.")
    parser.add_argument("samples", help="the folder of the recordings")
    parser.add_argument("table", help="the .cc file to write")
    parser.add_argument(
        "--listen", help="a folder for .wav files of some notes' fits")
    args = parser.parse_args(arguments)

    # `bazel run` starts in its own folder, paths are the repository's.
    os.chdir(os.environ.get("BUILD_WORKSPACE_DIRECTORY", "."))

    if args.listen:
        os.makedirs(args.listen, exist_ok=True)

    entries = []
    rates = set()

    for name, path in recordings(args.samples):
        channels, sample_rate = fit_note.read(path)
        chosen = channels[0]
        note = fit_note.span(chosen, sample_rate, fit_note.SOUND_DB)
        margin = int(0.05 * sample_rate)
        sound = chosen[max(0, note.start - margin):note.stop + margin]

        fitted = fit_recording(name, sound, sample_rate)
        entry = shrink(fitted)
        entries.append(entry)
        rates.add(sample_rate)

        if args.listen and name in LISTEN:
            listen(args.listen, fitted)

        print("%-4s %7.2f Hz: %2d harmonics, %2d frames, steady %d to %d" % (
            name, entry.frequency, entry.volumes.shape[1], len(entry.volumes),
            entry.sustain_start, entry.release_start))

    if len(rates) != 1:
        raise ValueError("the recordings' sample rates differ: %s" % rates)

    entries.sort(key=lambda entry: entry.frequency)

    with open(args.table, "w", newline="\n") as out:
        out.write(table_source(entries, rates.pop()))

    print("%d numbers in %d notes, wrote %s" % (
        sum(e.volumes.size + e.noise.size + e.cents.size + e.phases.size
            for e in entries),
        len(entries), args.table))


if __name__ == "__main__":
    main()
