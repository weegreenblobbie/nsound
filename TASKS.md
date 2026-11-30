Claude / Gemini and I will work on the following.

Add all the nsound instruments to the bebot pygame gui synth
------------------------------------------------------------

[x] Select the instrument from a drop down
[x] Each instrument has custom slider controls as nessary
[x] Global settings for each instrument: snap to simitone, arpeggio, chords

Model a cello from real audio samples
-------------------------------------

[x] Cello and CelloTable

Support midi keyboards / controllers
------------------------------------

[x] Add support to receive midi events from a keyboard or controller
[x] Integrate playing midi keyboard into the pygame gui synth
[ ] Map knobs, sliders and pads to the synth's controls

Build or link with PortAudio for pip install
--------------------------------------------

[x] Insure a python package build supports audio playback


Doxygen bazel build
-------------------

[x] Rendr the reference and user guides with bazel
[x] Build them on Windows
[ ] Build them on macOS, tested only by GitHub CI
[ ] Fix the reference's Doxygen warnings
[ ] Publish the reference and user guides to my website

Publish to bazel bcr
--------------------

[ ] Add nsound to the bazel bcr

Found 2026-11-30 by building an empty project that depends on this checkout,
on Linux with gcc.  A dependency's .bazelrc is ignored.

| The project's settings              | Result                                 |
|-------------------------------------|----------------------------------------|
| None                                | Fails: no matplotlib for its Python    |
| --@nsound//bazel:c_pylab=false      | Fails to compile: needs C++20          |
| That and --cxxopt=-std=c++20        | Builds and runs                        |
| Python 3.12 default and C++20       | Builds and runs                        |

Make nsound build as a dependency:

[ ] Move -std=c++20 (/std:c++20 with MSVC), -fno-strict-aliasing and -fwrapv
    from .bazelrc into the targets' copts, warnings as errors stay in .bazelrc
[ ] Turn //bazel:c_pylab off by default and on in .bazelrc (proposed, to be
    decided)
[ ] Turn //bazel:openmp off by default on macOS, only .bazelrc does now
    (expected to fail there, not tried)
[ ] Add the version to module() in MODULE.bazel, with a test that it matches
    version.bzl
[ ] Add a test project, e.g. e2e/bcr/, for the registry's checks and CI to build

Publish:

[ ] Release a version: change version.bzl's 0.10.0.dev1 to e.g. 0.10.0, tag it
    and attach a source archive to the GitHub release, the registry needs a
    stable download
[ ] Write modules/nsound/ for the registry, `bazel run //tools:add_module` in a
    clone of it does:
    - metadata.json: homepage, repository, versions and the maintainer's GitHub
      name and numeric ID (decide which email, if any, to list)
    - <version>/source.json: the archive's address and integrity hash
    - <version>/MODULE.bazel: a copy of ours
    - <version>/presubmit.yml: platforms, Bazel versions and the test project
[ ] Open the pull request.  The registry's CI must pass and a maintainer reviews
    a new module, first time contributors may need to sign a CLA
[ ] Optional: send later releases with publish-to-bcr

Not checked:

- A depending project on macOS, Windows or with clang
- Bazel versions older than 9.3.2, choose which to support
- A project that also uses the registry's portaudio could link two copies
- The name nsound was free: bcr.bazel.build had no such module

Links:

- https://github.com/bazelbuild/bazel-central-registry/blob/main/docs/README.md
- https://github.com/bazel-contrib/publish-to-bcr

Publish to pypi
---------------
[ ] Publish a new nsound pyton package on pypi
