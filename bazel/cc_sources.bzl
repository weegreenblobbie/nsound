"""cc_sources: a package's C and C++ files, for tests and docs that read them."""

def cc_sources():
    """Declares :cc_sources, the C and C++ files in and under the package."""
    native.filegroup(
        name = "cc_sources",
        srcs = native.glob(
            [
                "**/*." + extension
                for extension in ("c", "cc", "cpp", "cu", "h", "hpp", "in")
            ],
            allow_empty = True,
        ),
        visibility = [
            "//docs:__pkg__",
            "//src/test:__pkg__",
        ],
    )
