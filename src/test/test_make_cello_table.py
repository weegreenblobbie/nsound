"""Tests src/examples/make_cello_table.py's shrinking of a fitted note."""

import os
import sys
import unittest

import numpy as np

# make_cello_table is an example, next to this folder.
sys.path.append(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples"))

import make_cello_table as table

N_FRAMES = 80


def fitted() -> table.Fit:
    """Returns a made up fit: 4 harmonics rising for 10 frames from frame 2,
    holding to frame 60, then dying away.  The third is faint, the fourth
    below the floor.
    """
    shape = np.interp(
        np.arange(N_FRAMES), [1, 2, 12, 60, 79], [0.0, 0.1, 1.0, 1.0, 0.0])
    volumes = np.outer([0.5, 0.25, 0.005, 0.00001], shape)
    volumes[1, 20:] *= 1.0 + 0.2 * np.sin(np.arange(N_FRAMES - 20) / 5.0)
    noise = np.outer(shape ** 2, [0.4, 0.002])

    return table.Fit(
        "A3", np.zeros(1), 44100.0, 221.0, np.arange(N_FRAMES) * 2205,
        volumes, np.linspace(-200.0, 200.0, N_FRAMES), noise,
        np.array([0.0, np.pi / 2, -np.pi / 2, 1.0]))


class TestMakeCelloTable(unittest.TestCase):
    """The table's entries."""

    def test_bytes(self):
        """Volumes are stored to a quarter of a dB, faint ones as silent."""
        values = np.array([0.8, 0.4, 0.8 * 10 ** (-59.9 / 20), 0.0007, 0.0])

        level, stored = table.to_bytes(values, 0.25, 20.0)

        self.assertEqual(level, 0.8)
        np.testing.assert_array_equal(stored, [255, 231, 15, 0, 0])

        back = table.from_bytes(level, stored, 0.25, 20.0)

        np.testing.assert_allclose(back[:3], values[:3], rtol=0.015)
        np.testing.assert_array_equal(back[3:], 0.0)

    def test_sections(self):
        """The attack, then the steady part, then the release."""
        onset, start, end, release = table.sections(fitted().volumes)

        self.assertEqual(onset, 2)
        self.assertGreaterEqual(start, onset + table.SHORTEST_ATTACK)
        self.assertLessEqual(start, onset + table.LONGEST_ATTACK)
        self.assertLessEqual(end, release)
        self.assertGreaterEqual(end - start, table.SHORTEST_STEADY)
        self.assertLessEqual(end - start, table.LONGEST_STEADY)

    def test_long_and_short_bodies(self):
        """A long one is cut, the release still follows the whole of it, a short
        one reaches back into the attack.
        """
        long_ = np.ones((1, 200))
        long_[0, 150:] = 0.1

        self.assertEqual(
            table.sections(long_),
            (0, table.SHORTEST_ATTACK, table.SHORTEST_ATTACK
                + table.LONGEST_STEADY, 149))

        short = np.full((1, 60), 0.1)
        short[0, 25:41] = 1.0

        onset, start, end, release = table.sections(short)

        self.assertEqual((start, end, release), (12, 40, 40))

    def test_evening(self):
        """Slow swells are evened out, quick changes stay."""
        frames = np.arange(80.0)
        swell = 1.0 + 0.5 * np.sin(frames * 2.0 * np.pi / 80.0)
        quick = 1.0 + 0.1 * (-1.0) ** frames
        volumes = np.outer(swell * quick, [0.3, 0.4])
        cents = 40.0 * np.sin(frames * 2.0 * np.pi / 80.0) + 5.0 * (-1.0) ** frames

        gains, shifts = table.evening(volumes, cents, 20, 60)

        level = np.sqrt(np.sum((volumes * gains[:, None]) ** 2, axis=1))
        pitch = cents + shifts
        # Away from the ends, where the average sees both sides.
        middle = slice(26, 54)

        self.assertLess(np.ptp(level[26:54:2]) / level[26], 0.05)
        self.assertGreater(np.ptp(level[middle]) / level[26], 0.1)
        self.assertLess(np.ptp(pitch[26:54:2]), 3.0)
        self.assertGreater(np.ptp(pitch[middle]), 7.0)

        # The attack starts as recorded and eases in, the release keeps the
        # last gain.
        np.testing.assert_array_equal(gains[:14], 1.0)
        self.assertTrue(
            min(1.0, gains[20]) <= gains[17] <= max(1.0, gains[20]))
        np.testing.assert_array_equal(gains[60:], gains[59])
        np.testing.assert_array_equal(shifts[60:], shifts[59])

    def test_shrink(self):
        """The entry keeps the audible harmonics of the frames it plays."""
        note = fitted()
        onset, start, end, release = table.sections(note.volumes)

        entry = table.shrink(note)

        # The fourth harmonic is never heard.
        self.assertEqual(entry.volumes.shape[1], 3)
        self.assertEqual(entry.sustain_start, start - onset)
        self.assertEqual(entry.release_start, end - onset)
        self.assertEqual(
            len(entry.volumes),
            end - onset + min(table.LONGEST_RELEASE, N_FRAMES - release) + 1)
        np.testing.assert_array_equal(entry.volumes[-1], 0)
        np.testing.assert_array_equal(entry.noise[-1], 0)
        self.assertEqual(entry.noise.shape, (len(entry.volumes), 2))
        self.assertEqual(entry.cents.dtype, np.int8)
        self.assertEqual(entry.cents.min(), -127)
        np.testing.assert_array_equal(entry.phases, [0, 64, 192])

        # The steady part's harmonics have the usual loudness.
        volumes = table.from_bytes(
            entry.level, entry.volumes, table.VOLUME_STEP_DB, 20.0)
        steady = volumes[entry.sustain_start:entry.release_start]

        self.assertAlmostEqual(
            np.sqrt(np.mean(np.sum(steady ** 2, axis=1) / 2.0)),
            table.NOTE_RMS, delta=0.002)

    def test_source(self):
        """The C++ file holds each note and the table's description."""
        source = table.table_source([table.shrink(fitted())], 44100.0)

        self.assertIn("static const uint8 A3_volumes[] = {", source)
        self.assertIn("{221.0000, 3, ", source)
        self.assertIn("const CelloTable cello_table = {", source)
        self.assertLessEqual(max(map(len, source.splitlines())), 80)

    def test_recordings(self):
        """46 notes, one for each semitone, from their strings."""
        found = table.recordings("folder")

        self.assertEqual(len(found), 46)
        self.assertEqual(found[0][0], "C2")
        self.assertTrue(found[7][1].endswith("sulG.G2.stereo.aif"))
        self.assertEqual(found[-1][0], "A5")


if __name__ == "__main__":
    unittest.main()
