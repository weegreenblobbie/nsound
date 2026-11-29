"""synth.py's MIDI input devices, read through Nsound.MidiInput."""

import dataclasses
import time

import Nsound as ns

import synth_engine as engine

# The seconds the monitor waits between looks for messages.
MONITOR_WAIT = 0.005

# A channel message's kind, the upper half of its status.
NOTE_OFF = 0x80
NOTE_ON = 0x90
KEY_PRESSURE = 0xA0
CONTROL_CHANGE = 0xB0
PROGRAM_CHANGE = 0xC0
CHANNEL_PRESSURE = 0xD0
PITCH_BEND = 0xE0
SYSTEM = 0xF0

# The sustain pedal's control change, held down from PEDAL_DOWN up.
SUSTAIN_PEDAL = 64
PEDAL_DOWN = 64
# The channel drum pads send on, the tenth, counted from 0.
PAD_CHANNEL = 9


@dataclasses.dataclass(frozen=True)
class Message:
    """A message from a MIDI device."""

    device: str     # its name
    status: int
    data1: int
    data2: int


def input_devices() -> list:
    """Returns (id, name) of each MIDI input device."""
    return list(enumerate(ns.MidiInput.getDeviceNames()))


def find_devices(names: list) -> list:
    """Returns (id, name) of each input device whose name contains one of
    names, in any case, or of every input device when names is empty.

    Raises ValueError for a name no input device contains.
    """
    devices = input_devices()

    for wanted in names:
        if not any(wanted.lower() in name.lower() for _, name in devices):
            raise ValueError(
                "no MIDI input device is named like '%s', there are: %s" % (
                    wanted,
                    ", ".join(name for _, name in devices) or "none"))

    return [
        (device_id, name) for device_id, name in devices
        if not names
        or any(wanted.lower() in name.lower() for wanted in names)]


class MidiInput:
    """An open MIDI input device."""

    def __init__(self, device_id: int, name: str) -> None:
        """Opens a device input_devices() found."""
        self.name = name
        self.input = ns.MidiInput(device_id)

    def read(self) -> list:
        """Returns the Messages waiting, without waiting for more."""
        return [
            Message(self.name, message.status, message.data1, message.data2)
            for message in self.input.read()]

    def close(self) -> None:
        """Closes the device."""
        self.input.close()


class MidiKeys:
    """Turns the devices' keys and sustain pedals into the synth's voices.

    A note is held while a key of it is down, or after that while a sustain
    pedal is.  Drum pads are ignored.
    """

    def __init__(self) -> None:
        """Starts with every key and pedal up."""
        self.voices = engine.KeyVoices()
        self.down = set()       # the keys down, (device, channel, note)
        self.pedals = set()     # the pedals down, (device, channel)

    def handle(self, message: Message) -> bool:
        """Takes a message, returns True if it changed the voices."""
        kind = message.status & 0xF0
        channel = message.status & 0x0F
        source = message.device, channel

        if kind in (NOTE_ON, NOTE_OFF) and channel != PAD_CHANNEL:
            note, velocity = message.data1, message.data2

            # A note on without velocity ends the note.
            if kind == NOTE_ON and velocity:
                self.down.add(source + (note,))
                self.voices.press(note, velocity)
                return True

            self.down.discard(source + (note,))

        elif kind == CONTROL_CHANGE and message.data1 == SUSTAIN_PEDAL:
            if message.data2 >= PEDAL_DOWN:
                self.pedals.add(source)
            else:
                self.pedals.discard(source)

        else:
            return False

        return self._release()

    def _release(self) -> bool:
        """Lets go the notes nothing holds, returns True if there were any."""
        if self.pedals:
            return False

        down = {note for _, _, note in self.down}
        done = [
            key.note for key in self.voices.keys
            if key.held and key.note not in down]

        for note in done:
            self.voices.release(note)

        return bool(done)


def describe(message: Message) -> str:
    """Returns the message in words, channels counted from 1."""
    kind = message.status & 0xF0
    first, second = message.data1, message.data2

    if kind == SYSTEM:
        return "system: %02x %02x %02x" % (message.status, first, second)

    # A note on without velocity ends the note.
    if kind == NOTE_OFF or (kind == NOTE_ON and second == 0):
        text = "note off %d, velocity %d" % (first, second)
    elif kind == NOTE_ON:
        text = "note on %d, velocity %d" % (first, second)
    elif kind == KEY_PRESSURE:
        text = "key pressure %d, value %d" % (first, second)
    elif kind == CONTROL_CHANGE:
        text = "control change %d, value %d" % (first, second)
    elif kind == PROGRAM_CHANGE:
        text = "program change %d" % first
    elif kind == CHANNEL_PRESSURE:
        text = "channel pressure %d" % first
    elif kind == PITCH_BEND:
        # 14 bits, the low 7 first, centered on 0.
        text = "pitch bend %d" % (first + 128 * second - 8192)
    else:
        return "data: %02x %02x %02x" % (message.status, first, second)

    return "channel %d: %s" % ((message.status & 0x0F) + 1, text)


def monitor(devices: list) -> None:
    """Prints the messages of the devices, each (id, name), until Ctrl+C."""
    inputs = [MidiInput(device_id, name) for device_id, name in devices]

    for device in inputs:
        print("Listening to %s" % device.name)

    print("Press Ctrl+C to quit.", flush=True)

    try:
        while True:
            for device in inputs:
                for message in device.read():
                    print(
                        "%s: %s" % (message.device, describe(message)),
                        flush=True)

            time.sleep(MONITOR_WAIT)

    except KeyboardInterrupt:
        pass

    finally:
        for device in inputs:
            device.close()
