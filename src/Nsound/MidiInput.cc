//-----------------------------------------------------------------------------
//
//  Reads MIDI keyboards, pedals and controllers.
//
//-----------------------------------------------------------------------------

#include <Nsound/MidiInput.h>

#include <RtMidi.h>

using namespace Nsound;

namespace
{

//! The most messages that wait to be read, later ones are dropped.
constexpr unsigned int QUEUE_SIZE = 4096;

} // namespace

std::unique_ptr<RtMidiIn>
MidiInput::
makeSystemInput()
{
    return std::make_unique<RtMidiIn>(
        RtMidi::UNSPECIFIED, "Nsound", QUEUE_SIZE);
}

std::vector<std::string>
MidiInput::
getDeviceNames(Factory factory)
{
    std::vector<std::string> names;

    try
    {
        auto midi = factory();

        for(unsigned int i = 0; i < midi->getPortCount(); ++i)
        {
            names.push_back(midi->getPortName(i));
        }
    }
    catch(const RtMidiError &)
    {
        // The system has no MIDI, e.g. Linux without a sequencer.
        names.clear();
    }

    return names;
}

MidiInput::
MidiInput(uint32 device, Factory factory)
{
    const std::vector<std::string> names = getDeviceNames(factory);

    if(device >= names.size())
    {
        M_THROW("MidiInput::MidiInput(): there is no MIDI input device "
            << device << ", the number of devices is " << names.size());
    }

    name_ = names[device];

    try
    {
        midi_ = factory();
        midi_->openPort(device, "Nsound input");
    }
    catch(const RtMidiError & error)
    {
        M_THROW("MidiInput::MidiInput(): can't open " << name_ << ": "
            << error.getMessage());
    }

    if(!midi_->isPortOpen())
    {
        M_THROW("MidiInput::MidiInput(): can't open " << name_);
    }
}

// Here, where RtMidiIn is complete.
MidiInput::~MidiInput() = default;

std::vector<MidiMessage>
MidiInput::
read()
{
    if(!midi_) M_THROW("MidiInput::read(): " << name_ << " is closed");

    std::vector<MidiMessage> messages;
    std::vector<unsigned char> bytes;

    while(true)
    {
        midi_->getMessage(&bytes);

        // None is left.
        if(bytes.empty()) return messages;

        MidiMessage message;

        message.status = bytes[0];

        if(bytes.size() > 1) message.data1 = bytes[1];
        if(bytes.size() > 2) message.data2 = bytes[2];

        messages.push_back(message);
    }
}

void
MidiInput::
close()
{
    midi_.reset();
}

// :mode=c++: jEdit modeline
