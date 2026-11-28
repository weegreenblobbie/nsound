"""Tests synth.py's window, drawn without a display."""

import os
import queue
import sys
import unittest

# synth.py is an example, next to this folder.
sys.path.append(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples"))

# pygame draws into memory.
os.environ["SDL_VIDEODRIVER"] = "dummy"

try:
    import pygame
except ImportError:
    pygame = None

if pygame:
    import synth
    import synth_engine as engine
    import synth_instruments as instruments


@unittest.skipUnless(pygame, "pygame isn't installed")
class TestWindow(unittest.TestCase):
    """Window."""

    @classmethod
    def setUpClass(cls):
        """Starts pygame's display and fonts."""
        pygame.display.init()
        pygame.font.init()
        cls.screen = pygame.display.set_mode(
            (synth.WINDOW_WIDTH, synth.PAD_SIZE))
        cls.font = pygame.font.Font(None, 22)

    @classmethod
    def tearDownClass(cls):
        """Stops pygame."""
        pygame.quit()

    def setUp(self):
        """Makes a new window."""
        self.window = synth.Window()

    def click(self, pos):
        """Presses and lets go of the left button at pos."""
        for kind in (pygame.MOUSEBUTTONDOWN, pygame.MOUSEBUTTONUP):
            self.window.handle(pygame.event.Event(kind, button=1, pos=pos))

    def choose(self, instrument):
        """Chooses an instrument from the list."""
        box = synth.INSTRUMENT_BOX
        self.click(box.center)
        self.click(self.window._menu_item(box, instrument).center)

    def draw(self):
        """Draws the window."""
        self.window.draw(self.screen, self.font)

    def color(self, bar):
        """Returns the color at a slider's left end."""
        return tuple(self.screen.get_at((bar.left + 1, bar.centery)))[:3]

    def test_draws_every_instrument(self):
        """At its defaults, with its check boxes either way, while held, and
        with the list open.
        """
        for i, spec in enumerate(instruments.INSTRUMENTS):
            with self.subTest(spec.name):
                self.choose(i)
                self.assertEqual(self.window.controls.instrument, i)
                self.draw()

                for _, box in self.window._toggles():
                    for _ in range(2):
                        self.click(box.center)
                        self.draw()

                self.window.handle(pygame.event.Event(
                    pygame.MOUSEBUTTONDOWN, button=1, pos=(100, 100)))
                self.draw()
                self.window.handle(pygame.event.Event(
                    pygame.MOUSEBUTTONUP, button=1, pos=(100, 100)))
                self.click(synth.INSTRUMENT_BOX.center)
                self.draw()
                self.click((10 * synth.PAD_SIZE, 0))

    def test_keys_arpeggio_check_boxes(self):
        """Per key, at the start, and the beat's lock, each used only while
        what it belongs to is on.
        """
        def boxes():
            return self.window.controls.per_key, self.window.controls.lock_beat

        def mark(box):
            self.draw()

            return tuple(self.screen.get_at(box.center))[:3]

        self.assertEqual(boxes(), (True, False))

        # Greyed and unused while the arpeggio is off.
        self.assertEqual(mark(synth.PER_KEY_BOX), synth.IDLE_COLOR)
        self.click(synth.PER_KEY_BOX.center)
        self.click(synth.LOCK_BOX.center)
        self.assertEqual(boxes(), (True, False))

        self.click(synth.ARPEGGIO_BOX.center)
        self.assertEqual(mark(synth.PER_KEY_BOX), synth.ACCENT_COLOR)
        self.click(synth.LOCK_BOX.center)
        self.assertEqual(boxes(), (True, True))
        self.assertEqual(mark(synth.LOCK_BOX), synth.ACCENT_COLOR)

        # The lock is unused with one arpeggio for all the keys.
        self.click(synth.PER_KEY_BOX.center)
        self.assertEqual(mark(synth.LOCK_BOX), synth.IDLE_COLOR)
        self.click(synth.LOCK_BOX.center)
        self.assertEqual(boxes(), (False, True))

        copy = engine.Controls.from_list(self.window.controls.to_list())
        self.assertEqual(copy, self.window.controls)

    def test_unused_sliders_are_grey(self):
        """The Cello's envelope is its recordings'."""
        attack, cutoff = synth.EFFECT_BARS[0], synth.EFFECT_BARS[4]
        names = [spec.name for spec in instruments.INSTRUMENTS]

        for name, color in (
                ("Cello", synth.IDLE_COLOR),
                ("Clarinet", synth.ACCENT_COLOR)):
            self.choose(names.index(name))
            # Sliders with something to fill.
            self.window.controls.attack = engine.LONGEST_ATTACK
            self.draw()

            self.assertEqual(self.color(attack), color, name)
            self.assertEqual(self.color(cutoff), synth.ACCENT_COLOR, name)


@unittest.skipUnless(pygame, "pygame isn't installed")
class TestRenderAhead(unittest.TestCase):
    """BackgroundNotes, the renderer's queues in this process."""

    def setUp(self):
        """Makes the queues and the notes."""
        self.requests = queue.Queue()
        self.results = queue.Queue()
        self.notes = synth.BackgroundNotes(self.requests, self.results)

    def render_one(self):
        """Renders the one note asked for, as the renderer would."""
        key = self.requests.get_nowait()
        self.assertTrue(self.requests.empty())
        note = instruments.render_note(key)
        self.results.put((
            key, [samples.toList() for samples in note.channels],
            note.loop_start))

        return key

    def controls(self, name, **changes):
        """Returns Controls for an instrument at its defaults."""
        i = [spec.name for spec in instruments.INSTRUMENTS].index(name)
        values = dict(zip(
            ("param1", "param2", "param3", "param4"),
            instruments.default_values(i)))

        return engine.Controls(instrument=i, **values, **changes)

    def test_renders_one_note_at_a_time(self):
        """The first not here, once the last has come."""
        keys = engine.keys_ahead(self.controls("Pluck"))[:3]

        self.notes.render_ahead(keys)
        self.notes.render_ahead(keys)
        self.assertEqual(self.render_one(), keys[0])

        self.notes.render_ahead(keys)
        self.assertEqual(self.render_one(), keys[1])

        self.notes.render_ahead(keys)
        self.assertEqual(self.render_one(), keys[2])

        self.notes.render_ahead(keys)
        self.assertTrue(self.requests.empty())
        self.assertEqual(list(self.notes.notes), keys)

    def test_a_note_rendered_ahead_plays_at_once(self):
        """A key's first press asks for nothing, and sounds."""
        controls = self.controls("Pluck", tempo=90.0, note_value=3)
        keys = engine.keys_ahead(controls)

        # Middle C is first.
        self.notes.render_ahead(keys)
        self.assertEqual(self.render_one().note, 60)

        player = engine.Synth(self.notes)
        controls.keys = (engine.Key(60, 100, True, 1),) + controls.keys[1:]
        sound = player.render(controls, 0.01)

        self.assertTrue(self.requests.empty())
        self.assertGreater(sound[0].getAbs().getMax(), 0.0)

    def test_keys_ahead(self):
        """Each rendered instrument's notes, up to its highest, and none for
        those that make their sound as they go.
        """
        for spec in instruments.INSTRUMENTS:
            with self.subTest(spec.name):
                keys = engine.keys_ahead(self.controls(spec.name))
                rendered = bool(spec.render) and not (
                    spec.granular or spec.oscillator or spec.realtime)

                self.assertEqual(bool(keys), rendered)

                if rendered:
                    notes = sorted(key.note for key in keys)
                    self.assertEqual(notes, list(range(28, 97)))
                    self.assertEqual(keys[0].n_samples == 0, spec.held)

        # They fit the cache, with room to spare.
        self.assertLess(len(engine.AHEAD_NOTES), self.notes.size)


if __name__ == "__main__":
    unittest.main()
