"""Builds the Nsound Python module with setuptools and pybind11, for pip.

pyproject.toml holds the package's metadata.  The module is the C++ library
and the bindings in src/python compiled together, the same sources Bazel
builds into //src/python:Nsound.  For audio playback it downloads PortAudio,
which third_party/portaudio describes, and compiles it into the module.

    pip install .
"""

import glob
import hashlib
import json
import os
import platform
import re
import sys
import tarfile
import tempfile
import urllib.request

from pybind11.setup_helpers import ParallelCompile, Pybind11Extension, build_ext
from setuptools import setup

HERE = os.path.dirname(os.path.abspath(__file__))

# Where the generated Nsound.h goes, before src on the include path.
GENERATED_INCLUDE_DIR = os.path.join("build", "nsound_python_h")

# Left out of a module without audio playback.
BACKEND_SOURCES = ["AudioBackendLibportaudio.cc"]

# PortAudio's version and how to build it, which Bazel reads too.
PORTAUDIO_CONFIG = os.path.join("third_party", "portaudio", "portaudio.json")

# RtMidi, which MidiInput uses, built from source.
RTMIDI_DIR = os.path.join("third_party", "rtmidi")
ALSA_HEADER = "/usr/include/alsa/asoundlib.h"


def read_version():
    """Returns (A, B, C, version) from version.bzl, e.g. ("0", "10", "0",
    "0.10.0.dev1")."""
    with open(os.path.join(HERE, "version.bzl")) as fd:
        text = fd.read()

    parts = dict(re.findall(r'^NSOUND_VERSION_([ABC]) = "(\d+)"$', text, re.M))
    suffix = re.search(r'^NSOUND_VERSION = "%s\.%s\.%s([^"]*)"', text, re.M).group(1)

    version = "%s.%s.%s%s" % (parts["A"], parts["B"], parts["C"], suffix)

    return parts["A"], parts["B"], parts["C"], version


def platform_os():
    """Returns Nsound.h's NSOUND_PLATFORM_OS_* name for this platform."""
    if sys.platform == "win32":
        return "NSOUND_PLATFORM_OS_WINDOWS"

    if sys.platform == "darwin":
        return "NSOUND_PLATFORM_OS_MAC"

    return "NSOUND_PLATFORM_OS_LINUX"


def target_this_macos():
    """Targets the macOS being built on, unless MACOSX_DEPLOYMENT_TARGET is set.

    pybind11 would target macOS 10.14, where AudioPlaybackRt spins while it
    waits.
    """
    version = platform.mac_ver()[0].split(".")

    # From macOS 11 on, wheels are tagged by the major version, e.g. 15.0.
    if int(version[0]) >= 11:
        target = version[0] + ".0"
    else:
        target = ".".join(version[:2])

    os.environ.setdefault("MACOSX_DEPLOYMENT_TARGET", target)


def write_nsound_h(version_a, version_b, version_c, version, playback):
    """Writes the Python module's Nsound.h from src/Nsound/Nsound.h.in.

    The settings match the nsound_python_h target in src/Nsound/BUILD.bazel,
    keep the two in step.
    """
    substitutions = {
        "@PACKAGE_NAME@": "Nsound",
        "@PACKAGE_VERSION_A@": version_a,
        "@PACKAGE_VERSION_B@": version_b,
        "@PACKAGE_VERSION_C@": version_c,
        "@PACKAGE_VERSION@": version,
        "@PACKAGE_RELEASE@": "Nsound-" + version,
        "@NSOUND_ENDIAN@": "NSOUND_LITTLE_ENDIAN",
        "@NSOUND_64_32_BIT@": "#define NSOUND_64_BIT 1",
        "@NSOUND_M_PI@": "// M_PI is defined in math.h",
        "@NSOUND_CUDA@": "#undef NSOUND_CUDA // disabled",
        "@NSOUND_BOOLEAN@": "bool",
        "@NSOUND_INT_8@": "signed char",
        "@NSOUND_INT_16@": "signed short",
        "@NSOUND_INT_32@": "signed int",
        "@NSOUND_INT_64@": "signed long long",
        "@NSOUND_FLOAT_32@": "float",
        "@NSOUND_FLOAT_64@": "double",
        "@NSOUND_U_INT_8@": "unsigned char",
        "@NSOUND_U_INT_16@": "unsigned short",
        "@NSOUND_U_INT_32@": "unsigned int",
        "@NSOUND_U_INT_64@": "unsigned long long",
        "@NSOUND_RAW_INT_64@": "signed long long",
        "@NSOUND_RAW_U_INT_64@": "unsigned long long",
        "@NSOUND_RAW_FLOAT_64@": "double",
        "@NSOUND_PLATFORM_OS@": platform_os(),
        "@NSOUND_LIBPORTAUDIO@": (
            "#define NSOUND_LIBPORTAUDIO 1" if playback
            else "#undef NSOUND_LIBPORTAUDIO // disabled"),
        "@NSOUND_OPENMP@": "#undef NSOUND_OPENMP // disabled",
        "@NSOUND_IN_PYTHON_MODULE@": "#define NSOUND_IN_PYTHON_MODULE 1",
        "@NSOUND_C_PYLAB@": "#define NSOUND_C_PYLAB 1",
    }

    with open(os.path.join(HERE, "src", "Nsound", "Nsound.h.in")) as fd:
        text = fd.read()

    for key, value in substitutions.items():
        text = text.replace(key, value)

    out_dir = os.path.join(HERE, GENERATED_INCLUDE_DIR, "Nsound")
    os.makedirs(out_dir, exist_ok=True)

    with open(os.path.join(out_dir, "Nsound.h"), "w") as fd:
        fd.write(text)


def sources(playback):
    """Returns the library's and the bindings' C++ sources."""
    library = sorted(
        path
        for pattern in ("src/Nsound/*.cc", "src/Nsound/*.cpp")
        for path in glob.glob(pattern)
        if playback or os.path.basename(path) not in BACKEND_SOURCES
    )

    return (
        library + sorted(glob.glob("src/python/*.cc"))
        + [os.path.join(RTMIDI_DIR, "RtMidi.cpp")])


def midi_api():
    """Returns (macros, libraries, link arguments) for RtMidi's system MIDI
    API, as third_party/rtmidi/BUILD.bazel chooses it.
    """
    if sys.platform == "win32":
        return [("__WINDOWS_MM__", None)], ["winmm"], []

    if sys.platform == "darwin":
        frameworks = ("CoreAudio", "CoreFoundation", "CoreMIDI")
        link = [arg for name in frameworks for arg in ("-framework", name)]

        return [("__MACOSX_CORE__", None)], [], link

    if os.path.exists(ALSA_HEADER):
        return [("__LINUX_ALSA__", None)], ["asound", "pthread"], []

    print(
        "WARNING: %s isn't there, so there is no audio playback and "
        "Nsound.MidiInput will find no devices.  Install ALSA's headers, "
        "e.g. libasound2-dev, to play audio and read MIDI." %
        ALSA_HEADER)

    return [("__RTMIDI_DUMMY__", None)], [], []


def portaudio_settings():
    """Returns PORTAUDIO_CONFIG's settings for this system: the archive's,
    with this system's added to "sources" and "include_dirs", its "defines",
    "libraries" and "frameworks", and the "folder" the archive is extracted to.

    Returns None on Linux without ALSA's headers, for no audio playback.
    """
    names = {"win32": "windows", "darwin": "macos"}
    name = names.get(sys.platform, "linux")

    if name == "linux" and not os.path.exists(ALSA_HEADER):
        return None

    with open(PORTAUDIO_CONFIG) as fd:
        settings = json.load(fd)

    system = settings.pop("platforms")[name]

    for key, value in system.items():
        settings[key] = settings.get(key, []) + value

    # Named for its hash, so a new archive is extracted anew.
    settings["folder"] = os.path.join(
        "build", "portaudio-" + settings["sha256"][:12])

    return settings


def fetch_portaudio(settings):
    """Downloads the PortAudio archive, checks its SHA-256 and extracts it to
    its folder, unless that is already done.
    """
    folder = settings["folder"]

    if os.path.isdir(folder):
        return

    print("Downloading " + settings["url"], flush=True)

    with urllib.request.urlopen(settings["url"], timeout=60) as response:
        archive = response.read()

    sha256 = hashlib.sha256(archive).hexdigest()

    if sha256 != settings["sha256"]:
        raise RuntimeError(
            "%s has the SHA-256 %s, %s expects %s" % (
                settings["url"], sha256, PORTAUDIO_CONFIG, settings["sha256"]))

    parent = os.path.dirname(folder)
    os.makedirs(parent, exist_ok=True)

    # Renamed once whole, so a folder that is there is complete.
    with tempfile.TemporaryDirectory(dir=parent) as temporary:
        path = os.path.join(temporary, "portaudio.tgz")

        with open(path, "wb") as fd:
            fd.write(archive)

        with tarfile.open(path) as tar:
            # Pythons older than the extraction filters don't take one.
            safe = {"filter": "data"} if hasattr(tarfile, "data_filter") else {}
            tar.extractall(temporary, **safe)

        os.rename(os.path.join(temporary, settings["strip_prefix"]), folder)


class BuildExtension(build_ext):
    """Builds the module, compiling PortAudio's C sources into it first."""

    def build_extension(self, ext):
        settings = ext.portaudio

        if settings:
            fetch_portaudio(settings)
            folder = settings["folder"]
            msvc = self.compiler.compiler_type == "msvc"

            # Not with the module's compile arguments, which are for C++.
            ext.extra_objects = self.compiler.compile(
                sorted(
                    path
                    for pattern in settings["sources"]
                    for path in glob.glob(os.path.join(folder, pattern))),
                output_dir=self.build_temp,
                macros=[tuple(d.split("=", 1)) for d in settings["defines"]],
                include_dirs=[
                    os.path.join(folder, d) for d in settings["include_dirs"]],
                # Its warnings are its own, and it goes in a shared library.
                extra_postargs=["/w"] if msvc else ["-w", "-fPIC"])

        super().build_extension(ext)


def main():
    """Generates Nsound.h, then builds the package."""
    os.chdir(HERE)

    version_a, version_b, version_c, version = read_version()

    portaudio = portaudio_settings()

    write_nsound_h(version_a, version_b, version_c, version, bool(portaudio))

    # Compile on every core, NSOUND_BUILD_JOBS sets the number.
    ParallelCompile("NSOUND_BUILD_JOBS", default=0).install()

    if sys.platform == "win32":
        extra_compile_args = ["/D_CRT_SECURE_NO_WARNINGS"]
    else:
        # The same code generation flags as Bazel's.
        extra_compile_args = ["-fno-strict-aliasing", "-fwrapv"]

    # Before Pybind11Extension, which reads the target.
    if sys.platform == "darwin":
        target_this_macos()

    macros, libraries, extra_link_args = midi_api()

    include_dirs = [GENERATED_INCLUDE_DIR, "src", RTMIDI_DIR]

    if portaudio:
        include_dirs.append(os.path.join(portaudio["folder"], "include"))
        libraries = libraries + portaudio["libraries"]
        for name in portaudio["frameworks"]:
            extra_link_args += ["-framework", name]

    module = Pybind11Extension(
        "Nsound._Nsound",
        sources(bool(portaudio)),
        cxx_std=20,
        include_dirs=include_dirs,
        define_macros=macros,
        libraries=libraries,
        extra_compile_args=extra_compile_args,
        extra_link_args=extra_link_args,
    )
    module.portaudio = portaudio

    setup(
        version=version,
        packages=["Nsound"],
        package_dir={"Nsound": "src/python/Nsound"},
        ext_modules=[module],
        cmdclass={"build_ext": BuildExtension},
    )


main()
