//-----------------------------------------------------------------------------
//
//  Reads AIFF files.
//
//  The format: "Audio Interchange File Format", Apple Computer, version 1.3,
//  and its compressed form, AIFF-C.
//
//-----------------------------------------------------------------------------

#include <Nsound/AiffFile.h>
#include <Nsound/AudioStream.h>
#include <Nsound/Buffer.h>
#include <Nsound/Wavefile.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <vector>

using namespace Nsound;

namespace
{

//! What an AIFF file holds.
struct Sound
{
    uint32 channels = 0;
    uint32 n_frames = 0;        //!< samples in each channel
    uint32 n_bytes = 0;         //!< bytes in each sample
    uint32 sample_rate = 0;
    boolean little_endian = false;

    //! The samples, a frame at a time.
    std::vector<unsigned char> data;
};

//! Returns the big endian number in n bytes.
uint64
big_endian(const unsigned char * bytes, uint32 n)
{
    uint64 value = 0;

    for(uint32 i = 0; i < n; ++i) value = (value << 8) | bytes[i];

    return value;
}

//! Returns the n bytes at position, which the caller has checked are there.
std::vector<unsigned char>
read_bytes(std::ifstream & fin, uint64 position, uint64 n)
{
    std::vector<unsigned char> bytes(n);

    fin.seekg(position);
    fin.read(reinterpret_cast<char *>(bytes.data()), n);

    if(!fin) M_THROW("AiffFile::read(): failed to read the file");

    return bytes;
}

//! Returns the sample rate in an 80 bit extended float: a sign, 15 bits of
//! exponent and 64 of mantissa.
uint32
sample_rate_from(const unsigned char * bytes)
{
    uint32 sign_exponent = static_cast<uint32>(big_endian(bytes, 2));
    uint64 mantissa = big_endian(bytes + 2, 8);

    // An infinity's or NaN's exponent, or a negative number's sign.
    float64 rate = -1.0;

    if(sign_exponent < 0x7fff)
    {
        rate = std::ldexp(
            static_cast<float64>(mantissa),
            static_cast<int>(sign_exponent) - 16383 - 63);
    }

    float64 highest = std::numeric_limits<uint32>::max();

    if(!(rate >= 1.0 && rate <= highest))
    {
        M_THROW("AiffFile::read(): the sample rate isn't between 1 Hz and "
             << highest << " Hz");
    }

    return static_cast<uint32>(std::llround(rate));
}

//! Reads the Common chunk's description of the samples into sound.
void
read_common(
    const std::vector<unsigned char> & chunk,
    boolean is_aifc,
    Sound & sound)
{
    // AIFF-C adds the compression's type, and a name for it.
    std::size_t shortest = is_aifc ? 22 : 18;

    if(chunk.size() < shortest)
    {
        M_THROW("AiffFile::read(): the COMM chunk is " << chunk.size()
             << " bytes, it needs " << shortest);
    }

    sound.channels = static_cast<uint32>(big_endian(&chunk[0], 2));
    sound.n_frames = static_cast<uint32>(big_endian(&chunk[2], 4));

    uint32 bits = static_cast<uint32>(big_endian(&chunk[6], 2));

    // The number of channels is signed.
    if(sound.channels == 0 || sound.channels > 0x7fff)
    {
        M_THROW("AiffFile::read(): the number of channels is not above 0");
    }

    if(bits != 8 && bits != 16 && bits != 24 && bits != 32)
    {
        M_THROW("AiffFile::read(): " << bits
             << " bit samples aren't supported, only 8, 16, 24 and 32");
    }

    sound.n_bytes = bits / 8;
    sound.sample_rate = sample_rate_from(&chunk[8]);

    if(is_aifc)
    {
        std::string compression(chunk.begin() + 18, chunk.begin() + 22);

        if(compression != "NONE" && compression != "sowt")
        {
            M_THROW("AiffFile::read(): compressed AIFF-C files aren't "
                 << "supported, this one's type is '" << compression << "'");
        }

        sound.little_endian = compression == "sowt";
    }
}

//! Returns the file's sound, with every size checked against the file's.
Sound
read_sound(const std::string & filename)
{
    std::ifstream fin(filename, std::ios::binary);

    fin.seekg(0, std::ios::end);
    std::streamoff end = fin.tellg();

    if(!fin || end < 0)
    {
        M_THROW("AiffFile::read(): unable to open file '" << filename << "'");
    }

    uint64 file_size = static_cast<uint64>(end);

    // 'FORM', the length of what follows, and 'AIFF' or 'AIFC'.
    std::vector<unsigned char> header;

    if(file_size >= 12) header = read_bytes(fin, 0, 12);

    std::string form(header.begin(), header.begin() + (header.empty() ? 0 : 4));
    std::string type(header.begin() + (header.empty() ? 0 : 8), header.end());

    if(form != "FORM" || (type != "AIFF" && type != "AIFC"))
    {
        M_THROW("AiffFile::read(): '" << filename
             << "' is not an AIFF file");
    }

    uint64 form_end = 8 + big_endian(&header[4], 4);

    if(form_end > file_size)
    {
        M_THROW("AiffFile::read(): '" << filename << "' is cut short");
    }

    Sound sound;

    boolean common_found = false;
    uint64 data_position = 0;
    uint64 data_size = 0;

    // Each chunk is a name, a length and that many bytes, then a pad byte
    // after an odd length.  They come in any order.
    uint64 position = 12;

    while(position + 8 <= form_end)
    {
        std::vector<unsigned char> start = read_bytes(fin, position, 8);

        std::string name(start.begin(), start.begin() + 4);
        uint64 size = big_endian(&start[4], 4);

        position += 8;

        if(size > form_end - position)
        {
            M_THROW("AiffFile::read(): '" << filename << "': the " << name
                 << " chunk runs past the end of the file");
        }

        if(name == "COMM")
        {
            read_common(
                read_bytes(fin, position, size), type == "AIFC", sound);

            common_found = true;
        }
        else if(name == "SSND")
        {
            // The offset of the first sample, and a block size.
            if(size < 8)
            {
                M_THROW("AiffFile::read(): '" << filename
                     << "': the SSND chunk is too short");
            }

            uint64 offset = big_endian(
                read_bytes(fin, position, 4).data(), 4);

            if(offset > size - 8)
            {
                M_THROW("AiffFile::read(): '" << filename
                     << "': the samples start past the end of their chunk");
            }

            data_position = position + 8 + offset;
            data_size = size - 8 - offset;
        }

        position += size + (size % 2);
    }

    if(!common_found)
    {
        M_THROW("AiffFile::read(): '" << filename << "' has no COMM chunk");
    }

    // At most 2^32 frames of 2^15 channels of 4 bytes, which fits.
    uint64 needed = static_cast<uint64>(sound.n_frames)
        * sound.channels * sound.n_bytes;

    if(needed > data_size)
    {
        M_THROW("AiffFile::read(): '" << filename << "' needs " << needed
             << " bytes of samples, it has " << data_size);
    }

    if(needed > 0) sound.data = read_bytes(fin, data_position, needed);

    return sound;
}

//! Appends a channel's samples to buffer.
void
append_channel(const Sound & sound, uint32 channel, Buffer & buffer)
{
    // The largest positive sample of each size, as Wavefile scales them.
    const float64 scales[] = {
        Wavefile::SIGNED_8_BIT_,
        Wavefile::SIGNED_16_BIT_,
        Wavefile::SIGNED_24_BIT_,
        Wavefile::SIGNED_32_BIT_,
    };

    const float64 scale = scales[sound.n_bytes - 1];

    const std::size_t frame_size =
        static_cast<std::size_t>(sound.channels) * sound.n_bytes;

    for(uint32 i = 0; i < sound.n_frames; ++i)
    {
        const unsigned char * bytes =
            &sound.data[i * frame_size + channel * sound.n_bytes];

        int64 sample = 0;

        for(uint32 b = 0; b < sound.n_bytes; ++b)
        {
            // The most significant byte first.
            uint32 j = sound.little_endian ? sound.n_bytes - 1 - b : b;

            sample = sample * 256 + bytes[j];
        }

        // Two's complement.
        int64 range = int64(1) << (8 * sound.n_bytes);

        if(sample >= range / 2) sample -= range;

        buffer << static_cast<float64>(sample) / scale;
    }
}

} // namespace

boolean
AiffFile::
isAiff(const std::string & filename)
{
    std::ifstream fin(filename, std::ios::binary);

    char header[12] = {};

    fin.read(header, 12);

    if(!fin) return false;

    std::string form(header, 4);
    std::string type(header + 8, 4);

    return form == "FORM" && (type == "AIFF" || type == "AIFC");
}

void
AiffFile::
read(const std::string & filename, AudioStream & stream)
{
    Sound sound = read_sound(filename);

    stream.setSampleRate(sound.sample_rate);
    stream.setNChannels(sound.channels);

    for(uint32 channel = 0; channel < sound.channels; ++channel)
    {
        append_channel(sound, channel, stream[channel]);
    }
}

void
AiffFile::
read(const std::string & filename, Buffer & buffer)
{
    append_channel(read_sound(filename), 0, buffer);
}


// :mode=c++: jEdit modeline
