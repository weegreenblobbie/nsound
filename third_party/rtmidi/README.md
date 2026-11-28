# RtMidi

MIDI input and output for Windows, macOS and Linux, by Gary P. Scavone, under
the MIT style license in `LICENSE`.  `Nsound::MidiInput` uses it.

`RtMidi.cpp`, `RtMidi.h` and `LICENSE` are the unchanged files of release 6.1.0:

    https://github.com/thestk/rtmidi/archive/refs/tags/6.1.0.tar.gz
    SHA-256 809ce56bfa67b80afcfa566927ce242a60b6f4c1bacc7e89486fbcf5624c5721

Bazel (`BUILD.bazel`) and `setup.py` build it from these sources, with the
system's MIDI API:

| System | Define | Links |
|---|---|---|
| Linux | `__LINUX_ALSA__` | ALSA, Bazel builds it |
| macOS | `__MACOSX_CORE__` | CoreMIDI, CoreAudio, CoreFoundation |
| Windows | `__WINDOWS_MM__` | winmm |

`pip` on Linux uses the system's ALSA headers (Debian's `libasound2-dev`).
Without them RtMidi is built with no MIDI API, and finds no devices.
