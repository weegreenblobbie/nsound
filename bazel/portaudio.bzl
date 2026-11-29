"""portaudio_repository: PortAudio's sources, as a Bazel library.

third_party/portaudio/portaudio.json says which archive and how to build it,
for this rule and for setup.py.
"""

# The libraries Bazel builds, the others are the system's.
_BAZEL_LIBRARIES = {"asound": "@alsa_lib//:asound"}

_BUILD = '''"""PortAudio {version}, made by bazel/portaudio.bzl of Nsound."""

load("@rules_cc//cc:defs.bzl", "cc_library")

cc_library(
    name = "portaudio",
    srcs = glob({sources}) + select({platform_sources}),
    hdrs = glob(["include/*.h"]),
    copts = ["-w"],
    defines = select({defines}),
    includes = {include_dirs} + select({platform_include_dirs}),
    linkopts = select({linkopts}),
    textual_hdrs = glob(["src/**/*.h"]),
    visibility = ["//visibility:public"],
    deps = select({deps}),
)
'''

def _by_platform(config, value):
    """Returns a select() dict, "value(platform)" of each platform."""
    return {
        "@platforms//os:" + name: value(platform)
        for name, platform in config["platforms"].items()
    }

def _select_text(choices, globbed = False):
    """Returns the text of a select() dict, its values globbed if asked."""
    return "{%s}" % ", ".join([
        "%s: %s" % (
            repr(key),
            "glob(%s)" % repr(value) if globbed else repr(value),
        )
        for key, value in choices.items()
    ])

def _linkopts(os_name, platform):
    """Returns the link options for a platform's system libraries."""
    options = []

    for name in platform["libraries"]:
        if name in _BAZEL_LIBRARIES:
            continue

        if os_name == "windows":
            options.append("-DEFAULTLIB:%s.lib" % name)
        else:
            options.append("-l" + name)

    for name in platform["frameworks"]:
        options.append("-framework " + name)

    return options

def _portaudio_repository_impl(ctx):
    config = json.decode(ctx.read(ctx.attr.config))

    ctx.download_and_extract(
        url = config["url"],
        sha256 = config["sha256"],
        stripPrefix = config["strip_prefix"],
    )

    ctx.file("BUILD.bazel", _BUILD.format(
        version = config["version"],
        sources = repr(config["sources"]),
        platform_sources = _select_text(
            _by_platform(config, lambda p: p["sources"]),
            globbed = True,
        ),
        defines = _select_text(_by_platform(config, lambda p: p["defines"])),
        include_dirs = repr(config["include_dirs"]),
        platform_include_dirs = _select_text(
            _by_platform(config, lambda p: p["include_dirs"]),
        ),
        linkopts = _select_text({
            "@platforms//os:" + name: _linkopts(name, platform)
            for name, platform in config["platforms"].items()
        }),
        deps = _select_text(_by_platform(config, lambda p: [
            _BAZEL_LIBRARIES[name]
            for name in p["libraries"]
            if name in _BAZEL_LIBRARIES
        ])),
    ))

portaudio_repository = repository_rule(
    implementation = _portaudio_repository_impl,
    attrs = {
        "config": attr.label(
            mandatory = True,
            doc = "portaudio.json",
        ),
    },
    doc = "Downloads PortAudio and writes its BUILD file.",
)
