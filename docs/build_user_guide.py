"""Builds the user guide's HTML pages with Sphinx, for docs/sphinx.bzl.

The guide's code writes audio files next to its pages, and runs an example by
its path from them, so the files are copied into a scratch folder, laid out as
in the source tree, and built there.  Any warning fails the build.
"""

import argparse
import contextlib
import os
import shutil
import sys
import tempfile

from sphinx.cmd.build import main as sphinx_build


def main() -> int:
    """Copies the files, builds the pages, returns Sphinx's exit code."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", required=True, help="conf.py's folder")
    parser.add_argument("--out", required=True, help="the pages' folder")
    parser.add_argument("files", nargs="+", help="the files to copy")
    args = parser.parse_args()

    out = os.path.abspath(args.out)

    with tempfile.TemporaryDirectory() as scratch:
        tree = os.path.join(scratch, "tree")

        for path in args.files:
            copy = os.path.join(tree, path)
            os.makedirs(os.path.dirname(copy), exist_ok=True)
            # Only the contents: the copy can be written over.
            shutil.copyfile(path, copy)

        # For the Python programs the guide's code runs.
        os.environ["PYTHONPATH"] = os.pathsep.join(sys.path)
        # pygame, which that program imports, reads PATH on Windows, where
        # Bazel's build actions have none.
        os.environ.setdefault("PATH", os.defpath)
        # matplotlib draws into images, and keeps its cache here.
        os.environ["MPLBACKEND"] = "Agg"
        os.environ["MPLCONFIGDIR"] = os.path.join(scratch, "matplotlib")

        # conf.py's folder is source, in the folder the guide's code runs in.
        source = os.path.join(tree, args.source)

        # Left again before the scratch folder is deleted: Windows can't delete
        # the folder a program is in.
        with contextlib.chdir(os.path.dirname(source)):
            return sphinx_build([
                "-b", "html",
                "-W", "--keep-going",
                "-d", os.path.join(scratch, "doctrees"),
                source, out])


if __name__ == "__main__":
    sys.exit(main())
