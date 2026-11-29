"""Tests src/examples/fit_note.py on a note made with known harmonics."""

import contextlib
import io
import os
import sys
import tempfile
import unittest

import numpy as np

# fit_note is an example, next to this folder.
sys.path.append(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples"))

import fit_note

SR = 22050.0
PITCH = 221.3
LENGTH = int(1.2 * SR)
# The sounding part, with silence around it.
START, STOP = int(0.1 * SR), int(1.1 * SR)
NOISE = 0.01


def volumes(at: np.ndarray) -> np.ndarray:
    """Returns the note's 3 harmonics' volumes at the samples: the first
    steady, the second dying away, the third rising.
    """
    part = np.clip((at - START) / (STOP - START), 0.0, 1.0)
    fade = np.clip(
        np.minimum(at - START, STOP - at) / (0.02 * SR), 0.0, 1.0)

    return fade * np.array([
        np.full(len(at), 0.4), 0.3 - 0.2 * part, 0.02 + 0.1 * part])


def make_note() -> tuple:
    """Returns the note without and with noise."""
    at = np.arange(LENGTH)
    turned = 2.0 * np.pi * PITCH * at / SR
    clean = sum(
        volume * np.cos(k * turned + 0.7 * k)
        for k, volume in enumerate(volumes(at), 1))
    noise = NOISE * np.random.default_rng(7).standard_normal(LENGTH)
    noise[:START] = 0.0
    noise[STOP:] = 0.0

    return clean, clean + noise


class TestFitNote(unittest.TestCase):
    """The fit of a known note."""

    @classmethod
    def setUpClass(cls):
        """Analyzes the note once."""
        cls.clean, cls.sound = make_note()
        cls.analysis = fit_note.analyze(cls.sound, SR)

    def test_pitch(self):
        """The first guess and the track find the pitch."""
        self.assertAlmostEqual(
            fit_note.first_pitch(self.sound, SR), PITCH, delta=1.0)

        middle = self.analysis.pitch[int(0.3 * SR):int(0.9 * SR)]

        np.testing.assert_allclose(middle, PITCH, atol=0.1)

    def test_harmonics_volumes(self):
        """Each harmonic's volume is measured over time, the rest are quiet."""
        found = self.analysis.volumes()

        for at in (int(0.3 * SR), int(0.9 * SR)):
            np.testing.assert_allclose(
                found[:3, at], volumes(np.array([at]))[:, 0], atol=0.003)
            self.assertLess(found[3:, at].max(), 0.003)

        self.assertEqual(len(found), int(0.45 * SR / PITCH))
        np.testing.assert_allclose(self.analysis.detune()[:3], 0.0, atol=1.0)

    def test_noise_is_what_is_left(self):
        """Taking the harmonics away leaves the noise between them, which new
        noise matches in loudness.  The noise next to a harmonic counts as its
        volume.
        """
        middle = slice(int(0.3 * SR), int(0.9 * SR))
        left = self.sound - self.analysis.exact()

        self.assertGreater(np.std(left[middle]), 0.5 * NOISE)
        self.assertLess(np.std(left[middle]), 0.9 * NOISE)

        hiss = fit_note.make_noise(
            fit_note.measure_noise(left, SR), SR, LENGTH)

        self.assertEqual(len(hiss), LENGTH)
        self.assertAlmostEqual(
            np.std(hiss[middle]), np.std(left[middle]),
            delta=0.2 * NOISE)
        self.assertLess(np.std(hiss[:START // 2]), 0.1 * NOISE)

    def test_averaged(self):
        """A value at each time is weighted most there."""
        times = np.array([0, 4, 8])
        values = np.zeros((2, 12))
        values[0, 4] = 4.0
        values[1] = 3.0

        out = fit_note.averaged(values, times)

        # The weights around a time are a Hann window of 9, they add up to 4.
        np.testing.assert_allclose(out[0], [0.0, 1.0, 0.0], atol=1e-12)
        np.testing.assert_allclose(out[1], 3.0)

    def test_coarse_noise(self):
        """Powers are averaged over 50 ms and ramped between."""
        # 4 frames of 256 samples make 50 ms at this rate.
        powers = np.stack([np.arange(10.0), 2.0 * np.arange(10.0)], axis=1)

        middles, means = fit_note.coarse_powers(powers, 20480.0)

        np.testing.assert_allclose(middles, [1.5, 5.5, 8.5])
        np.testing.assert_allclose(means[:, 0], [1.5, 5.5, 8.5])
        np.testing.assert_allclose(means[:, 1], [3.0, 11.0, 17.0])

        spread = fit_note.spread_powers(middles, means, 10)

        np.testing.assert_allclose(spread[2:9, 0], np.arange(2.0, 9.0))
        self.assertEqual(spread.shape, (10, 2))

    def test_synthesize(self):
        """A table plays its volumes, ramping between frames, and its pitch."""
        times = np.array([0, 100, 200])
        out = fit_note.synthesize(
            SR, times, np.full(3, 300.0),
            np.array([[0.0, 0.5, 0.5], [0.2, 0.2, 0.0]]),
            np.array([0.0, 1.0]), 200)

        for at in (50, 150):
            turned = 2.0 * np.pi * 300.0 * (at + 1) / SR
            first = 0.5 * min(at / 100, 1.0)
            second = 0.2 * min(1.0, (200 - at) / 100)

            self.assertAlmostEqual(
                out[at],
                first * np.cos(turned) + second * np.cos(2 * turned + 1.0))

    def test_genetic_algorithm_finds_the_volumes(self):
        """It matches a spectrum it is given."""
        genetic = fit_note.GeneticFit(SR, PITCH, 4)
        wanted = np.array([0.1, 0.4, 0.0, 0.2])
        at = np.arange(fit_note.GA_SIZE)
        sound = sum(
            volume * np.cos(2.0 * np.pi * k * PITCH * at / SR)
            for k, volume in enumerate(wanted, 1))
        target = fit_note.spectrum(
            sound, fit_note.GA_SIZE // 2, fit_note.GA_SIZE)

        weights, found = genetic.fit(
            target, np.array([1.0, 0.0, 0.0, 0.0]), 1500)

        np.testing.assert_allclose(found, wanted, atol=0.01)
        self.assertAlmostEqual(weights.max(), weights[1])

    def test_main_writes_stages_closer_to_the_original(self):
        """The files are written, and time and noise bring the copy closer."""
        with tempfile.TemporaryDirectory() as folder:
            recording = os.path.join(folder, "note.wav")
            fit_note.write(recording, self.sound, SR)
            out = os.path.join(folder, "fit")

            with contextlib.redirect_stdout(io.StringIO()) as printed:
                fit_note.main([recording, out])

            self.assertIn("pitch 221.", printed.getvalue())
            self.assertEqual(len(os.listdir(out)), 11)

            original = fit_note.read(os.path.join(out, "0_original.wav"))[0][0]
            steady = fit_note.span(original, SR, fit_note.STEADY_DB)
            distance = {}

            for name in (
                    "1_steady", "2_harmonics", "3_harmonics_noise",
                    "4_ga_steady", "5_ga_harmonics", "6_ga_harmonics_noise",
                    "7_harmonics_50ms", "8_harmonics_50ms_noise",
                    "9_harmonics_50ms_coarse_noise"):
                copy = fit_note.read(os.path.join(out, name + ".wav"))[0][0]
                self.assertEqual(len(copy), len(original), name)
                distance[name] = fit_note.spectral_difference(
                    original, copy, steady)

        self.assertLess(distance["2_harmonics"], distance["1_steady"])
        self.assertLess(
            distance["3_harmonics_noise"], distance["2_harmonics"])
        for name in (
                "8_harmonics_50ms_noise", "9_harmonics_50ms_coarse_noise"):
            self.assertLess(distance[name], distance["1_steady"], name)

        self.assertLess(distance["5_ga_harmonics"], distance["4_ga_steady"])
        self.assertLess(
            distance["6_ga_harmonics_noise"], distance["5_ga_harmonics"])


if __name__ == "__main__":
    unittest.main()
