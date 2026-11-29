//-----------------------------------------------------------------------------
//
//  Cello tests, and of its table.
//
//-----------------------------------------------------------------------------

#include <Nsound/AudioStream.h>
#include <Nsound/Buffer.h>
#include <Nsound/Cello.h>
#include <Nsound/CelloTable.h>

#include "gold_check.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace Nsound;

static const float64 SR = 44100.0;

//! The amplitude of the f Hz part of b.
static
float64
amplitude(const Buffer & b, float64 f, float64 sr)
{
    float64 re = 0.0;
    float64 im = 0.0;
    for(uint32 i = 0; i < b.getLength(); ++i)
    {
        // A Hann window, so a nearby frequency isn't heard.
        float64 w = 1.0 - std::cos(2.0 * M_PI * i / b.getLength());
        re += w * b[i] * std::cos(2.0 * M_PI * f * i / sr);
        im += w * b[i] * std::sin(2.0 * M_PI * f * i / sr);
    }
    return 2.0 * std::hypot(re, im) / b.getLength();
}

static
float64
rms(const Buffer & b)
{
    return std::sqrt((b * b).getSum() / b.getLength());
}

//! A held note once it wanders, 2 to 4 seconds in.
static
Buffer
held(float64 frequency, float64 sr = SR)
{
    Cello cello(sr);
    cello.noteOn(frequency);
    cello.generate(static_cast<uint32>(2.0 * sr));
    return cello.generate(static_cast<uint32>(2.0 * sr));
}

//! The mean amplitude of a harmonic of a note over its steady frames, from
//! the table.
static
float64
table_volume(const CelloNote & note, uint32 harmonic)
{
    float64 sum = 0.0;
    for(uint32 f = note.sustain_start; f < note.release_start; ++f)
    {
        uint8 byte = note.volumes[f * note.n_harmonics + harmonic - 1];

        if(byte > 0)
        {
            sum += note.level * std::pow(
                10.0, (byte - 255) * cello_table.volume_step_db / 20.0);
        }
    }
    return sum / (note.release_start - note.sustain_start);
}

TEST_CASE("Cello's table has a note for each semitone")
{
    REQUIRE(cello_table.n_notes == 46);

    for(uint32 i = 0; i < cello_table.n_notes; ++i)
    {
        INFO("note " << i);

        const CelloNote & note = cello_table.notes[i];

        // C2 up, the recordings are within a semitone of their names.
        float64 name = 65.406 * std::pow(2.0, i / 12.0);

        CHECK(std::fabs(12.0 * std::log2(note.frequency / name)) < 1.0);
        if(i > 0)
        {
            CHECK(note.frequency > cello_table.notes[i - 1].frequency);
        }

        CHECK(note.sustain_start > 0);
        CHECK(note.sustain_start >= 6);
        CHECK(note.release_start >= note.sustain_start + 20);
        CHECK(note.n_frames > note.release_start + 1);
        CHECK(note.n_harmonics <= 90);

        // The release ends in silence.
        uint32 last = (note.n_frames - 1) * note.n_harmonics;
        for(uint32 k = 0; k < note.n_harmonics; ++k)
        {
            CHECK(note.volumes[last + k] == 0);
        }
    }
}

TEST_CASE("Cello plays a recorded note's harmonics")
{
    // A3.
    const CelloNote & note = cello_table.notes[21];

    Buffer y = held(note.frequency);

    CHECK(std::fabs(rms(y) - 0.2) < 0.04);
    CHECK(y.getAbs().getMax() < 1.0);

    for(uint32 k : {1u, 2u, 3u, 5u})
    {
        INFO("harmonic " << k);

        float64 expected = table_volume(note, k);
        float64 found = amplitude(y, k * note.frequency, SR);

        // The pitch's wobble spreads it a little.
        CHECK(found > 0.6 * expected);
        CHECK(found < 1.2 * expected);
    }
}

TEST_CASE("Cello mixes the notes around a pitch")
{
    const CelloNote & low = cello_table.notes[21];
    const CelloNote & high = cello_table.notes[22];

    // Half way in pitch.
    float64 f = std::sqrt(low.frequency * high.frequency);

    Buffer y = held(f);

    float64 expected =
        0.5 * (table_volume(low, 1) + table_volume(high, 1));

    CHECK(amplitude(y, f, SR) > 0.6 * expected);
    CHECK(amplitude(y, f, SR) < 1.2 * expected);

    // And it isn't at either note's pitch.
    CHECK(amplitude(y, low.frequency, SR) < 0.2 * expected);
    CHECK(amplitude(y, high.frequency, SR) < 0.2 * expected);
}

TEST_CASE("Cello plays pitches beyond its notes, and other sample rates")
{
    for(float64 f : {40.0, 1500.0})
    {
        INFO("frequency " << f);

        Buffer y = held(f);

        CHECK(rms(y) > 0.05);
        CHECK(amplitude(y, f, SR) + amplitude(y, 2.0 * f, SR) > 0.02);
    }

    // Harmonics past 0.45 of the rate are left out, the noise adapts.
    Buffer low_rate = held(220.67, 8000.0);

    CHECK(std::fabs(rms(low_rate) - 0.2) < 0.05);

    Buffer high_rate = held(220.67, 48000.0);

    CHECK(std::fabs(rms(high_rate) - rms(held(220.67))) < 0.01);
}

TEST_CASE("Cello holds a note, then releases it")
{
    Cello cello(SR);

    CHECK(cello.isSilent());
    check_close(cello.generate(100), Buffer::zeros(100), 0.0);

    cello.noteOff();
    CHECK(cello.isSilent());

    cello.noteOn(220.0);

    // Far longer than the recording.
    cello.generate(static_cast<uint32>(20.0 * SR));
    Buffer late = cello.generate(static_cast<uint32>(SR));

    CHECK(rms(late) > 0.15);
    CHECK_FALSE(cello.isSilent());

    cello.noteOff();

    Buffer release = cello.generate(static_cast<uint32>(SR));

    CHECK(cello.isSilent());
    CHECK(rms(release.subbuffer(0, 4410)) > 0.05);
    CHECK(rms(release.subbuffer(0, 4410)) < 1.2 * rms(late));
    check_close(release.subbuffer(39000), Buffer::zeros(5100), 0.0);
}

TEST_CASE("Cello let go early doesn't swell")
{
    Cello cello(SR);
    cello.noteOn(220.0);

    // Still in the attack.
    Buffer attack = cello.generate(2000);
    cello.noteOff();
    Buffer release = cello.generate(30000);

    CHECK(release.getAbs().getMax() < 1.5 * attack.getAbs().getMax() + 0.01);
}

TEST_CASE("Cello chunks join into one sound")
{
    Cello whole(SR);
    Cello chunked(SR);

    whole.noteOn(147.0);
    chunked.noteOn(147.0);

    Buffer expected = whole.generate(5000);

    Buffer y = chunked.generate(1);
    y << chunked.generate(0) << chunked.generate(1234)
      << chunked.generate(3765);

    check_close(y, expected, 0.0);

    whole.noteOff();
    chunked.noteOff();

    expected = whole.generate(3000);
    y = chunked.generate(700);
    y << chunked.generate(2300);

    check_close(y, expected, 0.0);

    // A note after silence starts as the first did, the noise too.
    chunked.reset();
    chunked.noteOn(147.0);
    whole.reset();
    whole.noteOn(147.0);

    check_close(chunked.generate(3000), whole.generate(3000), 0.0);
}

TEST_CASE("Cello changes notes without a jump")
{
    Cello cello(SR);
    cello.noteOn(220.0);
    Buffer before = cello.generate(static_cast<uint32>(2.0 * SR));

    // The largest step between samples in the held note.
    float64 usual = (before.subbuffer(44100, 4000)
        - before.subbuffer(44101, 4000)).getAbs().getMax();

    cello.noteOn(220.0);
    Buffer after = cello.generate(4000);

    float64 first = std::fabs(after[0] - before[before.getLength() - 1]);

    CHECK(first < 1.5 * usual);
    CHECK((after.subbuffer(0, 3999) - after.subbuffer(1, 3999))
        .getAbs().getMax() < 1.5 * usual);
}

TEST_CASE("Cello glides to a new frequency over a chunk")
{
    Cello cello(SR);
    cello.noteOn(220.0);
    cello.generate(static_cast<uint32>(SR));

    cello.setFrequency(330.0);
    cello.generate(4410);

    Buffer y = cello.generate(static_cast<uint32>(SR));

    CHECK(amplitude(y, 330.0, SR) > 0.02);
    CHECK(amplitude(y, 330.0, SR) > 5.0 * amplitude(y, 220.0, SR));
}

TEST_CASE("Cello play() releases within the duration")
{
    Cello cello(SR);

    for(float64 duration : {0.3, 3.0})
    {
        INFO("duration " << duration);

        AudioStream y = cello.play(duration, 220.0);

        REQUIRE(y.getNChannels() == 1);
        CHECK(y.getLength() == static_cast<uint32>(duration * SR + 0.5));
        CHECK(y[0].getAbs().getMax() > 0.1);
        CHECK(std::fabs(y[0][y.getLength() - 1]) < 1e-3);
        CHECK(cello.isSilent());
        check_close(cello.play(duration, 220.0)[0], y[0], 0.0);
    }

    CHECK(cello.play().getLength() == 441000);
    CHECK_FALSE(cello.getInfo().empty());

    CHECK_THROWS_AS(cello.noteOn(0.0), Exception);
    CHECK_THROWS_AS(cello.noteOn(23000.0), Exception);
    CHECK_THROWS_AS(cello.setFrequency(-1.0), Exception);
    CHECK_THROWS_AS(Cello(0.0), Exception);
}

TEST_CASE("Cello's held note keeps changing without repeating")
{
    // A3, and a note between two.
    for(float64 f : {220.67, 150.0})
    {
        INFO("frequency " << f);

        Cello cello(SR);
        cello.noteOn(f);
        cello.generate(static_cast<uint32>(2.0 * SR));

        // The first harmonics' amplitudes, 20 times a second for 30 s.
        const uint32 n = 600;
        const uint32 step = static_cast<uint32>(SR / 20.0);

        std::vector<std::vector<float64>> series(4);
        for(uint32 i = 0; i < n; ++i)
        {
            Buffer y = cello.generate(step);
            for(uint32 k = 0; k < 4; ++k)
            {
                series[k].push_back(amplitude(y, (k + 1) * f, SR));
            }
        }

        // However long ago, it never sounded as it does now: a repeat would
        // differ from itself by next to nothing at its length.
        float64 nearest = 1e9;
        for(uint32 lag = 6; lag <= 200; ++lag)
        {
            float64 apart = 0.0;
            float64 spread = 0.0;
            for(const auto & a : series)
            {
                float64 mean = 0.0;
                for(float64 value : a) mean += value / n;

                for(uint32 i = 0; i < n - lag; ++i)
                {
                    apart += std::fabs(a[i + lag] - a[i]);
                    spread += std::fabs(a[i] - mean);
                }
            }
            nearest = std::min(nearest, apart / spread);
        }

        CHECK(nearest > 0.5);

        // And it keeps its loudness.
        Buffer late = cello.generate(static_cast<uint32>(SR));
        CHECK(std::fabs(rms(late) - 0.2) < 0.06);
    }
}
