//-----------------------------------------------------------------------------
//
//  Reads MIDI keyboards, pedals and controllers.
//
//-----------------------------------------------------------------------------
#pragma once

#include <Nsound/Nsound.h>

#include <memory>
#include <string>
#include <vector>

namespace rt::midi
{
class RtMidiIn;
}

namespace Nsound
{

//! A MIDI message of up to three bytes, those it lacks are 0.
struct MidiMessage
{
    uint8 status = 0;   //!< its kind, and a channel message's channel
    uint8 data1 = 0;
    uint8 data2 = 0;
};

//-----------------------------------------------------------------------------
//! An open MIDI input device, read through RtMidi: ALSA on Linux, CoreMIDI on
//! macOS and the Windows multimedia API on Windows.
//!
//! The device's messages are queued as they come, read() takes them without
//! waiting.  System exclusive, timing and active sensing messages are left
//! out.
//!
class MidiInput
{
    public:

    //! Makes an RtMidi input, which can throw rt::midi::RtMidiError.
    using Factory = std::unique_ptr<rt::midi::RtMidiIn> (*)();

    //! Returns a new input of the system's MIDI, the default Factory.
    static std::unique_ptr<rt::midi::RtMidiIn> makeSystemInput();

    //! Returns each input device's name, in the order the constructor numbers
    //! them.  A system without MIDI has none.
    //
    //! \param factory makes the inputs, a test's can make pretend devices
    static std::vector<std::string> getDeviceNames(
        Factory factory = makeSystemInput);

    //! Opens a device.
    //
    //! \param device its index in getDeviceNames()
    //! \param factory makes the inputs, as for getDeviceNames()
    explicit MidiInput(uint32 device, Factory factory = makeSystemInput);

    ~MidiInput();

    //! Returns the device's name.
    const std::string & getName() const { return name_; }

    //! Returns the messages waiting, the oldest first.
    std::vector<MidiMessage> read();

    //! Closes the device, which can't be read after.
    void close();

    private:

    std::string name_;
    std::unique_ptr<rt::midi::RtMidiIn> midi_;  //!< null once closed
};

}; // Nsound

// :mode=c++: jEdit modeline
