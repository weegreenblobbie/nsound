"""Tests the Cello Python binding."""

import unittest

import Nsound as ns


class TestCello(unittest.TestCase):
    """Cello."""

    def test_a_note(self):
        """The real-time methods play and let go of a note."""
        cello = ns.Cello(sample_rate=22050)

        self.assertIsInstance(cello, ns.Instrument)
        self.assertTrue(cello.isSilent())

        cello.noteOn(frequency=110.0)
        cello.setFrequency(220.0)

        sound = cello.generate(n_samples=22050)

        self.assertEqual(sound.getLength(), 22050)
        self.assertGreater(sound.getAbs().getMax(), 0.1)
        self.assertFalse(cello.isSilent())

        cello.noteOff()
        cello.generate(22050)

        self.assertTrue(cello.isSilent())

        cello.noteOn(110.0)
        cello.reset()

        self.assertTrue(cello.isSilent())

    def test_play(self):
        """play() works as the other instruments' do."""
        sound = ns.Cello(22050).play(0.5, 220.0)

        self.assertEqual(sound.getLength(), 11025)
        self.assertGreater(sound[0].getAbs().getMax(), 0.1)
        self.assertGreater(ns.Cello(8000).play().getLength(), 8000)
        self.assertIn("Nsound::Cello", ns.Cello(8000).getInfo())


if __name__ == "__main__":
    unittest.main()
