//-----------------------------------------------------------------------------
//
//  Reads AIFF files.
//
//-----------------------------------------------------------------------------
#pragma once

#include <Nsound/Nsound.h>

#include <string>

namespace Nsound
{

class AudioStream;
class Buffer;

//-----------------------------------------------------------------------------
//! Reads AIFF files, and AIFF-C files that aren't compressed.
//!
//! The samples are integers of 8, 16, 24 or 32 bits, and are scaled to within
//! -1 to 1 as Wavefile scales them.  AIFF-C's two integer formats are read:
//! "NONE", big endian, and "sowt", little endian.  Markers, loop points and
//! the other chunks are skipped.
//!
//! Loading a file into a Buffer or AudioStream by name reads AIFF files with
//! this class.
//!
class AiffFile
{
    public:

    //! Returns true if the file starts as an AIFF or AIFF-C file does, false
    //! if it doesn't or can't be opened.
    static boolean isAiff(const std::string & filename);

    //! Appends the file's channels to the stream, which takes its sample rate,
    //! to the nearest whole number, and its number of channels.  A stream with
    //! another number of channels is emptied first.
    //
    //! Throws if the file can't be read, leaving the stream as it was.
    static void read(const std::string & filename, AudioStream & stream);

    //! Appends the file's first channel to the buffer.
    //
    //! Throws if the file can't be read, leaving the buffer as it was.
    static void read(const std::string & filename, Buffer & buffer);
};

}; // Nsound

// :mode=c++: jEdit modeline
