//-----------------------------------------------------------------------------
//
//  A real-time cello, made from fitted recordings.
//
//-----------------------------------------------------------------------------

#include <Nsound/AudioStream.h>
#include <Nsound/Buffer.h>
#include <Nsound/Cello.h>
#include <Nsound/CelloTable.h>
#include <Nsound/FFTChunk.h>

#include <algorithm>
#include <cmath>

using namespace Nsound;

namespace
{

constexpr float64 TWO_PI = 6.283185307179586;

//! The sound is worked out this often, in samples, and ramps between.
constexpr uint32 BLOCK = 64;

//! The seconds a new note or a release takes to fade in.
constexpr float64 FADE_SECONDS = 0.1;

//! The highest harmonic played, as a part of the sample rate.
constexpr float64 HIGHEST_FREQUENCY = 0.45;

//! The shortest and longest blend from one part of the steady sound into the
//! next, and the frames the attack takes to give way to them.
constexpr uint32 SHORTEST_STEP = 5;
constexpr uint32 LONGEST_STEP = 12;
constexpr float64 EASE_FRAMES = 8.0;

//! The number of windows of noise that overlap.
constexpr uint32 OVERLAP = 4;

//! Returns the loudness of the harmonics' volumes.
float64
loudness(const std::vector<float64> & volumes)
{
    float64 power = 0.0;

    for(float64 volume : volumes) power += volume * volume;

    return std::sqrt(power / 2.0);
}

//! Returns the amplitudes of the 256 bytes: 0 silent, 255 one, and step_db
//! between them, per_db of them a factor of 10.
std::vector<float64>
byte_scale(float64 step_db, float64 per_db)
{
    std::vector<float64> scale(256, 0.0);

    for(int32 i = 1; i < 256; ++i)
    {
        scale[i] = std::pow(10.0, (i - 255) * step_db / per_db);
    }

    return scale;
}

//! Returns the number of harmonics of the note with the most.
uint32
most_harmonics()
{
    uint32 most = 0;

    for(uint32 i = 0; i < cello_table.n_notes; ++i)
    {
        most = std::max(most, cello_table.notes[i].n_harmonics);
    }

    return most;
}

} // namespace

void
Cello::Frame::
fade_from(const Frame & other, float64 amount)
{
    for(std::size_t i = 0; i < volumes.size(); ++i)
    {
        volumes[i] = other.volumes[i]
            + amount * (volumes[i] - other.volumes[i]);
    }

    for(std::size_t i = 0; i < noise.size(); ++i)
    {
        noise[i] = other.noise[i] + amount * (noise[i] - other.noise[i]);
    }

    cents = other.cents + amount * (cents - other.cents);
}

Cello::
Cello(const float64 & sample_rate)
    :
    Instrument(sample_rate),
    volume_scale_(byte_scale(cello_table.volume_step_db, 20.0)),
    noise_scale_(byte_scale(cello_table.noise_step_db, 10.0)),
    bands_(cello_table.noise_window / 2, -1),
    window_(cello_table.noise_window),
    ring_(cello_table.noise_window, 0.0),
    transform_(sample_rate)
{
    M_ASSERT_VALUE(sample_rate, >, 0.0);

    const uint32 size = cello_table.noise_window;

    for(uint32 bin = 0; bin < size / 2; ++bin)
    {
        float64 frequency = bin * sample_rate / size;

        for(uint32 band = 0; band < cello_table.n_bands; ++band)
        {
            if(frequency >= cello_table.band_edges[band]
                && frequency < cello_table.band_edges[band + 1])
            {
                bands_[bin] = static_cast<int32>(band);
            }
        }
    }

    for(uint32 i = 0; i < size; ++i)
    {
        window_[i] = 0.5 - 0.5 * std::cos(TWO_PI * i / size);
    }

    const uint32 n_harmonics = most_harmonics();

    for(Frame * frame : {&target_, &current_, &step_, &faded_})
    {
        frame->volumes.assign(n_harmonics, 0.0);
        frame->noise.assign(cello_table.n_bands, 0.0);
    }

    phase_cos_.assign(n_harmonics, 1.0);
    phase_sin_.assign(n_harmonics, 0.0);
}

Cello::Neighbors
Cello::
_neighbors(const float64 & frequency) const
{
    const CelloNote * first = cello_table.notes;
    const CelloNote * end = first + cello_table.n_notes;

    // The first note at or above the frequency.
    const CelloNote * above = std::lower_bound(
        first, end, frequency,
        [](const CelloNote & note, float64 f) { return note.frequency < f; });

    if(above == first) return {first, first, 0.0};
    if(above == end) return {end - 1, end - 1, 0.0};

    const CelloNote * below = above - 1;

    // By pitch, as semitones are spaced.
    float64 amount = std::log(frequency / below->frequency)
        / std::log(above->frequency / below->frequency);

    return {below, above, amount};
}

void
Cello::
_add(
    const CelloNote & note, float64 position, float64 weight, float64 gain,
    Frame & out) const
{
    uint32 first = std::min(
        static_cast<uint32>(position), note.n_frames - 1);
    uint32 second = std::min(first + 1, note.n_frames - 1);

    // A held note doesn't run into its release.
    if(!releasing_) second = std::min(second, note.release_start - 1);

    float64 along = std::min(position - first, 1.0);

    for(auto [frame, share] : {
        std::pair<uint32, float64>{first, weight * (1.0 - along)},
        std::pair<uint32, float64>{second, weight * along}})
    {
        const uint8 * volumes = note.volumes + frame * note.n_harmonics;
        const uint8 * noise = note.noise + frame * cello_table.n_bands;

        for(uint32 i = 0; i < note.n_harmonics; ++i)
        {
            out.volumes[i] +=
                share * gain * note.level * volume_scale_[volumes[i]];
        }

        for(uint32 i = 0; i < cello_table.n_bands; ++i)
        {
            // A power's gain is the volume's squared.
            out.noise[i] +=
                share * gain * gain * note.noise_level * noise_scale_[noise[i]];
        }

        out.cents += share * note.cents[frame];
    }
}

void
Cello::
_wander_on()
{
    auto draw = [this]() { return wander_() / 4294967296.0; };

    wander_time_ += steps_[1];
    steps_[0] = steps_[1];
    steps_[1] = steps_[2];
    steps_[2] = SHORTEST_STEP + draw() * (LONGEST_STEP - SHORTEST_STEP);
    places_[0] = places_[1];
    places_[1] = draw();
}

void
Cello::
_add_held(
    const CelloNote & note, float64 time, float64 weight, Frame & out) const
{
    // The attack plays in order, then gives way to the wandering.
    float64 wandering = std::clamp(
        (time - note.sustain_start) / EASE_FRAMES, 0.0, 1.0);

    if(wandering < 1.0)
    {
        _add(note, time, weight * (1.0 - wandering), 1.0, out);
    }

    if(wandering == 0.0) return;

    const float64 last = note.release_start - 1.0;
    const float64 blend = std::clamp(
        (time - wander_time_) / steps_[1], 0.0, 1.0);

    // Each part plays in order through the blend into it and the one out.
    for(uint32 i : {0u, 1u})
    {
        float64 length = steps_[i] + steps_[i + 1];
        float64 room = std::max(0.0, last - note.sustain_start - length);
        float64 along = time - wander_time_ + (i == 0 ? steps_[0] : 0.0);
        float64 position = std::min(
            note.sustain_start + places_[i] * room + along, last);

        float64 share = i == 0 ? 1.0 - blend : blend;

        _add(note, position, weight * wandering * share, 1.0, out);
    }
}

void
Cello::
_find_target()
{
    const float64 frame_samples = cello_table.frame_seconds * sample_rate_;

    std::fill(target_.volumes.begin(), target_.volumes.end(), 0.0);
    std::fill(target_.noise.begin(), target_.noise.end(), 0.0);
    target_.cents = 0.0;

    Neighbors near = _neighbors(frequency_);

    while(!releasing_ && time_ / frame_samples >= wander_time_ + steps_[1])
    {
        _wander_on();
    }

    for(auto [note, weight] : {
        std::pair<const CelloNote *, float64>{near.low, 1.0 - near.amount},
        std::pair<const CelloNote *, float64>{near.high, near.amount}})
    {
        float64 position = time_ / frame_samples;
        float64 gain = 1.0;

        if(releasing_)
        {
            // As loud as the note was when let go, if that was quieter than
            // the release starts.
            const uint8 * volumes =
                note->volumes + note->release_start * note->n_harmonics;

            float64 power = 0.0;

            for(uint32 i = 0; i < note->n_harmonics; ++i)
            {
                float64 volume = note->level * volume_scale_[volumes[i]];
                power += volume * volume;
            }

            float64 start = std::sqrt(power / 2.0);

            if(start > release_level_) gain = release_level_ / start;

            position = note->release_start + release_time_ / frame_samples;

            _add(*note, position, weight, gain, target_);
        }
        else
        {
            _add_held(*note, position, weight, target_);
        }
    }

    if(fading_)
    {
        float64 amount = fade_time_ / (FADE_SECONDS * sample_rate_);

        if(amount >= 1.0)
        {
            fading_ = false;
        }
        else
        {
            target_.fade_from(faded_, amount);
        }
    }
}

void
Cello::
_add_noise()
{
    const uint32 size = cello_table.noise_window;
    const uint32 hop = size / OVERLAP;

    // A random spectrum with the powers asked for: the real part's values, then
    // the imaginary part's.
    std::vector<float64> real(size, 0.0);
    std::vector<float64> imaginary(size, 0.0);

    for(uint32 bin = 1; bin < size / 2; ++bin)
    {
        // Every bin takes a number, so each sample rate's noise is steady.
        float64 angle = TWO_PI * random_() / 4294967296.0;

        if(bands_[bin] < 0) continue;

        // A window's share of the output is a hop, and a higher sample rate
        // spreads a band's power over fewer bins.
        float64 magnitude = std::sqrt(
            target_.noise[bands_[bin]] * OVERLAP
            * sample_rate_ / cello_table.sample_rate);

        real[bin] = magnitude * std::cos(angle);
        imaginary[bin] = magnitude * std::sin(angle);
        real[size - bin] = real[bin];
        imaginary[size - bin] = -imaginary[bin];
    }

    FFTChunk chunk(size, static_cast<uint32>(sample_rate_), size);

    for(uint32 i = 0; i < size; ++i)
    {
        *chunk.real_ << real[i];
        *chunk.imag_ << imaginary[i];
    }

    Buffer noise = transform_.ifft(FFTChunkVector{chunk});

    // The squares of the overlapping windows add up to this at each sample.
    float64 squares = 0.0;

    for(float64 w : window_) squares += w * w / hop;

    for(uint32 i = 0; i < size; ++i)
    {
        ring_[(ring_position_ + i) % size] += noise[i] * window_[i] / squares;
    }
}

void
Cello::
noteOn(const float64 & frequency)
{
    setFrequency(frequency);

    // A new note starts on its frequency, without a glide.
    frequency_ = frequency;

    time_ = 0;
    releasing_ = false;

    if(silent_)
    {
        // Each pitch wanders its own way, so a chord's notes differ.
        uint32 seed = static_cast<uint32>(1000.0 * frequency);
        random_.seed(seed);
        wander_.seed(seed + 1);
    }

    // Draws the first blends, from the note's start.
    for(uint32 i = 0; i < 3; ++i) _wander_on();

    wander_time_ = 0.0;

    if(silent_)
    {
        silent_ = false;
        fading_ = false;
        turned_ = 0.0;
        std::fill(ring_.begin(), ring_.end(), 0.0);
        ring_position_ = 0;

        Neighbors near = _neighbors(frequency);
        const CelloNote * nearer = near.amount < 0.5 ? near.low : near.high;
        const CelloNote * other = near.amount < 0.5 ? near.high : near.low;

        for(std::size_t i = 0; i < phase_cos_.size(); ++i)
        {
            float64 phase = 0.0;

            if(i < nearer->n_harmonics)
            {
                phase = TWO_PI * nearer->phases[i] / 256.0;
            }
            else if(i < other->n_harmonics)
            {
                phase = TWO_PI * other->phases[i] / 256.0;
            }

            phase_cos_[i] = std::cos(phase);
            phase_sin_[i] = std::sin(phase);
        }

        _find_target();
        current_ = target_;
    }
    else
    {
        faded_ = current_;
        fade_time_ = 0;
        fading_ = true;
    }
}

void
Cello::
noteOff()
{
    if(silent_ || releasing_) return;

    faded_ = current_;
    fade_time_ = 0;
    fading_ = true;
    releasing_ = true;
    release_time_ = 0;
    release_level_ = loudness(current_.volumes);
}

void
Cello::
setFrequency(const float64 & frequency)
{
    M_ASSERT_VALUE(frequency, >, 0.0);
    M_ASSERT_VALUE(frequency, <, sample_rate_ / 2.0);

    target_frequency_ = frequency;
}

void
Cello::
reset()
{
    silent_ = true;
    releasing_ = false;
    fading_ = false;
}

Buffer
Cello::
generate(const uint32 n_samples)
{
    Buffer out(n_samples);

    const uint32 size = cello_table.noise_window;
    const uint32 hop = size / OVERLAP;
    const float64 frame_samples = cello_table.frame_seconds * sample_rate_;

    float64 frequency_step = 0.0;

    if(n_samples > 0)
    {
        frequency_step = (target_frequency_ - frequency_) / n_samples;
    }

    for(uint32 n = 0; n < n_samples; ++n)
    {
        frequency_ += frequency_step;

        if(silent_)
        {
            out << 0.0;
            continue;
        }

        // The samples since the note or its release started, which both blocks
        // and noise windows count from.
        uint64 since = releasing_ ? release_time_ : time_;

        if(since % BLOCK == 0)
        {
            _find_target();

            for(std::size_t i = 0; i < step_.volumes.size(); ++i)
            {
                step_.volumes[i] =
                    (target_.volumes[i] - current_.volumes[i]) / BLOCK;
            }

            step_.cents = (target_.cents - current_.cents) / BLOCK;
        }

        for(std::size_t i = 0; i < current_.volumes.size(); ++i)
        {
            current_.volumes[i] += step_.volumes[i];
        }

        current_.cents += step_.cents;

        float64 pitch = frequency_ * std::exp2(current_.cents / 1200.0);

        // Each harmonic's angle is the fundamental's turned that many times.
        float64 turn_cos = std::cos(turned_);
        float64 turn_sin = std::sin(turned_);
        float64 harmonic_cos = turn_cos;
        float64 harmonic_sin = turn_sin;

        uint32 n_heard = static_cast<uint32>(std::min(
            static_cast<float64>(current_.volumes.size()),
            HIGHEST_FREQUENCY * sample_rate_ / pitch));

        float64 sample = 0.0;

        for(uint32 i = 0; i < n_heard; ++i)
        {
            sample += current_.volumes[i]
                * (harmonic_cos * phase_cos_[i]
                    - harmonic_sin * phase_sin_[i]);

            float64 next_cos =
                harmonic_cos * turn_cos - harmonic_sin * turn_sin;
            harmonic_sin =
                harmonic_sin * turn_cos + harmonic_cos * turn_sin;
            harmonic_cos = next_cos;
        }

        turned_ = std::fmod(turned_ + TWO_PI * pitch / sample_rate_, TWO_PI);

        if(ring_position_ % hop == 0) _add_noise();

        sample += ring_[ring_position_];
        ring_[ring_position_] = 0.0;
        ring_position_ = (ring_position_ + 1) % size;

        out << sample;

        ++time_;
        ++fade_time_;

        if(releasing_)
        {
            ++release_time_;

            Neighbors near = _neighbors(frequency_);

            // The releases' frames, then the last of the noise.
            uint32 n_frames = std::max(
                near.low->n_frames - near.low->release_start,
                near.high->n_frames - near.high->release_start);

            if(release_time_ > n_frames * frame_samples + size)
            {
                silent_ = true;
            }
        }
    }

    return out;
}

AudioStream
Cello::
play()
{
    AudioStream out(sample_rate_, 1);

    // C2, G2, D3, A3 and A4.
    for(float64 frequency : {65.406, 97.999, 146.832, 220.0, 440.0})
    {
        out << play(2.0, frequency);
    }

    return out;
}

AudioStream
Cello::
play(const float64 & duration, const float64 & frequency)
{
    M_ASSERT_VALUE(duration, >, 0.0);

    uint32 n_samples = static_cast<uint32>(duration * sample_rate_ + 0.5);

    reset();
    noteOn(frequency);

    Neighbors near = _neighbors(frequency);

    float64 release = cello_table.frame_seconds * std::max(
        near.low->n_frames - near.low->release_start,
        near.high->n_frames - near.high->release_start);

    uint32 n_release = static_cast<uint32>(
        std::min(release, duration / 2.0) * sample_rate_ + 0.5);

    n_release = std::min(n_release, n_samples);

    AudioStream out(sample_rate_, 1);

    out << generate(n_samples - n_release);

    noteOff();

    Buffer tail = generate(n_release);

    // A release cut short fades out.
    if(release > duration / 2.0)
    {
        for(uint32 i = 0; i < n_release; ++i)
        {
            tail[i] *= (n_release - 1.0 - i) / n_release;
        }
    }

    out << tail;

    reset();

    return out;
}

std::string
Cello::
getInfo() const
{
    return
        "Nsound::Cello\n\n"
        "A real-time cello: harmonics and noise fitted to the University of\n"
        "Iowa's anechoic recordings of a cello, a note for each semitone.\n";
}


// :mode=c++: jEdit modeline
