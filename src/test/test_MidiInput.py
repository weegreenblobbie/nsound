"""Tests Nsound.MidiInput, the tests run without MIDI devices."""

import unittest

import Nsound as ns


class TestMidiInput(unittest.TestCase):
    """What needs no device."""

    def test_device_names(self):
        """A list of names."""
        names = ns.MidiInput.getDeviceNames()

        self.assertIsInstance(names, list)
        self.assertTrue(all(isinstance(name, str) for name in names))

    def test_refuses_a_device_that_is_not_there(self):
        """One past the last."""
        with self.assertRaisesRegex(ns.Exception, "no MIDI input device"):
            ns.MidiInput(len(ns.MidiInput.getDeviceNames()))

    def test_message(self):
        """Its bytes are readable, and start at 0."""
        message = ns.MidiMessage()

        self.assertEqual(
            (message.status, message.data1, message.data2), (0, 0, 0))


if __name__ == "__main__":
    unittest.main()
