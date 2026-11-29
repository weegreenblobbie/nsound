# PortAudio

Audio playback for Windows, macOS and Linux, under the MIT style license in the
archive's `LICENSE.txt`.  `Nsound::AudioPlayback` and `AudioPlaybackRt` use it.

Its sources aren't kept here.  `portaudio.json` says which archive to download,
its SHA-256, and how to build it on each system.  Both builds read it:

- Bazel: `bazel/portaudio.bzl` makes the `@portaudio` repository from it, and
  builds ALSA too, from the Bazel registry.
- `pip`: `setup.py` downloads the archive into `build/`, which needs the
  network, and compiles it into the Python module.  On Linux it uses the
  system's ALSA headers and library (Debian's `libasound2-dev`), without them
  the module has no audio playback.

| Key | Meaning |
|---|---|
| `version`, `url`, `sha256`, `strip_prefix` | The archive and the folder inside it |
| `include_dirs`, `sources` | Used on every system, `sources` are glob patterns |
| `platforms` | For `linux`, `macos` and `windows`: more `sources` and `include_dirs`, the preprocessor `defines`, and the system `libraries` and macOS `frameworks` to link |

To change version, update the first four keys, then check each system's
`sources`.  A SHA-256 is printed by `sha256sum <archive>`.
