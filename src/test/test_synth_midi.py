"""Tests synth_midi.py, with pretend MIDI devices."""

import contextlib
import io
import os
import sys
import types
import unittest
from unittest import mock

# synth_midi.py is an example, next to this folder.
sys.path.append(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples"))

try:
    import pygame
except ImportError:
    pygame = None

if pygame:
    import synth
    import synth_engine as engine
    import synth_midi


# The input devices' names, by id.
DEVICES = ("Little Keys 25", "Big Keys 61", "Pedal Box")


class FakeInput:
    """An Nsound.MidiInput that reads the messages it was given."""

    def __init__(self, messages):
        """Holds messages, each (status, data1, data2)."""
        self.messages = [
            types.SimpleNamespace(status=status, data1=data1, data2=data2)
            for status, data1, data2 in messages]
        self.closed = False

    def read(self):
        """Returns those waiting."""
        taken, self.messages = self.messages, []

        return taken

    def close(self):
        """Closes the input."""
        self.closed = True


@unittest.skipUnless(pygame, "pygame isn't installed")
class TestMidi(unittest.TestCase):
    """synth_midi and synth.py's MIDI options."""

    def setUp(self):
        """Replaces Nsound's MIDI devices with pretend ones."""
        self.opened = {}
        self.messages = {}

        def open_input(device_id):
            self.opened[device_id] = FakeInput(
                self.messages.get(device_id, []))

            return self.opened[device_id]

        open_input.getDeviceNames = lambda: list(DEVICES)

        patch = mock.patch.object(synth_midi.ns, "MidiInput", open_input)
        patch.start()
        self.addCleanup(patch.stop)

    def run_synth(self, *arguments):
        """Runs synth.py's main(), returns what it printed."""
        out = io.StringIO()

        with mock.patch.object(sys, "argv", ["synth.py", *arguments]):
            with contextlib.redirect_stdout(out):
                synth.main()

        return out.getvalue()

    def test_input_devices(self):
        """Each device's id and name."""
        self.assertEqual(
            synth_midi.input_devices(),
            [(0, "Little Keys 25"), (1, "Big Keys 61"), (2, "Pedal Box")])

    def test_find_devices_by_part_of_a_name(self):
        """Any case, several names, each device once, in the devices' order."""
        self.assertEqual(
            synth_midi.find_devices(["pedal", "KEYS 6", "box"]),
            [(1, "Big Keys 61"), (2, "Pedal Box")])
        self.assertEqual(
            synth_midi.find_devices(["keys"]),
            [(0, "Little Keys 25"), (1, "Big Keys 61")])

    def test_find_devices_with_no_names_finds_all(self):
        """Every input."""
        self.assertEqual(
            synth_midi.find_devices([]), synth_midi.input_devices())

    def test_find_devices_refuses_an_unknown_name(self):
        """A name no input has is an error naming it."""
        with self.assertRaisesRegex(ValueError, "drums"):
            synth_midi.find_devices(["pedal", "drums"])

    def test_read_returns_every_waiting_message(self):
        """In order, with the device's name."""
        self.messages[1] = [(0x90, note, 100) for note in range(20, 60)]

        device = synth_midi.MidiInput(1, "Big Keys 61")
        messages = device.read()

        self.assertEqual(
            messages,
            [synth_midi.Message("Big Keys 61", 0x90, note, 100)
                for note in range(20, 60)])
        self.assertEqual(device.read(), [])

        device.close()
        self.assertTrue(self.opened[1].closed)

    def test_describe(self):
        """Each kind of message, channels counted from 1."""
        for data, text in (
                ((0x90, 60, 93), "channel 1: note on 60, velocity 93"),
                ((0x91, 61, 0), "channel 2: note off 61, velocity 0"),
                ((0x82, 62, 40), "channel 3: note off 62, velocity 40"),
                ((0xA3, 63, 12), "channel 4: key pressure 63, value 12"),
                ((0xB4, 64, 127), "channel 5: control change 64, value 127"),
                ((0xC5, 7, 0), "channel 6: program change 7"),
                ((0xD6, 55, 0), "channel 7: channel pressure 55"),
                ((0xE7, 1, 65), "channel 8: pitch bend 129"),
                ((0xEF, 0, 0), "channel 16: pitch bend -8192"),
                ((0xF0, 0x41, 0x10), "system: f0 41 10")):
            self.assertEqual(
                synth_midi.describe(synth_midi.Message("Keys", *data)), text)

    def test_list_option(self):
        """Prints the inputs' names."""
        self.assertEqual(
            self.run_synth("--list-midi"),
            "Little Keys 25\nBig Keys 61\nPedal Box\n")

    def test_monitor_option(self):
        """Prints the chosen devices' messages until Ctrl+C, then closes
        them.
        """
        self.messages[0] = [(0x90, 48, 70)]
        self.messages[1] = [(0xB0, 21, 99)]
        self.messages[2] = [(0xB0, 64, 127)]

        with mock.patch("time.sleep", side_effect=KeyboardInterrupt):
            printed = self.run_synth(
                "--midi-monitor", "--midi", "little", "--midi", "big")

        self.assertEqual(sorted(self.opened), [0, 1])
        self.assertTrue(all(device.closed for device in self.opened.values()))
        self.assertIn(
            "Little Keys 25: channel 1: note on 48, velocity 70\n"
            "Big Keys 61: channel 1: control change 21, value 99\n", printed)
        self.assertNotIn("control change 64", printed)

    def test_midi_options_refused(self):
        """A device that isn't there, to play from or to monitor."""
        for arguments in (
                ("--midi", "drums"),
                ("--midi-monitor", "--midi", "drums")):
            with contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit):
                    self.run_synth(*arguments)

        self.assertEqual(self.opened, {})


@unittest.skipUnless(pygame, "pygame isn't installed")
class TestMidiKeys(unittest.TestCase):
    """Messages to the synth's voices."""

    def setUp(self):
        """Starts with every key and pedal up."""
        self.keys = synth_midi.MidiKeys()

    def send(self, status, data1, data2, device="Keys"):
        """Handles a message, returns True if the voices changed."""
        return self.keys.handle(
            synth_midi.Message(device, status, data1, data2))

    def held(self):
        """Returns (note, velocity) of the voices held."""
        return sorted(
            (key.note, key.velocity)
            for key in self.keys.voices.keys if key.held)

    def test_keys(self):
        """Note on, and off by either message."""
        self.assertTrue(self.send(0x90, 60, 100))
        self.assertTrue(self.send(0x90, 64, 30))
        self.assertEqual(self.held(), [(60, 100), (64, 30)])

        self.assertTrue(self.send(0x80, 60, 40))
        self.assertTrue(self.send(0x90, 64, 0))
        self.assertEqual(self.held(), [])

    def test_sustain_pedal_holds_notes_until_it_is_up(self):
        """Those let go while it is down, not those still down."""
        self.send(0x90, 60, 100)
        self.send(0x90, 64, 30)
        self.assertFalse(self.send(0xB0, 64, 127))
        self.assertFalse(self.send(0x80, 60, 0))
        self.assertEqual(self.held(), [(60, 100), (64, 30)])

        self.assertTrue(self.send(0xB0, 64, 63))
        self.assertEqual(self.held(), [(64, 30)])

    def test_a_pedal_on_another_device_sustains_too(self):
        """A pedal box holds the keyboard's notes."""
        self.send(0xB0, 64, 64, "Pedal Box")
        self.send(0x90, 60, 100)
        self.send(0x80, 60, 0)
        self.assertEqual(self.held(), [(60, 100)])

        self.send(0xB0, 64, 0, "Pedal Box")
        self.assertEqual(self.held(), [])

    def test_a_note_is_held_while_any_device_holds_it(self):
        """The same note on two keyboards."""
        self.send(0x90, 60, 100, "Little Keys")
        self.send(0x90, 60, 80, "Big Keys")
        self.send(0x80, 60, 0, "Little Keys")
        self.assertEqual(self.held(), [(60, 80)])

        self.send(0x80, 60, 0, "Big Keys")
        self.assertEqual(self.held(), [])

    def test_ignores_pads_and_other_messages(self):
        """Notes on channel 10, other control changes and pitch bend."""
        for message in (
                (0x99, 36, 100), (0x89, 36, 0), (0xB0, 1, 127),
                (0xE0, 0, 100), (0xD9, 50, 0)):
            self.assertFalse(self.send(*message))

        self.assertEqual(self.held(), [])

    def test_window_keeps_keys_when_reset(self):
        """The window's controls follow the keys."""
        window = synth.Window()
        window.controls.tempo = 90.0

        self.assertTrue(window.handle_midi(
            synth_midi.Message("Keys", 0x90, 67, 55)))
        window.reset()

        self.assertEqual(window.controls.tempo, 120.0)
        self.assertEqual(
            window.controls.keys[0], engine.Key(67, 55, True, 1))

if __name__ == "__main__":
    unittest.main()
