# Nsound examples

Example programs showing Nsound's synthesis, filters and playback.  The C++
examples are Bazel targets:

    bazel run //src/examples:example1

Under `bazel run` they change into this folder (see `run_from_examples_dir.h`),
where they read their input `.wav` files and write their output.  The inputs
kept in git are `mynameis.wav`, `california.wav`, `walle.wav` and
`Temperature_in.wav`.

The examples that play their result use `AudioPlayback` or `AudioPlaybackRt`,
which need Nsound built with portaudio (the default).  Without portaudio they
still write their `.wav` files.

## C++ examples

| Target | What it does | Reads | Writes |
|---|---|---|---|
| `bebot` | Two seconds of `synth.py`'s Bebot voice, not interactive: a 49 Hz note brightening as its modulation and low pass cutoff sweep up, played | | `bebot.wav` |
| `cepstral_pitch_estimate` | Estimates the pitch of speech by cepstral analysis of its spectrogram, and plots it (needs matplotlib, see `Plotter`) | `walle.wav` | |
| `dynamic_filter` | A low pass FIR filter whose cutoff sweeps from 8000 Hz down to 50 Hz and back, and plays the result | `Temperature_in.wav` | `Temperature_out.wav` |
| `example1` | A sine whose frequency sweeps up and down, seven times | | `example1.wav` |
| `example2` | A 220 Hz tone panned left and right by a 3 Hz sine | | `example2.wav` |
| `example3` | Drums: `DrumBD01`, `DrumKickBass` and `Hat`, dry and in a reverberant room; based on the Csound drum by Hans Mikelson | | `example3.wav`, `example3_reverb.wav` |
| `example4` | Instruments: `GuitarBass`, `FluteSlide` and `Clarinet`, then the bass in a reverberant room | | `example4.wav`, `example4_reverb.wav` |
| `example5` | A `Vocoder`, the voice shaping a `Granulator` carrier | `california.wav` | `example5.wav` |
| `example6` | Pairs of soft tones, one in each channel, dry and in a reverberant room | | `example6.wav`, `example6_reverb.wav` |
| `interstellar` | The Interstellar theme on an `OrganPipe`, or on a `Cello` with `--cello`, in a reverberant room, 44100 Hz stereo, played.  It keeps the organ's rendered notes in `cache/` and reuses them: delete it after changing `OrganPipe` | | `interstellar-theme.wav`, `interstellar-theme-cello.wav` |
| `mynameis` | Variations on a voice: panned, pitched up and down, faster and slower with `Stretcher`, and more | `mynameis.wav` | `mynameis-*.wav` |
| `stretcher` | `Stretcher` pitch and time shifts along a Gaussian curve, each played | `Temperature_in.wav` | `Temperature_*_Shifted_*.wav` |

## Python examples

`synth` is the Python example with a Bazel target; it runs `synth.py` with
the Python module Bazel builds, matplotlib and pygame:

    bazel run //src/examples:synth

### synth.py

A chord synthesizer played with the mouse: hold the left button on the square
pad and move, release to stop.  Bottom to top raises the chord's root note
from 40 to 650 Hz, for the Granulator to 2600 Hz.  ESC quits.

Left to right sets the slider whose `x` box is checked, one at most for each
instrument: any of its own controls, the tempo, a note level or an envelope or
filter setting.  At the start only Bebot's brightness and the Granulator's
grains per second are.  "Reset to defaults" puts every setting of every
instrument back, and keeps the instrument chosen.

The panel's left column chooses the instrument and sets its own controls:

| Instrument | Plays | Its controls |
|---|---|---|
| Bass Drum | Struck | Velocity |
| Bebot | While held, gliding with the mouse | Brightness |
| Cello | While held, as recorded: its attack, steady sound that keeps changing, then its release | |
| Clarinet | While held | Pressure, filter, reed stiffness |
| Flute | While held | Pressure, breath |
| Granulator | While held, a stream of grains: short bursts of a sine at the pad's pitch.  Left to right sets the grains per second | Grains per second, up to 300; a box to have the rate follow the pitch, a grain each wave; waves per grain; the grain's envelope shape |
| Guitar Bass | Struck, see below | |
| Hat | Struck, the pad tunes it, as usual at the middle | Closed or open cymbals |
| Kick Drum | Struck, the pad sets the low frequency it falls to | High frequency it starts from |
| Organ Pipe | While held, in stereo | Pan, left to right |
| Piano | While held, `piano.py`'s oscillator | Wave: sine, sawtooth or square; the harmonics of the last two; a box for its own envelope (attack 0.2 s, decay 0.4 s, sustain 33%, release 0.1 s) in place of the panel's |
| Pluck | Struck | Smoothing of the plucked noise, higher is mellower |

A struck instrument hits once each note value at the tempo while held, at the
pitch under the mouse when it hits, and the last hit rings out after the
release.  Set from left to right, the controls of the instruments that render
whole notes take 20 values.

Bebot, the Cello, the Granulator and the Piano make their sound as they go, so
they follow the mouse at once.  Each grain takes the pitch and settings of the
moment it starts.
Grains faster than their pitch would cancel each other, so each note's rate is
held to its frequency in Hz.

The others render a whole note at a time, which is kept to be played again.
While the synth is silent it renders the chosen instrument's notes ahead, from
MIDI note 28 to 96, starting near middle C.  A note played before it is ready,
e.g. right after a change of the instrument's settings, is late.
Without snapping, they glide by playing the nearest semitone's note a little
faster or slower; a struck note keeps the pitch it was struck at.

The right column shapes the sound of every instrument:

| Control | What it does |
|---|---|
| Attack | The seconds the volume takes to rise to full, 0 to 2 |
| Decay | The seconds it then takes to fall to the sustain level, 0 to 2 |
| Sustain | That level, 0 to 100% |
| Release | The seconds it takes to fade out, 0.002 to 3 |
| Cutoff | A Moog style low pass filter's cutoff, 100 to 12000 Hz.  At the top with no resonance the filter is off |
| Resonance | The filter's emphasis at the cutoff, 0 to 85%, which also quietens the sound below it |
| Normalize volume | Evens out the rendered notes' loudness across pitches and settings, on at the start.  Bebot's and the Cello's are even already |

The last column adds a chorus to every instrument, after the filter:

| Control | What it does |
|---|---|
| On | Turns the chorus on, off at the start |
| Voices | 1 to 4 copies of the sound |
| Detune | The most each copy's pitch drifts up or down, 0 to 50 cents.  At slow rates the delays reach their limit and it drifts less |
| Rate | How often the pitch drifts up and down, 0.1 to 5 times a second |
| Mix | The copies' volume, 0 to 100%.  The output is the average of the sound and its copies |
| Stereo width | Spreads the copies from side to side, 0 to 100% |

`synth_chorus.py` delays each copy by 5 ms or more, swinging the delay to bend
its pitch.

`ns.Cello` is fitted to recordings, see `make_cello_table.py`.  Its envelope is
the recordings', so the panel's Attack, Decay, Sustain and Release are greyed
and unused; the rest of the panel works on it.  Its notes start at the press
and at each arpeggio step, and ring out through the release.

Apart from the Cello, a held instrument's envelope starts at the press and at
each arpeggio step, and releases when the mouse does.  Each struck note has its
own: it releases at the end of the note value, and an attack or decay can only
soften the instrument's own sound.

The middle column sets the notes all instruments share:

| Control | What it does |
|---|---|
| Chord | None (the default, the root alone), Major, Minor, Sus2, Sus4, Dim, Aug, Maj7 or Min7 |
| Snap to Semitones | The root moves in whole semitones, marked by lines on the pad, instead of gliding.  Each instrument remembers its own, at the start on for all but Bebot |
| Arpeggio | The chord's notes play one at a time, from the root at each press.  Without a chord a held instrument's note repeats, sounding for half of each step |
| Per key | For a MIDI keyboard, on at the start: each key held arpeggiates its own chord.  Off, all the keys make one arpeggio |
| Lock beat | With Per key on: a key pressed while others are held waits for the next step, so their arpeggios share one beat |
| Tempo | The arpeggio's tempo, 40 to 240 beats per minute, a beat is a quarter note |
| Note value | Each arpeggio note's length, and the time between a struck instrument's hits: 1, 1/2, 1/4, 1/8 or 1/16, or the triplets 1/8T and 1/16T.  Arpeggio notes start on their exact sample |
| Note levels | A volume from 0 to 100% for each of the chord's notes, also used by the arpeggio.  Lowering one leaves the others as loud; a note's level stays with its position when the chord changes |

`synth_engine.py` and `synth_instruments.py` make the sound, tested by
`//src/test:py_test_synth`.
The window, the sound and the note rendering run in three processes; the window
shares its controls with the sound's process.  The options set the latency from
mouse to sound:

| Option | Default | What it does |
|---|---|---|
| `--host-api NAME` | `wasapi` on Windows, else portaudio's default | The portaudio host API to play through, with 0.01 s buffers.  `bazel run //src/bin:ns_playback` lists them; "windows " can be left off and case doesn't matter, e.g. `wasapi`, `wdm-ks` or `mme` |
| `--buffer SECONDS` | 0.01 on Windows or with `--host-api` or `--jack`, else 0.1 | The seconds of audio in each buffer |
| `--buffers N` | 4 on Windows, else 3 | How many buffers the sound can be ahead of what is heard |
| `--chunk SECONDS` | 0.01 | The seconds of sound made per read of the controls.  Smaller follows the mouse sooner, too small crackles |
| `-j`, `--jack` | | Plays through JACK, Linux only |
| `--debug` | | Prints the chunks' render times and the playback's underrun and overrun counters every 5 s of sound and at each release |

When its sound starts it prints the host API and device, the format, these
settings and the latency they add up to, at most:

    chunk + buffers × buffer + the device's output latency

#### MIDI keyboards and pedals

The synth plays the MIDI input devices plugged in when it starts, along with the
mouse.  `synth_midi.py` reads them through `ns.MidiInput`, tested by
`//src/test:py_test_synth_midi`.

| Control | What it does |
|---|---|
| Keys | Play their notes on the chosen instrument, with the chord chosen above each, up to 16 at once.  Velocity sets their volume, along a square root.  A 17th key takes the voice released longest ago, or the oldest held |
| Sustain pedal | Control change 64 holds the notes let go while it is down |
| Drum pads | Notes on channel 10 are ignored |

The panel's settings apply to the keys too, except Snap to Semitones.  As with
the mouse, a struck instrument hits again each note value while a key or the
pedal holds the note.

With the Arpeggio and Per key on, each key arpeggiates its chord as a mouse
press would, starting when it is pressed, or with Lock beat at the next step of
the beat the first key started.  With Per key off, the notes of all the keys
down, each with its chord, play one at a time from the lowest, a note they share
once.  Changing any of these three starts the held keys over.

A key plays the first note level's volume, its chord's other notes theirs.  The
Kick Drum plays notes above MIDI note 120 as that one.

| Option | What it does |
|---|---|
| `--midi NAME` | Uses only the devices with `NAME` in their names, case doesn't matter.  Repeat it for more |
| `--list-midi` | Lists the MIDI input devices, without opening the window |
| `--midi-monitor` | Prints each message the devices send, until Ctrl+C, without opening the window.  `ns.MidiInput` leaves out system exclusive, timing and active sensing messages |

    bazel run //src/examples:synth -- --midi keys

### fit_note.py

Fits additive synthesis to a recording of one note, a `.wav` or `.aiff` file,
and writes the stages to `.wav` files to compare by ear:

    bazel run //src/examples:fit_note -- samples/cello/note.aif samples/fit/note

| File | What it plays |
|---|---|
| `0_original` | The channel fitted, cut to the note.  A stereo recording also gives `0_original_other_channel` and `0_original_mono` |
| `1_steady` | Harmonics at constant volumes and pitch, where the note is near full volume, as an organ pipe |
| `2_harmonics` | Each harmonic's volume, and the pitch, every 10 ms |
| `3_harmonics_noise` | Stage 2 with new noise, shaped like what the harmonics leave: the bow and the attack |
| `4_ga_steady` | Stage 1 with the volumes a genetic algorithm finds, as `fit-spec.cc` does |
| `5_ga_harmonics` | Stage 2 with the volumes it finds every 50 ms |
| `6_ga_harmonics_noise` | Stage 5 with stage 3's noise |
| `7_harmonics_50ms` | Stage 2, its volumes and pitch averaged every 50 ms |
| `8_harmonics_50ms_noise` | Stage 7 with stage 3's noise |
| `9_harmonics_50ms_coarse_noise` | Stage 7 with the noise's spectrum every 50 ms, in up to 16 bands (15 at 44.1 kHz) |
| `noise_removed` | The recording less its measured harmonics |

It prints the pitch, the harmonics, the size of the tables behind stages 3, 8
and 9, and how far each stage's spectrum is from the recording's.  The genetic
algorithm is given the measured pitch and fits only volumes.  Noise close to a
harmonic counts as that harmonic's volume.  `--channel right` fits a stereo
recording's other side.  Tested by `//src/test:py_test_fit_note`.

### make_cello_table.py

Fits the cello recordings and writes `ns.Cello`'s table, `src/Nsound/CelloTable.cc`:

    bazel run //src/examples:make_cello_table -- samples/cello \
        src/Nsound/CelloTable.cc --listen samples/listen

The recordings are the University of Iowa's anechoic cello, `arco ff`, a file
for each note: C2 to Gb2 on the C string, G2 to Db3 on the G, D3 to Ab3 on the
D and A3 to A5 on the A.  Each note's left channel is fitted as `fit_note.py`
does, then shrunk: a value every 50 ms; only the attack, up to 3 s of the
steady sound with its slow swells evened out, and the release; harmonics and
noise 60 dB below the note's loudest left silent; and a byte for each value.
Every note is made as loud.  A held note blends from one random part of its
steady sound into another every 0.25 to 0.6 s.  `--listen` writes C2, G2, A3,
A4 and E5 as recorded (`0_original`), as fitted (`1_fit`) and as the bytes hold
the fit (`2_bytes`).  Tested by `//src/test:py_test_make_cello_table`.

### The other Python examples

These have no Bazel target; they run with a Python that can import Nsound,
pygame for the interactive ones and matplotlib for the plotting ones.

| Script | What it does |
|---|---|
| `example1.py` to `example6.py`, `dynamic_filter.py`, `stretcher.py` | The same as their C++ examples above |
| `bebot-disp.py` | An earlier version of the synth with only Bebot, with an oscilloscope and a spectrogram of the sound drawn in its window (matplotlib) |
| `delayline-rt.py WAVE` | Plays a `.wav` file through a `DelayLine` set with the mouse: left to right, the delay from 0.001 to 1 s; bottom to top, the feedback from 0 to 0.99 |
| `moogvcf-rt.py WAVE` | Plays a `.wav` file through a `FilterLowPassMoogVcf` set with the mouse: the cutoff and the resonance.  `--plot` plots the filter's frequency response |
| `piano.py` | A keyboard piano, the `z`, `s`, `x`, `d`, `c`, `v`... keys play the notes from middle C.  `--saw` or `--square` change the wave, `--n` its harmonics, `--chorus N` adds N voices |
| `ringing.py WAVE` | Ring modulates a `.wav` file with a sine, left to right sets its frequency, 0.1 to 1000 Hz |
| `tapedeck-rt.py WAVE` | Plays a `.wav` file like a tape, left to right sets the speed, -3 to 3 times, backwards on the left |
| `make_oscilloscope_video.py` | Makes an oscilloscope video of a `.wav` file: draws the frames with matplotlib, then joins them with the sound using `ffmpeg`.  `--fps`, `--width`, `--channel`, `--freq` and `--pk-pk` set it up |

The interactive scripts take `--jack` like `synth.py`, but not its other
options.

## Other files

- `run_from_examples_dir.h`: changes into this folder under `bazel run`.
- `getWavefiles.bash`: fetches the input `.wav` files from Nsound's old
  SourceForge SVN.
