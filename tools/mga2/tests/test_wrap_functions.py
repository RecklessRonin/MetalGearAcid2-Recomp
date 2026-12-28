"""Renaming functions of the generated code so that hand-written ones take their place."""

from pathlib import Path
import tempfile
import unittest

from tools.mga2.wrap_functions import WRAPPED, addresses, wrap, wrap_generated


class WrapFunctionsTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.out = self.root / "out"
        self.first = self.source("mga2_recomp_000.c", "void f_08800000(CpuState *s) {\n}\n")
        self.second = self.source(
            "mga2_recomp_001.c",
            "void f_08800010(CpuState *s) {\n    f_08800020(s);\n}\n"
            "void f_08800020(CpuState *s) {\n    f_08800010(s);\n}\n",
        )

    def source(self, name, text):
        path = self.root / name
        path.write_text(text, encoding="utf-8")
        return path

    def test_only_the_definition_is_renamed(self):
        before = self.second.read_text(encoding="utf-8")
        copies = wrap([self.first, self.second], self.out, ["08800010"])
        self.assertEqual(copies, [(self.second, self.out / self.second.name)])
        text = copies[0][1].read_text(encoding="utf-8")
        self.assertIn("void f_08800010_game(CpuState *s) {", text)
        self.assertIn("    f_08800010(s);", text)
        self.assertIn("void f_08800020(CpuState *s) {", text)
        self.assertEqual(self.second.read_text(encoding="utf-8"), before)

    def test_an_unchanged_copy_is_left_alone(self):
        copy = wrap([self.second], self.out, ["08800010"])[0][1]
        stamp = copy.stat().st_mtime_ns
        wrap([self.second], self.out, ["08800010"])
        self.assertEqual(copy.stat().st_mtime_ns, stamp)

    def test_a_function_that_is_not_there_is_an_error(self):
        with self.assertRaisesRegex(ValueError, "08800030"):
            wrap([self.first, self.second], self.out, ["08800000", "08800030"])

    def test_the_list_comes_from_the_replacements(self):
        source = self.source("replacements.c", "void f_08800010_game(CpuState *s);\n"
                             "void f_08800010(CpuState *s) {\n    f_08800010_game(s);\n}\n")
        self.assertEqual(addresses(source), ["08800010"])
        with self.assertRaisesRegex(ValueError, "none"):
            addresses(self.first)

    def test_both_kinds_of_replacement_are_renamed(self):
        self.source("mga2_recomp_003.c", "".join(
            f"void f_{address}(CpuState *s) {{\n}}\n" for address in WRAPPED))
        source = self.source("replacements.c", "void f_08800010_game(CpuState *s);\n")
        copies = wrap_generated(self.root, self.out, source)
        self.assertEqual([copy.name for _, copy in copies],
                         ["mga2_recomp_001.c", "mga2_recomp_003.c"])

    def test_a_function_defined_twice_is_an_error(self):
        twice = self.source("mga2_recomp_002.c", "void f_08800040(CpuState *s) {\n}\n" * 2)
        with self.assertRaisesRegex(ValueError, "more than once"):
            wrap([twice], self.out, ["08800040"])


if __name__ == "__main__":
    unittest.main()
