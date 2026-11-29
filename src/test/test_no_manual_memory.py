"""Tests that the C and C++ sources under src manage no memory by hand: no new,
delete, malloc or free.  Use std::make_unique, std::make_shared and
std::vector.
"""

import os
import re
import unittest

SOURCE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# The folders with C++ sources.  Bazel gives the test those whose BUILD.bazel
# calls cc_sources() and are named in src/test/BUILD.bazel.
FOLDERS = ("Nsound", "bin", "examples", "python", "test")
EXTENSIONS = (".c", ".cc", ".cpp", ".cu", ".h", ".hpp", ".in")

# What isn't code, and numbers, whose digit separators aren't quotes.
NOT_CODE = re.compile(
    r"""
    //[^\n]*                                    # comments
    | /\*.*?\*/
    | R"(?P<end>[^(\s]*)\(.*?\)(?P=end)"        # raw strings
    | "(?:\\.|[^"\\\n])*"                       # strings
    | \b\d(?:'?[\w.])*                          # numbers
    | '(?:\\.|[^'\\\n])+'                       # characters
    | ^[ \t]*\#[ \t]*include[^\n]*              # includes, e.g. <new>
    """,
    re.VERBOSE | re.DOTALL | re.MULTILINE)

FORBIDDEN = re.compile(
    r"""
    \b(?:new|delete)\b
    # The C functions' calls, not methods with their names.
    | (?<![\w.>])(?:malloc|calloc|realloc|aligned_alloc|strdup|strndup|free)
        (?=\s*\()
    """,
    re.VERBOSE)

# "= delete" removes a function.
DELETED_FUNCTION = re.compile(r"=\s*delete\b(?=\s*[;,])")


def blank(match: re.Match) -> str:
    """Returns the match's line ends, so the lines keep their numbers."""
    return " " + "\n" * match.group().count("\n")


def find_manual_memory(source: str) -> list:
    """Returns (line number, word) of each use in a C++ source."""
    code = DELETED_FUNCTION.sub(blank, NOT_CODE.sub(blank, source))

    return [
        (code.count("\n", 0, match.start()) + 1, match.group())
        for match in FORBIDDEN.finditer(code)]


def source_files() -> list:
    """Returns the path of each C and C++ file under src."""
    return sorted(
        os.path.join(folder, name)
        for folder, _, names in os.walk(SOURCE_DIR)
        for name in names if name.endswith(EXTENSIONS))


class TestFindManualMemory(unittest.TestCase):
    """What counts as a use."""

    def test_finds_each_word_on_its_line(self):
        """Every way to allocate or release by hand."""
        for statement, word in (
                ("auto * a = new Buffer(3);", "new"),
                ("int * b = new int [7];", "new"),
                ("new (storage) Buffer;", "new"),
                ("delete a;", "delete"),
                ("delete [] b;", "delete"),
                ("x = malloc(4);", "malloc"),
                ("x = std::calloc (2, 4);", "calloc"),
                ("x = ::realloc(x, 8);", "realloc"),
                ("x = aligned_alloc(16, 32);", "aligned_alloc"),
                ("s = strdup(name);", "strdup"),
                ("s = strndup(name, 3);", "strndup"),
                ("free(x);", "free")):
            with self.subTest(statement):
                self.assertEqual(
                    find_manual_memory("int n;\n\n" + statement), [(3, word)])

    def test_finds_uses_after_text_that_isnt_code(self):
        """A comment, a string, a character or a number hides nothing after
        it.
        """
        source = "\n".join((
            "// it's", "/* a", " \" */ new A;",
            "f(\"//\", '\"', 1'000); delete b;",
            "g(R\"x(\n)\" new )x\"); free(c);",
            "h(48'000.0, '\\''); malloc(1);"))

        self.assertEqual(
            find_manual_memory(source),
            [(3, "new"), (4, "delete"), (6, "free"), (7, "malloc")])

    def test_ignores_what_isnt_a_use(self):
        """Comments, strings, includes, deleted functions and other names."""
        source = "\n".join((
            "#include <new>",
            "// a new buffer, delete it, free(x)",
            "/* new\n delete */",
            "print(\"new delete malloc(\");",
            "A(const A &) = delete;",
            "A & operator=(const A &) =\n    delete;",
            "void f(int) = delete, g();",
            "pool.free(x); pool->free(x); is_free(x); renew(new_value);",
            "int free = 0;"))

        self.assertEqual(find_manual_memory(source), [])


class TestSources(unittest.TestCase):
    """The sources under src."""

    def test_every_folder_is_read(self):
        """So the next test can't pass for want of files."""
        folders = {
            os.path.relpath(path, SOURCE_DIR).split(os.sep)[0]
            for path in source_files()}

        self.assertEqual(sorted(folders), sorted(FOLDERS))

    def test_no_manual_memory(self):
        """None at all."""
        found = []

        for path in source_files():
            with open(path, encoding="utf-8", errors="replace") as file:
                found += [
                    "%s:%d: %s" % (
                        os.path.relpath(path, SOURCE_DIR), line, word)
                    for line, word in find_manual_memory(file.read())]

        self.assertEqual(
            found, [],
            "use std::make_unique, std::make_shared or std::vector")


if __name__ == "__main__":
    unittest.main()
