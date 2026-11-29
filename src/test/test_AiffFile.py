"""Tests loading AIFF files from Python."""

import os
import struct
import tempfile
import unittest

import Nsound as ns


def chunk(name, body):
    """Returns an IFF chunk."""
    return name + struct.pack(">I", len(body)) + body + b"\0" * (len(body) % 2)


class TestAiffFile(unittest.TestCase):
    """AudioStream and Buffer on an AIFF file."""

    def setUp(self):
        """Writes 2 channels of 3 samples at 44100 Hz, 16 bit."""
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = os.path.join(folder.name, "sound.aiff")

        rate = struct.pack(">HQ", 0x400E, 44100 << 48)
        common = struct.pack(">hIh", 2, 3, 16) + rate
        samples = struct.pack(">6h", 32767, -100, 200, -300, 400, -500)
        body = (b"AIFF" + chunk(b"COMM", common)
            + chunk(b"SSND", bytes(8) + samples))

        with open(self.path, "wb") as out:
            out.write(chunk(b"FORM", body))

    def test_audio_stream(self):
        """Both channels and the sample rate are read."""
        sound = ns.AudioStream(self.path)

        self.assertEqual(sound.getSampleRate(), 44100.0)
        self.assertEqual(sound.getNChannels(), 2)

        for channel, expected in enumerate(
                ([32767, 200, 400], [-100, -300, -500])):
            for sample, value in zip(sound[channel].toList(), expected):
                self.assertAlmostEqual(sample, value / 32767.0)

    def test_buffer(self):
        """The first channel is read."""
        sound = ns.Buffer(self.path)

        self.assertEqual(sound.getLength(), 3)
        self.assertAlmostEqual(sound[2], 400 / 32767.0)

    def test_damaged_file(self):
        """A file cut short raises."""
        with open(self.path, "r+b") as out:
            out.truncate(40)

        with self.assertRaises(Exception):
            ns.AudioStream(self.path)


if __name__ == "__main__":
    unittest.main()
