"""Tests the Generator's Python binding."""

import unittest

import Nsound as ns


class TestChorus(unittest.TestCase):
    """Generator.setChorus()."""

    def setUp(self):
        """A Generator at 8 Hz playing a ramp, 0 to 7 / 8."""
        self.gen = ns.Generator(8, ns.Buffer([i / 8 for i in range(8)]))

    def test_chosen_voices_from_lists(self):
        """The output is the average of the voices asked for."""
        self.gen.setChorus([0.0, 1.0], [0.0, 0.5])

        self.assertEqual(
            self.gen.generate(1.0, 1.0).toList(),
            [0.4375, 0.125, 0.3125, 0.5, 0.6875, 0.375, 0.5625, 0.25])

    def test_chosen_voices_from_buffers(self):
        """Buffers work as the lists do."""
        self.gen.setChorus(
            detunes=ns.Buffer([0.0]), phases=ns.Buffer([0.25]))

        self.assertEqual(
            self.gen.generate(1.0, 1.0).toList(),
            [0.375, 0.5, 0.625, 0.75, 0.875, 0.0, 0.125, 0.25])

    def test_random_voices(self):
        """The number of voices and a spread still work."""
        self.gen.setChorus(1, 0.0)

        self.assertEqual(self.gen.generate(1.0, 1.0)[0], 0.125)

        self.gen.setChorus(0)

        self.assertEqual(self.gen.generate(1.0, 1.0)[1], 0.125)

    def test_mismatched_lengths(self):
        """Each voice needs both values."""
        with self.assertRaises(Exception):
            self.gen.setChorus([0.0, 0.1], [0.0])


class TestPulse(unittest.TestCase):
    """Pulse."""

    def test_half_width_is_half_a_square(self):
        """The constructor's arguments and generate() reach the wave."""
        pulse = ns.Pulse(
            sample_rate=1000, pulse_width=0.5, units=ns.Pulse.PULSE_PERCENT,
            n_harmonics=9)
        square = ns.Square(1000, 5)

        difference = (
            2.0 * pulse.generate(0.5, 7.0) - square.generate(0.5, 7.0))

        self.assertLess(difference.getAbs().getMax(), 1e-12)

    def test_buffers_of_widths(self):
        """generate2() takes Buffers, and the width changes the sound."""
        pulse = ns.Pulse(1000, 0.2, ns.Pulse.PULSE_PERCENT, 31)
        frequencies = ns.Buffer([10.0] * 100)
        sound = pulse.generate2(0.1, frequencies, ns.Buffer([0.7] * 100))

        self.assertEqual(sound.getLength(), 100)
        self.assertAlmostEqual(sound[35], 0.3, delta=0.05)


if __name__ == "__main__":
    unittest.main()
