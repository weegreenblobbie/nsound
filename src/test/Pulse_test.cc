//-----------------------------------------------------------------------------
//
//  Pulse tests.
//
//-----------------------------------------------------------------------------

#include <Nsound/Buffer.h>
#include <Nsound/Pulse.h>
#include <Nsound/Sawtooth.h>
#include <Nsound/Sine.h>
#include <Nsound/Square.h>

#include "gold_check.h"

#include <catch2/catch_test_macros.hpp>

using namespace Nsound;

//! n samples of the pulse with a whole number of samples per wavelength and
//! per pulse width: half the sawtooth less itself width samples ago.
static
Buffer
sawtooth_difference(uint32 n, uint32 period, uint32 width, int32 n_harmonics)
{
    // One wavelength of the sawtooth, 1000 samples long.
    Sawtooth sawtooth(1000.0, n_harmonics);
    Buffer wave = sawtooth.generate(1.0, 1.0);

    uint32 step = 1000 / period;

    Buffer b;
    for(uint32 i = 0; i < n; ++i)
    {
        uint32 now = (i % period) * step;
        uint32 before = (now + 1000 - width * step) % 1000;

        b << 0.5 * (wave[now] - wave[before]);
    }
    return b;
}

TEST_CASE("Pulse is the difference of two sawtooths")
{
    // 100 samples per wavelength, high for 20 of them.
    Pulse p(1000.0, 0.2, Pulse::PULSE_PERCENT, 31);

    Buffer y = p.generate(0.25, 10.0);

    check_close(y, sawtooth_difference(250, 100, 20, 31), 1e-15);

    // generate() starts again.
    check_close(p.generate(0.25, 10.0), y, 0.0);

    // High, then low, around zero, with a little ripple.
    CHECK(std::abs(y[10] - 0.8) < 0.05);
    CHECK(std::abs(y[60] + 0.2) < 0.05);
    CHECK(std::abs(y.subbuffer(0, 100).getSum()) < 1e-9);
}

TEST_CASE("Pulse at half width is half of Square")
{
    // Square's 5 odd harmonics go up to the 9th.
    Pulse p(1000.0, 0.5, Pulse::PULSE_PERCENT, 9);
    Square square(1000.0, 5);

    check_close(
        2.0 * p.generate(0.5, 7.0), square.generate(0.5, 7.0), 1e-12);
}

TEST_CASE("Pulse widths in seconds")
{
    // 0.02 s of a 0.1 s wavelength.
    Pulse p(1000.0, 0.02, Pulse::PULSE_SECONDS, 31);

    check_close(
        p.generate(0.25, 10.0),
        sawtooth_difference(250, 100, 20, 31),
        1e-15);

    // The same width in percent.
    p.setUnits(Pulse::PULSE_PERCENT);

    check_close(
        p.generate2(0.25, 10.0, 0.35),
        sawtooth_difference(250, 100, 35, 31),
        1e-15);
}

TEST_CASE("Pulse of no width or a whole wavelength is silent")
{
    Pulse p(1000.0, 0.2, Pulse::PULSE_PERCENT, 31);

    for(float64 width : {-0.5, 0.0, 1.0, 1.5})
    {
        check_close(p.generate2(0.1, 10.0, width), Buffer::zeros(100), 0.0);
    }
}

TEST_CASE("Pulse frequencies and widths can change on any sample")
{
    Pulse p(1000.0, 0.2, Pulse::PULSE_PERCENT, 31);

    Buffer frequencies;
    Buffer widths;
    for(uint32 i = 0; i < 300; ++i)
    {
        frequencies << (i < 170 ? 10.0 : 23.0);
        widths << (i < 110 ? 0.2 : 0.7);
    }

    Buffer expected;
    p.setRealtime(true);
    for(uint32 i = 0; i < 300; ++i)
    {
        expected << p.generate2(frequencies[i], widths[i]);
    }
    p.setRealtime(false);

    check_close(p.generate2(0.3, frequencies, widths), expected, 0.0);

    // The first 110 samples have the first frequency and width.
    check_close(
        expected.subbuffer(0, 110),
        sawtooth_difference(110, 100, 20, 31),
        1e-15);

    // With one of the two held.
    check_close(
        p.generate2(0.11, frequencies, 0.2), expected.subbuffer(0, 110), 0.0);
    check_close(
        p.generate2(0.17, 10.0, widths).subbuffer(0, 110),
        expected.subbuffer(0, 110),
        0.0);

    // generate() keeps the width given at creation.
    check_close(
        p.generate(0.3, frequencies), p.generate2(0.3, frequencies, 0.2), 0.0);
}

TEST_CASE("Pulse in real time goes on where it stopped")
{
    Pulse whole(1000.0, 0.2, Pulse::PULSE_PERCENT, 31);
    Pulse chunked(1000.0, 0.2, Pulse::PULSE_PERCENT, 31);

    chunked.setRealtime(true);

    Buffer y = chunked.generate(0.13, 7.0);
    y << chunked.generate(0.17, 7.0);

    check_close(y, whole.generate(0.3, 7.0), 0.0);

    chunked.reset();

    check_close(chunked.generate(0.13, 7.0), y.subbuffer(0, 130), 0.0);
}

TEST_CASE("Pulse synced to a master restarts with it")
{
    // A 4 Hz master restarts a 1 Hz pulse every 25 samples.
    Sine master(100.0);
    Pulse slave(100.0, 0.1, Pulse::PULSE_PERCENT, 9);
    Pulse alone(100.0, 0.1, Pulse::PULSE_PERCENT, 9);

    master.setRealtime(true);
    slave.setRealtime(true);
    master.addSlaveSync(slave);

    Buffer y;
    for(uint32 i = 0; i < 70; ++i)
    {
        master.generate(4.0);
        y << slave.generate(1.0);
    }

    Buffer wavelength = alone.generate(0.25, 1.0);
    Buffer expected = wavelength;
    expected << wavelength << wavelength.subbuffer(0, 20);

    check_close(y, expected, 0.0);
}

TEST_CASE("Pulse as a master restarts its slaves")
{
    // A 4 Hz pulse restarts a 1 Hz sine every 25 samples.
    Pulse master(100.0, 0.3, Pulse::PULSE_PERCENT, 9);
    Sine slave(100.0);
    Sine alone(100.0);

    master.setRealtime(true);
    slave.setRealtime(true);
    master.addSlaveSync(slave);

    Buffer y;
    for(uint32 i = 0; i < 70; ++i)
    {
        master.generate(4.0);
        y << slave.generate(1.0);
    }

    Buffer wavelength = alone.generate(0.25, 1.0);
    Buffer expected = wavelength;
    expected << wavelength << wavelength.subbuffer(0, 20);

    check_close(y, expected, 0.0);
}
