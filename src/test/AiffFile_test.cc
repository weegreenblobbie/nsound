//-----------------------------------------------------------------------------
//
//  AiffFile tests, on files built byte by byte.
//
//-----------------------------------------------------------------------------

#include <Nsound/AiffFile.h>
#include <Nsound/AudioStream.h>
#include <Nsound/Buffer.h>
#include <Nsound/Wavefile.h>

#include "gold_check.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <fstream>
#include <string>

using namespace Nsound;

using Catch::Matchers::ContainsSubstring;

static const std::string NAME = "test_aiff.aiff";

//! The big endian bytes of value.
static
std::string
number(uint64 value, uint32 n_bytes)
{
    std::string bytes;
    for(uint32 i = n_bytes; i > 0; --i)
    {
        bytes += static_cast<char>((value >> (8 * (i - 1))) & 0xff);
    }
    return bytes;
}

static
std::string
chunk(const std::string & name, const std::string & body)
{
    std::string pad(body.size() % 2, '\0');
    return name + number(body.size(), 4) + body + pad;
}

//! 22050 Hz as an 80 bit extended float.
static const std::string RATE =
    number(0x400d, 2) + number(0xac44000000000000ULL, 8);

static
std::string
common(
    uint32 channels,
    uint32 frames,
    uint32 bits,
    const std::string & rate = RATE,
    const std::string & compression = "")
{
    return chunk(
        "COMM",
        number(channels, 2) + number(frames, 4) + number(bits, 2) + rate
            + compression);
}

static
std::string
sound_data(const std::string & samples, uint32 offset = 0)
{
    return chunk(
        "SSND",
        number(offset, 4) + number(0, 4) + std::string(offset, 'x') + samples);
}

static
void
write_file(const std::string & contents)
{
    std::ofstream out(NAME, std::ios::binary);
    out << contents;
}

static
void
write_aiff(const std::string & chunks, const std::string & type = "AIFF")
{
    write_file("FORM" + number(4 + chunks.size(), 4) + type + chunks);
}

//! The bytes of 2 channels of 3 samples: each channel's largest positive
//! sample, a quarter of the range down, then different small ones.
static
std::string
samples(uint32 n_bytes, bool little_endian = false)
{
    int64 half = int64(1) << (8 * n_bytes - 1);

    const int64 values[] = {
        half - 1, -half, -half / 2, half / 4, 3, -5};

    std::string out;
    for(int64 value : values)
    {
        std::string bytes = number(static_cast<uint64>(value), n_bytes);
        if(little_endian) bytes = std::string(bytes.rbegin(), bytes.rend());
        out += bytes;
    }
    return out;
}

//! Checks the stream holds samples().
static
void
check_samples(const AudioStream & y, uint32 n_bytes)
{
    float64 half = std::pow(2.0, 8.0 * n_bytes - 1.0);
    float64 scale = half - 1.0;

    REQUIRE(y.getNChannels() == 2);
    CHECK(y.getSampleRate() == 22050.0);
    check_close(
        y[0],
        Buffer({1.0, -half / 2.0 / scale, 3.0 / scale}),
        1e-12);
    check_close(
        y[1],
        Buffer({-half / scale, std::floor(half / 4.0) / scale, -5.0 / scale}),
        1e-12);
}

TEST_CASE("AiffFile reads each sample size")
{
    for(uint32 n_bytes : {1u, 2u, 3u, 4u})
    {
        INFO("bytes " << n_bytes);

        write_aiff(
            common(2, 3, 8 * n_bytes) + sound_data(samples(n_bytes)));

        AudioStream y(8000.0, 2);
        AiffFile::read(NAME, y);

        check_samples(y, n_bytes);
    }
}

TEST_CASE("AiffFile reads uncompressed AIFF-C")
{
    for(const std::string type : {"NONE", "sowt"})
    {
        INFO(type);

        // The type's name follows it, an empty one here.
        write_aiff(
            chunk("FVER", number(0xa2805140, 4))
                + common(2, 3, 24, RATE, type + std::string(2, '\0'))
                + sound_data(samples(3, type == "sowt")),
            "AIFC");

        AudioStream y(8000.0, 2);
        AiffFile::read(NAME, y);

        check_samples(y, 3);
    }
}

TEST_CASE("AiffFile finds its chunks")
{
    // The samples first, after an offset, and chunks to skip, one of an odd
    // length.
    write_aiff(
        chunk("NAME", "odd")
            + sound_data(samples(2), 5)
            + chunk("MARK", "12")
            + common(2, 3, 16));

    AudioStream y(8000.0, 2);
    AiffFile::read(NAME, y);

    check_samples(y, 2);
}

TEST_CASE("AiffFile appends as Wavefile does")
{
    write_aiff(common(2, 3, 16) + sound_data(samples(2)));

    SECTION("to a stream with the channels")
    {
        AudioStream y(8000.0, 2);
        y << Buffer({0.5});

        AiffFile::read(NAME, y);

        CHECK(y.getLength() == 4);
        CHECK(y[1][0] == 0.5);
    }

    SECTION("emptying one without them")
    {
        AudioStream y(8000.0, 1);
        y << Buffer({0.5});

        AiffFile::read(NAME, y);

        check_samples(y, 2);
    }

    SECTION("the first channel to a Buffer")
    {
        Buffer b({0.5});

        AiffFile::read(NAME, b);

        check_close(
            b, Buffer({0.5, 1.0, -16384.0 / 32767.0, 3.0 / 32767.0}), 1e-12);
    }
}

TEST_CASE("AiffFile reads no samples")
{
    write_aiff(common(3, 0, 16));

    AudioStream y(8000.0, 1);
    AiffFile::read(NAME, y);

    CHECK(y.getNChannels() == 3);
    CHECK(y.getLength() == 0);
}

TEST_CASE("Buffer and AudioStream load AIFF files by name")
{
    write_aiff(common(2, 3, 16) + sound_data(samples(2)));

    check_samples(AudioStream(NAME), 2);

    AudioStream y(8000.0, 2);
    y << NAME.c_str();
    check_samples(y, 2);

    Buffer b(NAME);
    check_close(b, AudioStream(NAME)[0], 0.0);

    // A Wavefile still loads.
    AudioStream(NAME) >> "test_aiff.wav";

    CHECK_FALSE(AiffFile::isAiff("test_aiff.wav"));
    check_close(AudioStream("test_aiff.wav")[0], b, 1e-4);
}

TEST_CASE("AiffFile isAiff()")
{
    write_aiff(common(1, 0, 16));
    CHECK(AiffFile::isAiff(NAME));

    write_aiff("", "AIFC");
    CHECK(AiffFile::isAiff(NAME));

    // Another kind of IFF file, too little of one, and none.
    write_aiff("", "ILBM");
    CHECK_FALSE(AiffFile::isAiff(NAME));

    write_file("FORM");
    CHECK_FALSE(AiffFile::isAiff(NAME));

    CHECK_FALSE(AiffFile::isAiff("no_such_file.aiff"));
}

//! Checks reading the file throws what's wrong, and changes nothing.
static
void
check_rejected(const std::string & message)
{
    AudioStream y(8000.0, 1);
    y << Buffer({0.5});

    CHECK_THROWS_WITH(AiffFile::read(NAME, y), ContainsSubstring(message));

    CHECK(y.getSampleRate() == 8000.0);
    CHECK(y.getNChannels() == 1);
    CHECK(y.getLength() == 1);
}

TEST_CASE("AiffFile rejects damaged and unsupported files")
{
    const std::string comm = common(2, 3, 16);
    const std::string data = sound_data(samples(2));

    write_file("");
    check_rejected("not an AIFF file");

    write_file("RIFF" + number(4, 4) + "WAVE");
    check_rejected("not an AIFF file");

    write_file("FORM" + number(1000, 4) + "AIFF" + comm + data);
    check_rejected("cut short");

    write_aiff(comm + "SSND" + number(0xffffffff, 4) + "12345678");
    check_rejected("runs past the end");

    write_aiff(data);
    check_rejected("no COMM chunk");

    write_aiff(chunk("COMM", number(2, 2)) + data);
    check_rejected("COMM chunk is");

    // AIFF-C without its compression type.
    write_aiff(comm + data, "AIFC");
    check_rejected("COMM chunk is");

    write_aiff(common(2, 3, 16, RATE, "ulaw") + data, "AIFC");
    check_rejected("compressed");

    for(uint32 channels : {0u, 0x8000u})
    {
        write_aiff(common(channels, 3, 16) + data);
        check_rejected("number of channels");
    }

    for(uint32 bits : {0u, 12u, 64u})
    {
        write_aiff(common(2, 3, bits) + data);
        check_rejected("aren't supported");
    }

    // Zero, negative, too high and infinite sample rates.
    for(const std::string & rate : {
        std::string(10, '\0'),
        number(0xc00d, 2) + number(0xac44000000000000ULL, 8),
        number(0x4040, 2) + number(0x8000000000000000ULL, 8),
        number(0x7fff, 2) + number(0, 8)})
    {
        write_aiff(common(2, 3, 16, rate) + data);
        check_rejected("sample rate");
    }

    write_aiff(comm + chunk("SSND", "1234"));
    check_rejected("too short");

    write_aiff(comm + chunk("SSND", number(100, 4) + number(0, 4) + "12"));
    check_rejected("past the end of their chunk");

    // More samples than there are, some of them, none at all, and a count
    // that overflows 32 bits.
    write_aiff(common(2, 4, 16) + data);
    check_rejected("bytes of samples");

    write_aiff(comm);
    check_rejected("bytes of samples");

    write_aiff(common(0x7fff, 0xffffffff, 32) + data);
    check_rejected("bytes of samples");
}

TEST_CASE("AiffFile rejects a missing file")
{
    AudioStream y(8000.0, 1);

    CHECK_THROWS_WITH(
        AiffFile::read("no_such_file.aiff", y),
        ContainsSubstring("unable to open"));
}
