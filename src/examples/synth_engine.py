"""synth.py's chord synthesizer: turns the controls into sound.

The window writes the Controls, the sound's process reads them and renders the
sound a chunk at a time with Synth.  Nothing here uses pygame or a sound card.
Bebot's, the Granulator's, the Piano's and the real-time instruments' sound is
generated here, the other instruments' rendered notes are played by NotePlayer.
"""

import dataclasses
import math
import typing

import Nsound as ns

import synth_chorus
import synth_instruments as instruments

SR = instruments.SR

# The pad's lowest root note in Hz, at its bottom, and in MIDI note numbers.
# The highest, at its top, is the instrument's high_frequency.
LOW_FREQUENCY = 40.0
LOW_NOTE = 69.0 + 12.0 * math.log2(LOW_FREQUENCY / 440.0)

# The chord qualities: name and the semitones of its notes above the root.
# The first, the default, is the root alone.
CHORDS = (
    ("None", (0,)),
    ("Major", (0, 4, 7)),
    ("Minor", (0, 3, 7)),
    ("Sus2", (0, 2, 7)),
    ("Sus4", (0, 5, 7)),
    ("Dim", (0, 3, 6)),
    ("Aug", (0, 4, 8)),
    ("Maj7", (0, 4, 7, 11)),
    ("Min7", (0, 3, 7, 10)),
)

N_VOICES = max(len(offsets) for _, offsets in CHORDS)
# The keyboard keys that can sound at once.
N_KEYS = 16
LOUDEST_VELOCITY = 127

# The arpeggio's tempo range, in beats per minute.  A beat is a quarter note.
LOW_TEMPO = 40.0
HIGH_TEMPO = 240.0

# The arpeggio's note values: name and length in beats.  T is a triplet.
NOTE_VALUES = (
    ("1", 4.0),
    ("1/2", 2.0),
    ("1/4", 1.0),
    ("1/8", 0.5),
    ("1/16", 0.25),
    ("1/8T", 1.0 / 3.0),
    ("1/16T", 1.0 / 6.0),
)

# The seconds a voice's volume takes to ramp between silent and full without
# clicking, and the envelope's release at the start.
ATTACK_SECONDS = 0.01
RELEASE_SECONDS = 0.05
# The steps in a semitone of a grain's pitch, and in a sample of its start.
PITCH_STEPS = 16
START_STEPS = 8

# The envelope's shortest ramp, a shorter one would click.
SHORTEST_RAMP = 0.002
# The part of each step a held instrument's arpeggio of one note sounds for, so
# its repeats are heard.
ONE_NOTE_GATE = 0.5
# The notes rendered ahead of being played, from the pad's lowest to C7, those
# nearest middle C first.
AHEAD_NOTES = tuple(sorted(range(28, 97), key=lambda note: abs(note - 60)))

# The longest envelope times.
LONGEST_ATTACK = 2.0
LONGEST_DECAY = 2.0
LONGEST_RELEASE = 3.0

# The filter's cutoff range.  FilterLowPassMoogVcf blows up above it.
LOW_CUTOFF = 100.0
HIGH_CUTOFF = 12000.0
# Its resonance's limit, from 0.9 on it rings by itself.
MAX_RESONANCE = 0.85


@dataclasses.dataclass(frozen=True)
class Key:
    """A keyboard key's voice."""

    note: int = 0           # its MIDI note
    velocity: int = 0       # how hard it was hit, 1 to LOUDEST_VELOCITY
    held: bool = False      # it is down
    presses: int = 0        # how many times this voice was pressed


class KeyVoices:
    """Gives each key pressed on a keyboard one of N_KEYS voices.

    A key takes the voice released the longest ago, one never used first, and
    when every voice is held the one pressed the longest ago.
    """

    def __init__(self) -> None:
        """Starts with every voice silent."""
        self.keys = [Key()] * N_KEYS
        # When each voice was last pressed or released, counting those.
        self.changed = [0] * N_KEYS
        self.changes = 0

    def press(self, note: int, velocity: int) -> None:
        """Starts note, over again if it is already held."""
        i = self._held(note)

        if i is None:
            i = min(
                range(N_KEYS),
                key=lambda i: (self.keys[i].held, self.changed[i]))

        self._set(i, Key(note, velocity, True, self.keys[i].presses + 1))

    def release(self, note: int) -> None:
        """Lets note go, if it is held."""
        i = self._held(note)

        if i is not None:
            self._set(i, dataclasses.replace(self.keys[i], held=False))

    def _held(self, note: int) -> typing.Optional[int]:
        """Returns the voice holding note, or None."""
        for i, key in enumerate(self.keys):
            if key.held and key.note == note:
                return i

        return None

    def _set(self, i: int, key: Key) -> None:
        """Changes voice i to key."""
        self.changes += 1
        self.changed[i] = self.changes
        self.keys[i] = key


@dataclasses.dataclass
class Controls:
    """What the player has set, as numbers so processes can share them."""

    y: float = 0.0          # 0 bottom to 1 top, the root note
    held: bool = False      # the mouse button is down on the pad
    presses: int = 0        # how many times it went down
    chord: int = 0          # index into CHORDS
    snap: bool = False      # the root moves in whole semitones
    arpeggio: bool = False  # the chord's notes play one at a time
    tempo: float = 120.0    # the arpeggio's beats per minute
    note_value: int = 4     # index into NOTE_VALUES, each step's length
    level1: float = 1.0     # each chord note's volume, 0 to 1, from the root
    level2: float = 1.0
    level3: float = 1.0
    level4: float = 1.0
    instrument: int = instruments.BEBOT   # index into instruments.INSTRUMENTS
    param1: float = 0.0     # the instrument's own controls' values, Bebot's
                            # first is its brightness, 0 to 1
    param2: float = 0.0
    param3: float = 0.0
    param4: float = 0.0
    attack: float = 0.0     # the envelope's seconds to rise to full,
    decay: float = 0.0      # its seconds to fall to the sustain level,
    sustain: float = 1.0    # that level, 0 to 1,
    release: float = RELEASE_SECONDS  # and its seconds to fade out
    cutoff: float = HIGH_CUTOFF   # the low pass filter's, in Hz
    resonance: float = 0.0  # and its resonance, 0 to MAX_RESONANCE
    normalize: bool = True  # rendered notes' loudness is evened out
    chorus: bool = False    # the chorus is on, its voices,
    chorus_voices: int = 2
    chorus_detune: float = 12.0   # their detune in cents,
    chorus_rate: float = 0.8      # swings a second,
    chorus_mix: float = 1.0       # volume, 0 to 1,
    chorus_width: float = 0.5     # and spread between the sides, 0 to 1
    per_key: bool = True    # each key has its own arpeggio, else all of them
                            # make one
    lock_beat: bool = False  # those arpeggios share one beat
    # The voices' MIDI notes in place of the pad's and the chord's, in a key's
    # or the keys' arpeggio's Controls, which the processes don't share.
    notes: tuple = ()
    # The keyboard's N_KEYS voices.  The last field, see to_list().
    keys: tuple = (Key(),) * N_KEYS

    def levels(self) -> tuple:
        """Returns the chord notes' volumes, from the root up."""
        return self.level1, self.level2, self.level3, self.level4

    def values(self) -> tuple:
        """Returns the instrument's parameter values."""
        return (
            self.param1, self.param2, self.param3, self.param4)

    def for_key(self, key: Key) -> "Controls":
        """Returns a key's Controls: its note with the chord above it, held and
        presses in place of the mouse's, the note levels scaled by its velocity,
        and the arpeggio only if each key has its own.
        """
        gain = velocity_gain(key.velocity)
        highest = instruments.INSTRUMENTS[self.instrument].highest_note
        notes = tuple(
            min(key.note + offset, highest)
            for offset in CHORDS[self.chord][1])

        return dataclasses.replace(
            self, notes=notes, held=key.held, presses=key.presses,
            arpeggio=self.arpeggio and self.per_key,
            level1=self.level1 * gain,
            level2=self.level2 * gain, level3=self.level3 * gain,
            level4=self.level4 * gain)

    def to_list(self) -> list:
        """Returns the fields before notes as floats, in order, then each
        key's.
        """
        *fields, _, _ = dataclasses.fields(self)
        values = [getattr(self, field.name) for field in fields]

        for key in self.keys:
            values += dataclasses.astuple(key)

        return [float(value) for value in values]

    @classmethod
    def from_list(cls, values: list) -> "Controls":
        """Returns the Controls to_list() made values from."""
        def typed(kind: type, values: list) -> list:
            """Returns values as the types of kind's fields."""
            return [
                field.type(value)
                for field, value in zip(dataclasses.fields(kind), values)]

        n_fields = len(dataclasses.fields(cls)) - 2
        width = len(dataclasses.fields(Key))
        keys = tuple(
            Key(*typed(Key, values[start:start + width]))
            for start in range(n_fields, len(values), width))

        return cls(*typed(cls, values[:n_fields]), keys=keys)


def velocity_gain(velocity: int) -> float:
    """Returns a key's volume, 0 to 1, curved so soft playing is heard."""
    return (velocity / LOUDEST_VELOCITY) ** 0.5


def note_frequency(note: float) -> float:
    """Returns the frequency in Hz of a MIDI note number, A4 = 69 = 440 Hz."""
    return 440.0 * 2.0 ** ((note - 69.0) / 12.0)


def high_note(instrument: int) -> float:
    """Returns the MIDI note at the top of an instrument's pad."""
    high = instruments.INSTRUMENTS[instrument].high_frequency

    return 69.0 + 12.0 * math.log2(high / 440.0)


def semitones(instrument: int) -> range:
    """Returns the whole semitones on an instrument's pad."""
    return range(math.ceil(LOW_NOTE), math.floor(high_note(instrument)) + 1)


def root_note(
    y: float, snap: bool, instrument: int = instruments.BEBOT
) -> float:
    """Returns the root's MIDI note at height y, 0 to 1, on the pad."""
    note = LOW_NOTE + y * (high_note(instrument) - LOW_NOTE)

    if snap:
        # The nearest semitone inside the range.
        inside = semitones(instrument)

        return float(max(inside[0], min(round(note), inside[-1])))

    return note


@dataclasses.dataclass(frozen=True)
class VoiceNote:
    """The note a voice is asked to play."""

    pitch: float        # its MIDI note, between semitones when not snapping
    semitone: int       # the whole semitone a rendered instrument renders


def voice_notes(controls: Controls) -> list:
    """Returns each voice's VoiceNote, at most N_VOICES: those of the
    Controls' notes, or without them the chord's from the pad's root up.
    """
    if controls.notes:
        return [VoiceNote(float(note), note) for note in controls.notes]

    root = root_note(controls.y, controls.snap, controls.instrument)
    # A chord's semitones keep their intervals above the root's, which stays on
    # the pad.
    semitone = int(root_note(controls.y, True, controls.instrument))
    highest = instruments.INSTRUMENTS[controls.instrument].highest_note

    return [
        VoiceNote(
            min(root + offset, highest), min(semitone + offset, highest))
        for offset in CHORDS[controls.chord][1]]


def mix(low: float, high: float, amount: float) -> float:
    """Returns the value amount, 0 to 1, of the way from low to high."""
    return low + amount * (high - low)


def approach(gain: float, target: float, max_change: float) -> float:
    """Returns gain moved toward target by at most max_change."""
    # The small number keeps a rounding error from leaving a faded voice just
    # above silent.
    if abs(target - gain) > max_change + 1e-9:
        return gain + math.copysign(max_change, target - gain)

    return target


class Voice:
    """One note of the chord: bebot's pulsed, decaying sine."""

    def __init__(self) -> None:
        """Creates the generators, silent."""
        self.carrier = ns.Sine(SR)
        self.carrier.setRealtime(True)

        self.shape = ns.Triangle(SR, 0.02, 0.02)
        self.shape.setRealtime(True)

        self.pulse = ns.GeneratorDecay(SR)
        self.pulse.setRealtime(True)
        self.pulse.addSlaveSync(self.carrier)

    def reset(self) -> None:
        """Starts the generators over."""
        self.carrier.reset()
        self.pulse.reset()
        self.shape.reset()

    def render(
        self,
        duration: float,
        frequencies: ns.Buffer,
        carrier_frequencies: ns.Buffer,
        decays: ns.Buffer,
    ) -> ns.Buffer:
        """Returns the next duration seconds of the note, within -1 to 1."""
        # The pulse goes first, it tells the carrier when to start over.
        sound = self.pulse.generate2(duration, frequencies, decays)
        sound *= self.carrier.generate(duration, carrier_frequencies)
        sound += 1.0
        sound *= self.shape.generate(duration, frequencies)
        sound /= 2.0

        return sound


class Envelope:
    """A volume that moves in straight lines through points in time."""

    def __init__(self) -> None:
        """Starts silent."""
        self.level = 0.0
        self.time = 0               # in samples, from the first point
        self.points = [(0, 0.0)]    # each (time, level)

    def trigger(self, attack: float, decay: float, sustain: float) -> None:
        """Rises from the level now to full, then falls to sustain."""
        self._head((attack, 1.0), (decay, sustain))

    def release(self, seconds: float) -> None:
        """Falls from the level now to silence."""
        self._head((seconds, 0.0))

    def finished(self) -> bool:
        """Returns True when it has fallen silent for good."""
        end, level = self.points[-1]

        return level == 0.0 and self.time >= end

    @classmethod
    def hit(cls, controls: Controls, n_samples: float) -> "Envelope":
        """Returns a struck note's envelope: attack, decay to sustain, and the
        release at the end of its n_samples.
        """
        envelope = cls()

        # No attack is the note's own, which a ramp would soften.
        attack = round(controls.attack * SR)
        decay = round(max(controls.decay, SHORTEST_RAMP) * SR)
        envelope.points = [(0, 1.0 if attack == 0 else 0.0)]

        if attack:
            envelope.points.append((attack, 1.0))

        envelope.points.append((attack + decay, controls.sustain))

        end = max(1, int(n_samples))
        release = round(max(controls.release, SHORTEST_RAMP) * SR)
        # A release longer than the note starts when the attack ends.
        knee = max(end - release, min(attack, end - 1))

        level = envelope._level_at(knee)
        envelope.points = [p for p in envelope.points if p[0] < knee]
        envelope.points += [(knee, level), (end, 0.0)]
        envelope.level = envelope.points[0][1]

        return envelope

    def read(self, n_samples: int) -> ns.Buffer:
        """Returns the next n_samples of the volume."""
        line = ns.Buffer()
        lines = ns.Generator(SR)

        while n_samples:
            # Up to the next point, or all the rest after the last.
            later = [time for time, _ in self.points if time > self.time]
            length = n_samples

            if later:
                length = min(n_samples, later[0] - self.time)

            end = self._level_at(self.time + length)
            line << lines.drawLine(
                length / SR, self._level_at(self.time), end)

            self.time += length
            self.level = end
            n_samples -= length

        return line

    def _head(self, *ramps: tuple) -> None:
        """Starts ramps, each (seconds, level), from the level now."""
        self.time = 0
        self.points = [(0, self.level)]

        for seconds, level in ramps:
            length = round(max(seconds, SHORTEST_RAMP) * SR)
            self.points.append((self.points[-1][0] + length, level))

    def _level_at(self, time: float) -> float:
        """Returns the volume at time."""
        for (start, low), (end, high) in zip(self.points, self.points[1:]):
            if time < end:
                return mix(low, high, (time - start) / (end - start))

        return self.points[-1][1]


@dataclasses.dataclass
class Playing:
    """A rendered note being played."""

    note: instruments.Note
    position: float     # the next sample, between two when bent
    gain: float         # where the volume's ramp has reached
    volume: float       # where it heads
    presses: int        # the press it started in
    number: int         # the MIDI note it was rendered at
    # Samples read for each one played, 1 is the rendered pitch, and where
    # it heads over the next read.
    rate: float = 1.0
    end_rate: float = 1.0

    # A struck note's volume over its length.
    envelope: "Envelope" = None

    def bend(self, pitch: float) -> None:
        """Heads for the MIDI pitch, by playing faster or slower."""
        self.end_rate = 2.0 ** ((pitch - self.number) / 12.0)

    def read(self, n_samples: int) -> list:
        """Returns each channel's next n_samples, silent after the end."""
        if (self.rate == self.end_rate == 1.0
                and self.position == int(self.position)):
            out = self._samples(int(self.position), n_samples)
            self._advance(n_samples)

            return out

        # The rate ramps to its end, samples between two are interpolated.
        change = (self.end_rate - self.rate) / n_samples
        start = int(self.position)
        offsets = []
        offset = self.position - start

        for i in range(n_samples):
            offsets.append(offset)
            offset += self.rate + change * i

        spans = [
            span.toList()
            for span in self._samples(start, int(offsets[-1]) + 2)]

        out = [
            ns.Buffer([
                span[int(o)] + (span[int(o) + 1] - span[int(o)]) * (o % 1.0)
                for o in offsets])
            for span in spans]

        self._advance(start + offset - self.position)
        self.rate = self.end_rate

        return out

    def _advance(self, n_samples: float) -> None:
        """Moves the position on, around a repeating note's end."""
        self.position += n_samples
        length = self.note.channels[0].getLength()

        if self.note.loop_start is not None:
            while self.position > length:
                self.position -= length - self.note.loop_start

    def _samples(self, position: int, n_samples: int) -> list:
        """Returns each channel's n_samples from position, as the note plays:
        repeating, or silent after its end.
        """
        channels = self.note.channels
        out = [ns.Buffer() for _ in channels]

        while n_samples:
            if position >= channels[0].getLength():
                if self.note.loop_start is None:
                    for part in out:
                        part << ns.Buffer.zeros(n_samples)

                    break

                position = self.note.loop_start

            length = min(
                n_samples, channels[0].getLength() - position)

            for part, samples in zip(out, channels):
                part << samples.subbuffer(position, length)

            position += length
            n_samples -= length

        return out

    def finished(self) -> bool:
        """Returns True after the last sample of a note that doesn't repeat."""
        return (self.note.loop_start is None
            and self.position >= self.note.channels[0].getLength())


def note_keys(controls: Controls, semitones: list) -> list:
    """Returns the NoteKey of each semitone's rendered note."""
    spec = instruments.INSTRUMENTS[controls.instrument]
    n_samples = 0

    if not spec.held:
        beats = NOTE_VALUES[controls.note_value][1]
        n_samples = round(beats * 60.0 / controls.tempo * SR)

    return [
        instruments.NoteKey(
            controls.instrument, semitone, n_samples, controls.values(),
            controls.normalize)
        for semitone in semitones]


def keys_ahead(controls: Controls) -> list:
    """Returns the NoteKeys of the AHEAD_NOTES the instrument can play as the
    Controls have it, none for an instrument that doesn't render whole notes.
    """
    spec = instruments.INSTRUMENTS[controls.instrument]

    if not spec.render or spec.granular or spec.oscillator or spec.realtime:
        return []

    return note_keys(
        controls,
        [note for note in AHEAD_NOTES if note <= spec.highest_note])


class NotePlayer:
    """Plays rendered notes for the chord or arpeggio the Controls ask for.

    A held instrument's notes sound while the mouse is held.  Another's are
    hit once each note value while held, and ring out when it is released.
    """

    def __init__(self, notes: instruments.NoteCache) -> None:
        """Creates a silent player getting its notes from notes."""
        self.notes = notes
        self.clear()

    def clear(self) -> None:
        """Stops every note."""
        # The note of each of the chord's positions, and those fading out.
        self.playing = [None] * N_VOICES
        self.fading = []
        # What last started each position's note.
        self.triggers = [None] * N_VOICES
        # A struck note waiting to be rendered: (key, volume, pitch).
        self.waiting = [None] * N_VOICES

    def is_silent(self) -> bool:
        """Returns True when no note sounds or is about to."""
        return not (any(self.playing) or self.fading or any(self.waiting))

    def render(
        self, controls: Controls, parts: list, sounding: bool
    ) -> list:
        """Returns the left and right sound of the chunk's parts."""
        spec = instruments.INSTRUMENTS[controls.instrument]
        held = spec.held
        notes = voice_notes(controls)
        keys = note_keys(controls, [note.semitone for note in notes])

        # Every note of the chord is asked for, ready for the arpeggio.
        if sounding:
            for key in keys:
                self.notes.get(key)

        total = [ns.Buffer(), ns.Buffer()]

        for length, targets, step in parts:
            for i in range(N_VOICES):
                wanted = (sounding and i < len(notes)
                    and (not controls.arpeggio or step % len(notes) == i))

                if wanted:
                    self._trigger(
                        i, keys[i], notes[i].pitch, step, targets[i], controls,
                        held)

                self._start_waiting(i, controls)

                note = self.playing[i]

                if note is None:
                    continue

                # A struck note rings on after the release.
                if sounding:
                    note.volume = targets[i]

                # A held note glides with the mouse when not snapping, even
                # while the note nearer its new pitch is being rendered.
                if (held and sounding and i < len(notes)
                        and not controls.snap):
                    note.bend(notes[i].pitch)


            for side, part in zip(total, self._mix(length)):
                side << part

        return total

    def _trigger(
        self, i: int, key: instruments.NoteKey, pitch: float, step: int,
        volume: float,
        controls: Controls, held: bool,
    ) -> None:
        """Starts position i's note, if it is a new one."""
        trigger = (key, step, controls.presses)
        last = self.triggers[i]

        if trigger == last:
            return

        # A struck note is hit once a step: a change of pitch or sound is in
        # the next step's hit.
        if not held and last and last[1:] == trigger[1:]:
            return

        if not held:
            self.waiting[i] = (key, volume, pitch)
            self.triggers[i] = trigger
            return

        # Until the new note is rendered the old one goes on.
        note = self.notes.get(key)

        if note is None:
            return

        # A held note that changes pitch goes on from the repeating part, one
        # that starts has its attack.
        old = self.playing[i]
        position = 0

        if old and old.presses == controls.presses and step is None:
            position = note.loop_start

        playing = Playing(
            note, position, 0.0, volume, controls.presses, key.note)

        # It starts at the pitch, without a glide from the rendered one.
        playing.bend(pitch)
        playing.rate = playing.end_rate

        self._replace(i, playing)
        self.triggers[i] = trigger

    def _start_waiting(self, i: int, controls: Controls) -> None:
        """Starts position i's struck note once it is rendered."""
        if self.waiting[i] is None:
            return

        key, volume, pitch = self.waiting[i]
        note = self.notes.get(key)

        if note is None:
            return

        # At full volume from the first sample, to keep the attack.
        playing = Playing(
            note, 0, volume, volume, controls.presses, key.note)

        # A struck note keeps the pitch it was struck at.
        playing.bend(pitch)
        playing.rate = playing.end_rate
        playing.envelope = Envelope.hit(
            controls, note.channels[0].getLength() / playing.rate)

        self._replace(i, playing)
        self.waiting[i] = None

    def _replace(self, i: int, note: Playing) -> None:
        """Plays note at position i, fading out the one there."""
        if self.playing[i]:
            self.playing[i].volume = 0.0
            self.fading.append(self.playing[i])

        self.playing[i] = note

    def _mix(self, length: int) -> list:
        """Returns each side's next length samples, drops ended notes."""
        total = [ns.Buffer.zeros(length), ns.Buffer.zeros(length)]
        lines = ns.Generator(SR)
        seconds = length / SR

        def play(note: Playing) -> bool:
            """Adds the note to total, returns True if it goes on."""
            end = approach(note.gain, note.volume, seconds / ATTACK_SECONDS)
            volumes = lines.drawLine(seconds, note.gain, end)

            if note.envelope:
                volumes *= note.envelope.read(length)

            channels = [c * volumes for c in note.read(length)]

            # A note with one channel sounds the same on both sides.
            for i in range(2):
                total[i] += channels[min(i, len(channels) - 1)]

            note.gain = end

            return not (note.finished() or end == note.volume == 0.0)

        for i, note in enumerate(self.playing):
            if note and not play(note):
                self.playing[i] = None

        self.fading = [note for note in self.fading if play(note)]

        return total


def beat_steps(
    position: float, controls: Controls, n_samples: int, gate: float
) -> tuple:
    """Splits n_samples, starting position note values into the beat, where a
    step of the note value starts, and where its first gate part ends.

    Returns each part's (length, step number, whether it is in the gate), and
    the position after them.
    """
    beats = NOTE_VALUES[controls.note_value][1]
    steps_per_sample = controls.tempo / 60.0 / beats / SR

    parts = []

    while n_samples:
        # The small numbers keep a rounding error from delaying a step.
        step = int(position + 1e-6)
        on = position < step + gate - 1e-6
        end = step + (gate if on else 1.0)
        to_end = (end - position) / steps_per_sample
        length = min(n_samples, math.ceil(to_end - 1e-3))

        parts.append((length, step, on))

        position += length * steps_per_sample
        n_samples -= length

    return parts, position


class Limiter:
    """Turns a sound down where it would pass full scale."""

    def __init__(self) -> None:
        """Starts at full volume."""
        self.level = 1.0

    def process(self, *sides: ns.Buffer) -> list:
        """Returns the next chunk of each side, all turned down alike."""
        loudest = max(side.getAbs().getMax() for side in sides)
        limit = min(1.0, 1.0 / loudest) if loudest else 1.0
        seconds = sides[0].getLength() / SR

        # Down at once, back up over about half a second.
        start = min(limit, self.level)
        end = min(limit, start + 2.0 * seconds)
        volume = ns.Generator(SR).drawLine(seconds, start, end)
        self.level = end

        return [side * volume for side in sides]


class GrainPlayer:
    """Plays the Granulator: a stream of grains for each of the chord's notes.

    Each grain takes the pitch and settings of the moment it starts, and is
    mixed into its position's sound then, however long it is.
    """

    def __init__(self) -> None:
        """Creates a silent player."""
        self.clear()

    def clear(self) -> None:
        """Stops every grain."""
        # For each of the chord's positions: the sound of its grains, how far
        # that is played, the samples until the next grain starts, the newest
        # grain, its volume and its pitch.
        self.mixed = [ns.Buffer() for _ in range(N_VOICES)]
        self.played = [0] * N_VOICES
        self.waits = [0.0] * N_VOICES
        self.newest = [None] * N_VOICES
        self.gains = [0.0] * N_VOICES
        self.pitches = [0.0] * N_VOICES
        # Keeps lined up grains, which add up, within full scale.
        self.limiter = Limiter()

    def is_silent(self) -> bool:
        """Returns True when no grain is left to play."""
        return all(
            mixed.getLength() <= played
            for mixed, played in zip(self.mixed, self.played))

    def render(
        self, controls: Controls, parts: list, sounding: bool
    ) -> ns.Buffer:
        """Returns the sound of the chunk's parts."""
        if sounding:
            # The pitches are kept for the release.
            for i, note in enumerate(voice_notes(controls)):
                self.pitches[i] = note.pitch

        total = ns.Buffer()

        for length, targets, _ in parts:
            part = ns.Buffer.zeros(length)

            for i in range(N_VOICES):
                gain = approach(
                    self.gains[i], targets[i], length / SR / ATTACK_SECONDS)

                if self.gains[i] or gain:
                    sound = self._voice(i, controls, length)
                    sound *= ns.Generator(SR).drawLine(
                        length / SR, self.gains[i], gain)
                    part += sound
                    self.gains[i] = gain
                else:
                    # A silent position starts on a grain when it next sounds.
                    self.mixed[i] = ns.Buffer()
                    self.played[i] = 0
                    self.waits[i] = 0.0

            total << part

        return self.limiter.process(total)[0]

    def _voice(self, i: int, controls: Controls, length: int) -> ns.Buffer:
        """Returns position i's next length samples."""
        rate, follows, waves, shape = controls.values()

        # In steps too fine to hear, so grains are reused.
        pitch = round(self.pitches[i] * PITCH_STEPS) / PITCH_STEPS
        frequency = note_frequency(pitch)

        # Grains faster than their pitch cancel each other out.
        if follows or rate > frequency:
            rate = frequency

        while self.waits[i] < length:
            # The grain starts between samples, to the nearest step, so grains
            # at a high rate are evenly spaced.
            start = round(max(0.0, self.waits[i]) * START_STEPS)
            sample, step = divmod(start, START_STEPS)

            grain = instruments.render_grain(
                frequency, round(waves), round(shape), step / START_STEPS)

            # More grains at once are louder, though not in proportion.
            overlap = rate * grain.getLength() / SR

            self.mixed[i].add(
                grain * (1.0 / max(1.0, overlap) ** 0.5),
                self.played[i] + sample)
            self.newest[i] = grain

            self.waits[i] += SR / rate

        self.waits[i] -= length

        start = self.played[i]
        n_samples = max(0, min(length, self.mixed[i].getLength() - start))
        sound = ns.Buffer()

        if n_samples:
            sound << self.mixed[i].subbuffer(start, n_samples)

        if n_samples < length:
            sound << ns.Buffer.zeros(length - n_samples)

        self.played[i] += length
        self._forget(i)

        return sound

    def _forget(self, i: int) -> None:
        """Drops position i's played samples, now and then: it copies."""
        length = self.mixed[i].getLength()

        if self.played[i] >= length:
            self.mixed[i] = ns.Buffer()
            self.played[i] = 0

        elif self.played[i] >= SR:
            self.mixed[i] = self.mixed[i].subbuffer(self.played[i])
            self.played[i] = 0

class OscillatorPlayer:
    """Plays the Piano: an oscillator for each of the chord's notes."""

    def __init__(self) -> None:
        """Creates silent oscillators."""
        self.lines = ns.Generator(SR)
        self.clear()

    def clear(self) -> None:
        """Stops every note."""
        # Each of the chord's positions: its generator and the wave and
        # harmonics it was made with, and where its last chunk ended.
        self.generators = [None] * N_VOICES
        self.made = [None] * N_VOICES
        self.frequencies = [0.0] * N_VOICES
        self.gains = [0.0] * N_VOICES

    def is_silent(self) -> bool:
        """Returns True when every note has faded out."""
        return not any(self.gains)

    def render(
        self, controls: Controls, parts: list, sounding: bool
    ) -> ns.Buffer:
        """Returns the sound of the chunk's parts."""
        notes = voice_notes(controls)
        wave, harmonics = (round(value) for value in controls.values()[:2])
        n_samples = sum(length for length, _, _ in parts)
        total = ns.Buffer.zeros(n_samples)

        for i in range(N_VOICES):
            heard = any(targets[i] for _, targets, _ in parts)

            if not (self.gains[i] or heard):
                continue

            if self.made[i] != (wave, harmonics):
                self.generators[i] = instruments.oscillator(wave, harmonics)
                self.made[i] = (wave, harmonics)

            # After the release the notes keep their pitch while they fade.
            frequency = self.frequencies[i]

            if sounding and i < len(notes):
                frequency = note_frequency(notes[i].pitch)

            # A silent note starts on its pitch, it doesn't glide to it.
            start = self.frequencies[i] if self.gains[i] else frequency

            sound = self.generators[i].generate(
                n_samples / SR,
                self.lines.drawLine(n_samples / SR, start, frequency))

            volumes = ns.Buffer()
            gain = self.gains[i]

            for length, targets, _ in parts:
                seconds = length / SR
                end = approach(gain, targets[i], seconds / ATTACK_SECONDS)
                volumes << self.lines.drawLine(seconds, gain, end)
                gain = end

            total += sound * volumes
            self.gains[i] = gain
            self.frequencies[i] = frequency

        return total


class RealtimePlayer:
    """Plays a real-time instrument: one for each of the chord's notes.

    A note starts at the press and at each arpeggio step, and is let go when
    the mouse is or the arpeggio moves on.  It rings out through its release.
    """

    def __init__(self) -> None:
        """Creates every real-time instrument's notes, silent."""
        self.voices = {
            i: [spec.realtime(SR) for _ in range(N_VOICES)]
            for i, spec in enumerate(instruments.INSTRUMENTS)
            if spec.realtime}
        self.lines = ns.Generator(SR)
        # The instrument playing, None before the first.
        self.instrument = None
        self.clear()

    def clear(self) -> None:
        """Stops every note."""
        for voices in self.voices.values():
            for voice in voices:
                voice.reset()

        # What started each position's note, None once it is let go, and its
        # volume.
        self.triggers = [None] * N_VOICES
        self.gains = [0.0] * N_VOICES

    def is_silent(self) -> bool:
        """Returns True when every note has ended."""
        return all(
            voice.isSilent()
            for voices in self.voices.values()
            for voice in voices)

    def render(
        self, controls: Controls, parts: list, sounding: bool
    ) -> ns.Buffer:
        """Returns the sound of the chunk's parts."""
        if controls.instrument != self.instrument:
            self.clear()
            self.instrument = controls.instrument

        notes = voice_notes(controls)
        total = ns.Buffer.zeros(sum(length for length, _, _ in parts))

        for i, voice in enumerate(self.voices[controls.instrument]):
            sound = ns.Buffer()

            for length, targets, step in parts:
                # An arpeggio's silent positions are those between its notes.
                wanted = (sounding and i < len(notes)
                    and (not controls.arpeggio or targets[i] > 0.0))
                gain = self.gains[i]

                if wanted:
                    frequency = note_frequency(notes[i].pitch)
                    trigger = (step, controls.presses)

                    if trigger != self.triggers[i]:
                        # A new note starts at its volume, to keep its attack.
                        if voice.isSilent():
                            gain = targets[i]

                        voice.noteOn(frequency)
                        self.triggers[i] = trigger
                    else:
                        voice.setFrequency(frequency)

                    self.gains[i] = approach(
                        gain, targets[i], length / SR / ATTACK_SECONDS)

                elif self.triggers[i]:
                    # The note keeps its pitch and volume while it releases.
                    voice.noteOff()
                    self.triggers[i] = None

                volumes = self.lines.drawLine(length / SR, gain, self.gains[i])
                sound << voice.generate(length) * volumes

            total += sound

        return total


def envelope_settings(controls: Controls) -> tuple:
    """Returns the held envelope's attack, decay, sustain and release: the
    instrument's own while its check box is on, else the Controls'.
    """
    spec = instruments.INSTRUMENTS[controls.instrument]

    if spec.envelope and controls.values()[len(spec.parameters) - 1]:
        return spec.envelope

    return (
        controls.attack, controls.decay, controls.sustain, controls.release)


def stereo(left: ns.Buffer, right: ns.Buffer) -> ns.AudioStream:
    """Returns the two sides as an AudioStream."""
    sound = ns.AudioStream(SR, 2)
    sound[0] = left
    sound[1] = right

    return sound


class Part:
    """Plays the chord or arpeggio of one root, held and let go as one: the
    mouse's or a key's.

    Every change is ramped across a chunk or longer, so it doesn't click.
    """

    def __init__(self, notes: instruments.NoteCache) -> None:
        """Creates the voices, silent.

        notes renders the other instruments' notes.
        """
        self.lines = ns.Generator(SR)
        self.voices = [Voice() for _ in range(N_VOICES)]
        self.player = NotePlayer(notes)
        self.granulator = GrainPlayer()
        self.oscillators = OscillatorPlayer()
        self.realtime = RealtimePlayer()

        self.low_pass = ns.FilterLowPassIIR(SR, 6, 80, 0.00)
        self.low_pass.setRealtime(True)

        # Where Bebot's last chunk ended, the next one ramps from there.
        self.gains = [0.0] * N_VOICES
        self.frequencies = [0.0] * N_VOICES
        self.brightness = 0.0

        self.presses = 0
        # The note values passed since the press, for the arpeggio and the
        # struck instruments' beat.
        self.arpeggio_position = 0.0

        # The held instruments' envelope, whether the mouse was down for the
        # last chunk, its arpeggio step and the volumes it headed for.
        self.envelope = Envelope()
        self.gate = False
        self.step = None
        self.targets = [0.0] * N_VOICES

    def is_asked(self, held: bool, presses: int) -> bool:
        """Returns True while held, or when pressed since the last render."""
        return held or presses != self.presses

    def is_silent(self) -> bool:
        """Returns True when every note has ended."""
        return (not any(self.gains) and self.player.is_silent()
            and self.granulator.is_silent() and self.oscillators.is_silent()
            and self.realtime.is_silent())

    def render(
        self, controls: Controls, duration: float, parts: list = None
    ) -> tuple:
        """Returns the left and right sides of the next duration seconds.

        parts, while held, are the chunk's in place of _parts().
        """
        pressed = controls.presses != self.presses
        self.presses = controls.presses

        if pressed:
            self.arpeggio_position = 0.0

        # A press released before this chunk still sounds for this chunk.
        sounding = controls.held or pressed

        spec = instruments.INSTRUMENTS[controls.instrument]
        held = spec.held

        if self.gate and not sounding:
            self.envelope.release(envelope_settings(controls)[3])

        self.gate = sounding

        total = self.lines.drawLine(duration, 0.0, 0.0)
        n_samples = total.getLength()

        # A held instrument's notes go on while the envelope releases.
        if held and not sounding and not self.envelope.finished():
            parts = [(n_samples, self.targets, None)]
        elif parts is None:
            parts = self._parts(controls, sounding, n_samples)

        if sounding:
            self.targets = parts[-1][1]

        # Changing between the kinds of instrument stops the one left.
        if controls.instrument != instruments.BEBOT:
            self.gains = [0.0] * N_VOICES

        if spec.granular or spec.oscillator or spec.realtime:
            self.player.clear()

        if not spec.granular:
            self.granulator.clear()

        if not spec.oscillator:
            self.oscillators.clear()

        if not spec.realtime:
            self.realtime.clear()

        if controls.instrument == instruments.BEBOT:
            self.player.clear()

            left = self._render_bebot(
                controls, duration, parts, pressed, sounding)
            right = left
        elif spec.granular:
            left = 0.333 * self.granulator.render(controls, parts, sounding)
            right = left * 1.0
        elif spec.oscillator:
            left = 0.333 * self.oscillators.render(controls, parts, sounding)
            right = left * 1.0
        elif spec.realtime:
            left = 0.333 * self.realtime.render(controls, parts, sounding)
            right = left * 1.0
        else:
            left, right = self.player.render(controls, parts, sounding)
            left, right = 0.333 * left, 0.333 * right

        # Struck notes and real-time instruments have their own envelopes.
        if held and not spec.realtime:
            volume = self._envelope_line(controls, parts, pressed, sounding)
            left, right = left * volume, right * volume

            if not sounding and self.envelope.finished():
                self.gains = [0.0] * N_VOICES
                self.player.clear()
                self.granulator.clear()
                self.oscillators.clear()

        return left, right

    def _envelope_line(
        self, controls: Controls, parts: list, pressed: bool, sounding: bool
    ) -> ns.Buffer:
        """Returns the held instruments' volume over the chunk's parts."""
        line = ns.Buffer()

        for i, (length, _, step) in enumerate(parts):
            # The envelope starts at the press and at each arpeggio step.
            if sounding and ((pressed and i == 0) or step != self.step):
                self.envelope.trigger(*envelope_settings(controls)[:3])
                self.step = step

            line << self.envelope.read(length)

        return line

    def _parts(
        self, controls: Controls, sounding: bool, n_samples: int
    ) -> list:
        """Returns the chunk in parts: the whole of it, or one for each step
        of the arpeggio, or of a struck instrument's beat.

        Each is (length in samples, the volume each voice heads for, the
        step's number or None).
        """
        if not sounding:
            return [(n_samples, [0.0] * N_VOICES, None)]

        held = instruments.INSTRUMENTS[controls.instrument].held

        if controls.arpeggio:
            # A chord's notes follow each other without a rest.  A struck
            # note rings as it will, it is hit again at each step.
            gate = 1.0

            if held and len(voice_notes(controls)) == 1:
                gate = ONE_NOTE_GATE

            silent = [0.0] * N_VOICES

            return [
                (length,
                    self._arpeggio_targets(controls, step) if on else silent,
                    step)
                for length, step, on in self._steps(controls, n_samples, gate)]

        # A note's share of the volume doesn't depend on the others' levels.
        n_notes = len(voice_notes(controls))
        shares = [0.0] * N_VOICES

        for i in range(n_notes):
            shares[i] = controls.levels()[i] / n_notes

        if held:
            return [(n_samples, shares, None)]

        # A struck instrument hits again at each step while held.
        return [
            (length, shares, step)
            for length, step, _ in self._steps(controls, n_samples)]

    def _arpeggio_targets(self, controls: Controls, step: int) -> list:
        """Returns the volumes at the arpeggio's step: one note's."""
        note = step % len(voice_notes(controls))
        targets = [0.0] * N_VOICES
        targets[note] = controls.levels()[note]

        return targets

    def _render_bebot(
        self, controls: Controls, duration: float, parts: list,
        pressed: bool, sounding: bool,
    ) -> ns.Buffer:
        """Returns Bebot's next duration seconds of sound."""
        # Only a press starts over: notes at level 0 are silent while held.
        if pressed and not any(self.gains):
            for voice in self.voices:
                voice.reset()

            self.low_pass.reset()
            self.brightness = controls.param1

        notes = voice_notes(controls)

        total = self.lines.drawLine(duration, 0.0, 0.0)

        for i, voice in enumerate(self.voices):
            # After the release the notes keep their pitch while they fade.
            frequency = self.frequencies[i]

            if sounding:
                # A voice without a note follows the root.
                note = notes[i] if i < len(notes) else notes[0]
                frequency = note_frequency(note.pitch)

            # A voice that stays silent isn't rendered, which saves its time.
            heard = any(targets[i] for _, targets, _ in parts)

            if not (self.gains[i] or heard):
                self.frequencies[i] = frequency
                continue

            # A silent voice starts on its note, it doesn't glide to it.
            start = self.frequencies[i] if self.gains[i] else frequency

            sound = voice.render(
                duration,
                self.lines.drawLine(duration, start, frequency),
                self._brightness_line(
                    duration, 200.0, 8000.0, controls.param1),
                self._brightness_line(duration, 6.0, 36.0, controls.param1))

            # The volume ramps toward each part's target, from the part's
            # first sample.
            volumes = ns.Buffer()
            gain = self.gains[i]

            for length, targets, _ in parts:
                seconds = length / SR
                end = approach(gain, targets[i], seconds / ATTACK_SECONDS)
                volumes << self.lines.drawLine(seconds, gain, end)
                gain = end

            sound *= volumes
            total += sound

            self.gains[i] = gain
            self.frequencies[i] = frequency

        cutoffs = self._brightness_line(
            duration, 1000.0, 7000.0, controls.param1)
        self.brightness = controls.param1

        return 0.333 * self.low_pass.filter(total, cutoffs)

    def _steps(
        self, controls: Controls, n_samples: int, gate: float = 1.0
    ) -> list:
        """Returns beat_steps() of n_samples, and moves the position on."""
        parts, self.arpeggio_position = beat_steps(
            self.arpeggio_position, controls, n_samples, gate)

        return parts

    def _brightness_line(
        self, duration: float, low: float, high: float, brightness: float
    ) -> ns.Buffer:
        """Returns a value's ramp from the last chunk's brightness to this."""
        return self.lines.drawLine(
            duration,
            mix(low, high, self.brightness),
            mix(low, high, brightness))


class Synth:
    """Plays what the Controls ask for: the mouse's Part and one for each of
    the keyboard's voices, through the filter and the chorus they share.

    Every change is ramped across a chunk or longer, so it doesn't click.
    """

    def __init__(self, notes: instruments.NoteCache = None) -> None:
        """Creates the parts, silent.

        notes renders the instruments' notes, by default at once.
        """
        notes = notes or instruments.NoteCache()
        self.mouse = Part(notes)
        self.keys = [Part(notes) for _ in range(N_KEYS)]
        # Each key's presses at the last render.
        self.presses = [0] * N_KEYS
        # The keys' arpeggio's Part, and: the note values passed since its
        # first key, the step playing, None for none, how many times it started,
        # a count of its steps, its positions' notes and the step's volume.
        self.arpeggio = Part(notes)
        self.beat = 0.0
        self.step = None
        self.starts = 0
        self.turn = 0
        self.ring = [0] * N_VOICES
        self.level = 0.0
        # The arpeggio's settings at the last render, the locked beat's
        # position in note values, None while no key is down, and the voices
        # waiting for its next step.
        self.style = None
        self.grid = None
        self.waiting = [False] * N_KEYS
        # Keeps the keys, which add up, within full scale.
        self.limiter = Limiter()
        self.chorus = synth_chorus.Chorus()
        self.lines = ns.Generator(SR)

        # The low pass filter of each side, and where the last chunk's cutoff
        # ended, None while the filter is off.
        self.filters = None
        self.cutoff = None

    def is_asked(self, controls: Controls) -> bool:
        """Returns True while the mouse or a key is held, or when one was
        pressed since the last render.
        """
        return (self.mouse.is_asked(controls.held, controls.presses)
            or any(self.waiting)
            or any(self._is_down(i, key)
                for i, key in enumerate(controls.keys)))

    def is_silent(self) -> bool:
        """Returns True when every note has ended."""
        return (self.mouse.is_silent()
            and all(part.is_silent() for part in self.keys)
            and self.arpeggio.is_silent() and self.chorus.is_silent())

    def render(self, controls: Controls, duration: float) -> ns.AudioStream:
        """Returns the next duration seconds of sound, in stereo."""
        left, right = self.mouse.render(controls, duration)
        n_samples = left.getLength()
        sounding = False

        def add(
            part: Part, wanted: Controls, start: int, length: int,
            parts: list = None,
        ) -> None:
            """Adds the Part's next length samples to the sides, from start."""
            nonlocal left, right, sounding

            # A silent Part isn't rendered, which saves its time.
            if (not part.is_asked(wanted.held, wanted.presses)
                    and part.is_silent()):
                return

            # Copies, as the two sides may be one Buffer.
            if not sounding:
                left, right = left * 1.0, right * 1.0
                sounding = True

            sides = part.render(wanted, length / SR, parts)
            left.add(sides[0], start)
            right.add(sides[1], start)

        style = controls.arpeggio, controls.per_key, controls.lock_beat

        # A change of the arpeggio starts the held keys over.
        if style != self.style:
            self.style = style
            self.grid = None
            self.waiting = [False] * N_KEYS

            for part, key in zip(self.keys, controls.keys):
                if key.held:
                    part.presses = -1

        one_arpeggio = controls.arpeggio and not controls.per_key
        starts = self._starts(controls, n_samples)

        for i, (part, key) in enumerate(zip(self.keys, controls.keys)):
            up = dataclasses.replace(key, held=False, presses=part.presses)
            start = starts[i]

            # With one arpeggio for all, a key's own Part only rings out, as it
            # does while the key is up or waits for the beat.
            if (one_arpeggio or start is None
                    or not (start or self._is_down(i, key))):
                add(part, controls.for_key(up), 0, n_samples)
                continue

            if start:
                add(part, controls.for_key(up), 0, start)

            add(part, controls.for_key(key), start, n_samples - start)

        start = 0

        for length, wanted, parts in self._arpeggiate(controls, n_samples):
            add(self.arpeggio, wanted, start, length, parts)
            start += length

        self.presses = [key.presses for key in controls.keys]

        # After the keys, until it is back at full volume.
        if sounding or self.limiter.level < 1.0:
            left, right = self.limiter.process(left, right)

        left, right = self._filter(controls, left, right)

        return stereo(*self.chorus.process(
            left, right, controls.chorus, controls.chorus_voices,
            controls.chorus_detune, controls.chorus_rate,
            controls.chorus_mix, controls.chorus_width))

    def _is_down(self, i: int, key: Key) -> bool:
        """Returns True while voice i's key is held, or when it was pressed
        since the last render.
        """
        return key.held or key.presses != self.presses[i]

    def _starts(self, controls: Controls, n_samples: int) -> list:
        """Returns the chunk's sample each voice's key reaches its Part at,
        None for a voice that waits past the chunk, and moves the locked beat
        on.

        With the beat locked, a key pressed while others are down waits for the
        next step.  Otherwise every voice's is 0.
        """
        at_once = [0] * N_KEYS

        if not (controls.arpeggio and controls.per_key and controls.lock_beat):
            return at_once

        new = [
            self.waiting[i] or key.presses != self.presses[i]
            for i, key in enumerate(controls.keys)]

        # The next key starts the beat over.
        if not (any(new) or any(key.held for key in controls.keys)):
            self.grid = None
            return at_once

        # The keys that start the beat don't wait for it.
        if self.grid is None:
            self.grid = 0.0
            new = [False] * N_KEYS

        steps, after = beat_steps(self.grid, controls, n_samples, 1.0)
        per_sample = (after - self.grid) / n_samples
        next_step = None

        # A step starts on the chunk's first sample, or inside it.
        if int(self.grid + 1e-6) != int(self.grid - per_sample + 1e-6):
            next_step = 0
        elif len(steps) > 1:
            next_step = steps[0][0]

        self.grid = after
        self.waiting = [wants and next_step is None for wants in new]

        return [next_step if wants else 0 for wants in new]

    def _arpeggiate(
        self, controls: Controls, n_samples: int
    ) -> typing.Iterator[tuple]:
        """Yields the chunk's parts for the arpeggio's Part: (length in
        samples, its Controls, its Part.render() parts, None to let go).

        With the arpeggio on and one for all the keys, the notes of the keys
        that are down, each with its chord, play one at a time from the lowest,
        a step each.  The
        Part plays them as it does the mouse's arpeggio, each step's note in the
        next of its N_VOICES positions.  Render each part before asking for the
        next.
        """
        # Each note's volume, the louder of two keys' for a note they share.
        levels = {}

        for i, key in enumerate(controls.keys):
            if (controls.arpeggio and not controls.per_key
                    and self._is_down(i, key)):
                wanted = controls.for_key(key)

                for note, level in zip(wanted.notes, wanted.levels()):
                    levels[note] = max(level, levels.get(note, 0.0))

        # The next key starts the arpeggio over.
        if not levels:
            self.beat = 0.0
            self.step = None
            yield n_samples, dataclasses.replace(
                controls, held=False, presses=self.arpeggio.presses,
                notes=tuple(self.ring)), None
            return

        sequence = sorted(levels)

        # As with the mouse, a held instrument's single note has rests, so its
        # repeats are heard.
        gate = 1.0

        if (instruments.INSTRUMENTS[controls.instrument].held
                and len(sequence) == 1):
            gate = ONE_NOTE_GATE

        if self.step is None:
            self.starts += 1

        steps, self.beat = beat_steps(self.beat, controls, n_samples, gate)

        for length, step, on in steps:
            if step != self.step:
                note = sequence[step % len(sequence)]
                self.turn += 1

                # At the start every position takes the first note.
                if self.step is None:
                    self.ring = [note] * N_VOICES

                self.ring[self.turn % N_VOICES] = note
                self.level = levels[note]
                self.step = step

            targets = [0.0] * N_VOICES

            if on:
                targets[self.turn % N_VOICES] = self.level

            yield length, dataclasses.replace(
                controls, held=True, presses=self.starts,
                notes=tuple(self.ring)), [(length, targets, self.turn)]

    def _filter(
        self, controls: Controls, left: ns.Buffer, right: ns.Buffer
    ) -> tuple:
        """Returns the two sides through the low pass filter, if it is on."""
        if controls.cutoff >= HIGH_CUTOFF and controls.resonance == 0.0:
            self.filters = None
            return left, right

        if self.filters is None:
            self.filters = [
                ns.FilterLowPassMoogVcf(
                    SR, controls.cutoff, controls.resonance)
                for _ in range(2)]
            self.cutoff = controls.cutoff

        cutoffs = self.lines.drawLine(
            left.getLength() / SR, self.cutoff, controls.cutoff).toList()
        self.cutoff = controls.cutoff

        out = []

        for low_pass, side in zip(self.filters, (left, right)):
            # A louder sound than full scale would blow the filter up.
            side.limit(-1.0, 1.0)

            # Sample by sample, the only way the filter takes a resonance.
            out.append(ns.Buffer([
                low_pass.filter(sample, cutoff, controls.resonance)
                for sample, cutoff in zip(side.toList(), cutoffs)]))

        return tuple(out)
