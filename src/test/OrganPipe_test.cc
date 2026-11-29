//-----------------------------------------------------------------------------
//
//  OrganPipe tests, additive synthesis from a table of fitted keys.
//
//-----------------------------------------------------------------------------

#include <Nsound/AudioStream.h>
#include <Nsound/Buffer.h>
#include <Nsound/OrganPipe.h>

#include "gold_check.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace Nsound;

//! The amplitude of the f Hz part of b.
static
float64
amplitude(const Buffer & b, float64 f, float64 sr)
{
    float64 re = 0.0;
    float64 im = 0.0;
    for(uint32 i = 0; i < b.getLength(); ++i)
    {
        re += b[i] * std::cos(2.0 * M_PI * f * i / sr);
        im += b[i] * std::sin(2.0 * M_PI * f * i / sr);
    }
    return 2.0 * std::hypot(re, im) / b.getLength();
}

TEST_CASE("OrganPipe play() a note")
{
    OrganPipe pipe(8000.0);

    AudioStream y = pipe.play(0.5, 220.0);

    SECTION("stereo, as long as the note")
    {
        REQUIRE(y.getNChannels() == 2);
        CHECK(std::fabs(y.getLength() - 4000.0) <= 2.0);
    }

    SECTION("centered by default")
    {
        check_close(y[1], y[0], 0.0);
    }

    SECTION("panned")
    {
        AudioStream panned = pipe.play(0.5, 220.0, 0.9);

        check_close(panned[0], 1.8 * y[0], 1e-12);
        check_close(panned[1], 0.2 * y[0], 1e-12);
    }

    SECTION("the note's frequency is in it")
    {
        Buffer left = y[0];

        CHECK(amplitude(left, 220.0, 8000.0) > 5.0 * amplitude(left, 330.0, 8000.0));
    }

    SECTION("it starts and ends at 0, without a click")
    {
        CHECK(y[0][0] == 0.0);
        CHECK(std::fabs(y[0][y.getLength() - 1]) < 0.01);
    }
}

TEST_CASE("OrganPipe short notes")
{
    OrganPipe pipe(8000.0);

    // Each envelope has a shorter shape below its own length.
    for(float64 d : {0.001, 0.01, 0.05, 0.1, 0.2, 0.3})
    {
        INFO("duration " << d);

        AudioStream y = pipe.play(d, 220.0);

        CHECK(std::fabs(y.getLength() - d * 8000.0) <= 2.0);
        CHECK(y[0].getAbs().getMax() > 0.0);
    }

    CHECK_THROWS_AS(pipe.play(0.0, 220.0), Exception);
}

TEST_CASE("OrganPipe play() the Toccata")
{
    OrganPipe pipe(2000.0);

    AudioStream y = pipe.play();

    // The last notes end at 15.9 seconds, then 0.3 seconds of silence.
    CHECK(std::fabs(y.getDuration() - 16.2) < 0.1);
    CHECK(std::fabs(y.getAbs().getMax() - 1.0) < 1e-12);

    CHECK_FALSE(pipe.getInfo().empty());
}

//! What a key of the table gives a note's first two harmonics.
struct Key
{
    float64 frequency;
    float64 scale;
    float64 weight1;
    float64 weight2;
};

//! Checks a note's first two harmonics against a scale and weights.
static
void
check_harmonics(
    float64 frequency, float64 scale, float64 weight1, float64 weight2)
{
    INFO("frequency " << frequency);

    const float64 sr = 48000.0;
    OrganPipe pipe(sr);

    // Once the envelopes are steady: the second harmonic's holds at 0.7, and
    // each side has half.
    Buffer y = pipe.play(2.3, frequency)[0].subbuffer(9600, 96000);

    CHECK(std::fabs(
        amplitude(y, frequency, sr) - 0.5 * scale * weight1) < 0.004);
    CHECK(std::fabs(
        amplitude(y, 2.0 * frequency, sr) - 0.5 * 0.7 * scale * weight2)
        < 0.004);
}

TEST_CASE("OrganPipe plays a key of the table")
{
    // G3 and C4.
    for(const Key & key : {
        Key{196.623, 0.35, 0.800919, 1.0},
        Key{262.63, 0.45, 0.908085, 0.302507}})
    {
        check_harmonics(key.frequency, key.scale, key.weight1, key.weight2);
    }
}

TEST_CASE("OrganPipe interpolates between keys")
{
    const Key g3{196.623, 0.35, 0.800919, 1.0};
    const Key c4{262.63, 0.45, 0.908085, 0.302507};

    // Nearer G3, then nearer C4.
    for(float64 f : {220.0, 250.0})
    {
        float64 t = (f - g3.frequency) / (c4.frequency - g3.frequency);

        check_harmonics(
            f,
            (1.0 - t) * g3.scale + t * c4.scale,
            (1.0 - t) * g3.weight1 + t * c4.weight1,
            (1.0 - t) * g3.weight2 + t * c4.weight2);
    }
}

TEST_CASE("OrganPipe outside the table plays its end keys")
{
    // D1 below the lowest, A7 above the highest.
    check_harmonics(25.0, 1.25, 1.0, 0.581735);
    check_harmonics(3900.0, 0.12, 1.0, 0.771905);
}
