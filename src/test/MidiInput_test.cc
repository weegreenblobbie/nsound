#include <Nsound/MidiInput.h>

#include <RtMidi.h>

#include <catch2/catch_test_macros.hpp>

#include <deque>
#include <memory>
#include <string>
#include <vector>

using namespace Nsound;

namespace
{

//! The pretend MIDI system's devices, and what was done with them.
struct Pretend
{
    std::vector<std::string> devices;
    //! The messages waiting to be read.
    std::deque<std::vector<unsigned char>> messages;
    bool no_system = false;     //!< making an input fails
    bool busy = false;          //!< opening a device fails with an error
    bool deaf = false;          //!< opening a device does nothing
    int opened = -1;            //!< the device last opened
    int n_open = 0;             //!< inputs open now
};

Pretend pretend;

//! The part of RtMidi an input forwards to, over the pretend system.
class PretendApi : public MidiInApi
{
    public:

    PretendApi() : MidiInApi(16) {}

    ~PretendApi() override { closePort(); }

    RtMidi::Api getCurrentApi() override { return RtMidi::RTMIDI_DUMMY; }

    void openPort(unsigned int port, const std::string &) override
    {
        if(pretend.busy)
        {
            throw RtMidiError("in use", RtMidiError::DRIVER_ERROR);
        }

        if(pretend.deaf) return;

        pretend.opened = static_cast<int>(port);
        ++pretend.n_open;
        connected_ = true;
    }

    void closePort() override
    {
        if(connected_) --pretend.n_open;

        connected_ = false;
    }

    unsigned int getPortCount() override
    {
        return static_cast<unsigned int>(pretend.devices.size());
    }

    std::string getPortName(unsigned int port) override
    {
        return pretend.devices.at(port);
    }

    double getMessage(std::vector<unsigned char> * message) override
    {
        message->clear();

        if(!pretend.messages.empty())
        {
            *message = pretend.messages.front();
            pretend.messages.pop_front();
        }

        return 0.0;
    }

    void openVirtualPort(const std::string &) override {}
    void setClientName(const std::string &) override {}
    void setPortName(const std::string &) override {}

    protected:

    void initialize(const std::string &) override {}
};

//! RtMidi's dummy input, with PretendApi in place of its own.
class PretendInput : public RtMidiIn
{
    public:

    PretendInput() : RtMidiIn(RtMidi::RTMIDI_DUMMY)
    {
        // RtMidi destroys rtapi_ itself, so the new one is released to it.
        const std::unique_ptr<MidiApi> dummy(rtapi_);
        rtapi_ = std::make_unique<PretendApi>().release();
    }
};

std::unique_ptr<RtMidiIn>
make_pretend()
{
    if(pretend.no_system)
    {
        throw RtMidiError("no MIDI", RtMidiError::DRIVER_ERROR);
    }

    return std::make_unique<PretendInput>();
}

//! Starts the pretend system over, with two devices.
void
plug_in()
{
    pretend = Pretend{};
    pretend.devices = {"Little Keys", "Pedal Box"};
}

//! Returns a message's three bytes.
std::vector<int>
bytes(const MidiMessage & message)
{
    return {message.status, message.data1, message.data2};
}

} // namespace

TEST_CASE("MidiInput names the devices", "[MidiInput]")
{
    plug_in();

    CHECK(MidiInput::getDeviceNames(make_pretend)
        == std::vector<std::string>{"Little Keys", "Pedal Box"});
}

TEST_CASE("MidiInput finds no devices without MIDI", "[MidiInput]")
{
    plug_in();
    pretend.no_system = true;

    CHECK(MidiInput::getDeviceNames(make_pretend).empty());
    CHECK_THROWS_AS(MidiInput(0, make_pretend), Exception);
}

TEST_CASE("MidiInput opens a device until closed", "[MidiInput]")
{
    plug_in();

    MidiInput input(1, make_pretend);

    CHECK(input.getName() == "Pedal Box");
    CHECK(pretend.opened == 1);
    CHECK(pretend.n_open == 1);

    input.close();

    CHECK(pretend.n_open == 0);
    CHECK_THROWS_AS(input.read(), Exception);
    CHECK_NOTHROW(input.close());
}

TEST_CASE("MidiInput closes its device when destroyed", "[MidiInput]")
{
    plug_in();

    {
        MidiInput input(0, make_pretend);

        CHECK(pretend.n_open == 1);
    }

    CHECK(pretend.n_open == 0);
}

TEST_CASE("MidiInput reads the waiting messages in order", "[MidiInput]")
{
    plug_in();

    MidiInput input(0, make_pretend);

    CHECK(input.read().empty());

    // Of three, two and one bytes.
    pretend.messages = {{0x90, 60, 100}, {0xC1, 7}, {0xF6}, {0xB2, 64, 127}};

    const std::vector<MidiMessage> messages = input.read();

    REQUIRE(messages.size() == 4);
    CHECK(bytes(messages[0]) == std::vector<int>{0x90, 60, 100});
    CHECK(bytes(messages[1]) == std::vector<int>{0xC1, 7, 0});
    CHECK(bytes(messages[2]) == std::vector<int>{0xF6, 0, 0});
    CHECK(bytes(messages[3]) == std::vector<int>{0xB2, 64, 127});
    CHECK(input.read().empty());
}

TEST_CASE("MidiInput refuses a device that isn't there", "[MidiInput]")
{
    plug_in();

    CHECK_THROWS_AS(MidiInput(2, make_pretend), Exception);
    CHECK_THROWS_AS(MidiInput(9, make_pretend), Exception);
    CHECK(pretend.n_open == 0);
}

TEST_CASE("MidiInput reports a device it can't open", "[MidiInput]")
{
    plug_in();

    SECTION("with an error") { pretend.busy = true; }
    SECTION("without one") { pretend.deaf = true; }

    CHECK_THROWS_AS(MidiInput(0, make_pretend), Exception);
    CHECK(pretend.n_open == 0);
}

// The system's own MIDI, whatever devices it has.
TEST_CASE("MidiInput opens each of the system's devices", "[MidiInput]")
{
    const std::vector<std::string> names = MidiInput::getDeviceNames();
    const auto n_devices = static_cast<uint32>(names.size());

    CHECK_THROWS_AS(MidiInput(n_devices), Exception);

    for(uint32 i = 0; i < n_devices; ++i)
    {
        INFO(names[i]);

        MidiInput input(i);

        CHECK(input.getName() == names[i]);
        CHECK_NOTHROW(input.read());
    }
}
