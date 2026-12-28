from __future__ import annotations

from pathlib import Path
import re
import sys
import tempfile
import tomllib
import unittest


TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import share_code


HEADER = '''/* header */
#ifndef {upper}_RECOMP_H
void {prefix}_register(void);
extern int {prefix}_count;
static inline int helper(void) {{ return 1; }}
#endif
'''
TRACE = "SR_TRACE_BEGIN(s, 0x{at:08x}u, 0x{word:08x}u);"


def function(prefix, entry, words, body):
    """A function as the generator writes it. None in words stands for a call."""
    name = f"{prefix}_f_{entry:08x}"
    lines = ["    SR_YIELD(s);\n", "    int _code_matches = 1;\n"]
    for index, word in enumerate(words):
        at = entry + 4 * index
        if word is None:
            lines.append(f"    if ((MEM_R32(0x{at:08x}u) >> 26) != 0x03u) _code_matches = 0;\n")
        else:
            lines.append(f"    if (MEM_R32(0x{at:08x}u) != 0x{word:08x}u) _code_matches = 0;\n")
    lines.append(
        "    if (!_code_matches) { SR_GPR_SYNC(do { s->r[2]=r2; } while (0)); "
        f"sr_disable_native_function({name}); "
        f'SR_INTERPRET_TAIL(s, 0x{entry:08x}u, "{prefix}"); }}\n'
    )
    return f"void {name}(CpuState *s) {{\n{''.join(lines)}{body}}}\n"


def loader(prefix, entry, address, callee, word=0x24020001):
    """Reads a constant, a place near itself and an address, jumps and calls."""
    body = (
        f"    {TRACE.format(at=entry, word=word)} SR_GPR(s, 2) = 0x00000001u;\n"
        f"  L_{entry + 4:08x}: ;\n"
        f"    SR_GPR(s, 3) = 0x{address:08x}u;\n"
        f"    SR_GPR(s, 4) = 0x{address:08x}u;\n"
        f"    SR_GPR(s, 31) = 0x{entry + 12:08x}u;\n"
        f"    {prefix}_f_{callee:08x}(s);\n"
        f"    goto L_{entry + 4:08x};\n"
    )
    return function(prefix, entry, [word, 0x3C030000 | address >> 16, None], body)


def leaf(prefix, entry, value):
    return function(prefix, entry, [0x24020000 | value], f"    SR_GPR(s, 2) = 0x{value:08x}u;\n")


class ShareCodeTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.modules = self.root / "modules"
        self.modules.mkdir()

    def module(self, prefix, *functions, header=HEADER):
        directory = self.modules / prefix
        directory.mkdir()
        (directory / f"{prefix}_recomp.h").write_text(
            header.format(prefix=prefix, upper=prefix.upper()), encoding="utf-8"
        )
        (directory / f"{prefix}_recomp_000.c").write_text(
            f'/* generated */\n#include "{prefix}_recomp.h"\n\n' + "\n".join(functions),
            encoding="utf-8",
        )
        (directory / f"{prefix}_recomp_register.c").write_text(
            f"void {prefix}_register(void) {{}}\n", encoding="utf-8"
        )

    def share(self, *prefixes):
        temporary = self.root / "temporary"
        temporary.mkdir()
        name = share_code.share(self.modules, list(prefixes), temporary, 1)
        return (
            (self.modules / name / f"{name}_recomp_000.c").read_text(encoding="utf-8"),
            {
                prefix: "".join(
                    path.read_text(encoding="utf-8")
                    for path in sorted((self.modules / prefix).glob("*.c"))
                )
                for prefix in prefixes
            },
        )

    def two_modules(self):
        self.module("one", loader("one", 0x1000, 0x8001, 0x1100), leaf("one", 0x1100, 5))
        self.module("two", loader("two", 0x3000, 0x8AAA, 0x3200), leaf("two", 0x3200, 7))
        return self.share("one", "two")

    def test_copies_that_differ_in_addresses_become_one(self):
        shared, modules = self.two_modules()
        self.assertEqual(shared.count("const StageCode *c) {"), 2)
        # the constant that never changes, the one that moves with the function, the table
        self.assertIn("SR_GPR(s, 2) = 0x00000001u;", shared)
        self.assertIn("SR_GPR(s, 31) = (c->at + 0xcu);", shared)
        self.assertIn("SR_GPR(s, 3) = c->k[0];", shared)
        self.assertIn("SR_GPR(s, 4) = c->k[0];", shared)
        self.assertIn("c->f[0](s);", shared)
        self.assertIn("goto L_0;", shared)
        self.assertNotRegex(shared, r"\b(one|two)_")
        for prefix, entry, address, callee in (
            ("one", 0x1000, 0x8001, 0x1100), ("two", 0x3000, 0x8AAA, 0x3200)
        ):
            text = modules[prefix]
            self.assertIn(f"void {prefix}_f_{entry:08x}(CpuState *s) {{", text)
            self.assertIn(f"0x{address:x}u", text)
            self.assertRegex(text, rf"RecompFn f\[\] = {{\n    {prefix}_f_{callee:08x},")

    def test_every_function_keeps_its_code_check(self):
        _, modules = self.two_modules()
        for prefix, entry in (("one", 0x1000), ("two", 0x3000)):
            text = modules[prefix]
            self.assertEqual(text.count("if (!mga2_stage_enter(s, c)) SR_INTERPRET_TAIL("), 2)
            self.assertIn(f'SR_INTERPRET_TAIL(s, 0x{entry:08x}u, "{prefix}")', text)
            words = re.search(r"uint32_t words\[\] = \{(.*?)\};", text, re.S)[1]
            words = [int(word[:-1], 16) for word in re.findall(r"0x[0-9a-f]+u", words)]
            self.assertEqual(words[0], 0x24020001)
            self.assertEqual(words[2], share_code.CALL)
            self.assertIn(f"{{{prefix}_f_{entry:08x}, &image, k + 0, f + 0, runs + 0, 1, "
                          f"0x{entry:08x}u}}", text)

    def test_instruction_words_are_read_from_memory_for_the_trace(self):
        shared, _ = self.two_modules()
        self.assertIn("SR_TRACE_BEGIN(s, (c->at + 0x0u), MEM_R32((c->at + 0x0u)));", shared)

    def test_a_function_used_once_stays_in_its_module(self):
        self.module("one", loader("one", 0x1000, 0x8001, 0x1100), leaf("one", 0x1100, 5))
        self.module("two", leaf("two", 0x3200, 7))
        shared, modules = self.share("one", "two")
        self.assertEqual(shared.count("const StageCode *c) {"), 1)
        self.assertIn("SR_GPR(s, 3) = 0x00008001u;", modules["one"])
        self.assertIn("mga2_stage_enter(s, c)", modules["one"])

    def test_code_that_differs_is_not_shared(self):
        self.module("one", leaf("one", 0x1000, 5))
        other = leaf("two", 0x1000, 5).replace("SR_GPR(s, 2) =", "SR_GPR(s, 3) =")
        self.module("two", other)
        shared, _ = self.share("one", "two")
        self.assertNotIn("StageCode *c) {", shared)

    def test_functions_of_another_length_are_not_shared(self):
        body = "    SR_GPR(s, 2) = 0x00000005u;\n"
        self.module("one", function("one", 0x1000, [1], body))
        self.module("two", function("two", 0x1000, [1, 0], body))
        shared, _ = self.share("one", "two")
        self.assertNotIn("StageCode *c) {", shared)

    def test_import_stubs_are_kept(self):
        stub = 'void one_f_00002000(CpuState *s) {  /* import: x */\n    hle(s, "x");\n}\n'
        self.module("one", leaf("one", 0x1000, 5), stub)
        self.module("two", leaf("two", 0x1000, 5))
        _, modules = self.share("one", "two")
        self.assertIn(stub, modules["one"])

    def test_what_cannot_be_shared_is_refused(self):
        good = leaf("one", 0x1000, 5)
        for bad, message in (
            (good.replace("    SR_YIELD(s);\n", ""), "unexpected start"),
            (good.replace("sr_disable_native_function", "ignore"), "unexpected code check"),
            (good.replace("SR_GPR(s, 2) =", "static int x ="), "cannot be shared"),
            (good.replace("SR_GPR(s, 2) =", "one_other ="), "in an unknown way"),
            (good + "int stray;\n", "unexpected text"),
        ):
            with self.subTest(message), tempfile.TemporaryDirectory() as temporary:
                self.root = Path(temporary)
                self.modules = self.root / "modules"
                self.modules.mkdir()
                self.module("one", bad)
                with self.assertRaisesRegex(ValueError, message):
                    self.share("one")

    def test_headers_must_agree(self):
        self.module("one", leaf("one", 0x1000, 5))
        self.module("two", leaf("two", 0x1000, 5), header=HEADER + "#define OTHER 1\n")
        with self.assertRaisesRegex(ValueError, "headers differ"):
            self.share("one", "two")

    def test_expand_gives_back_the_constants(self):
        uses = [
            ("a", 0x1000, "", [1, 0x1010, 0x8000], ["x"], ()),
            ("b", 0x2000, "", [1, 0x2010, 0x9999], ["y"], ()),
        ]
        expressions, functions, values, callees = share_code._columns(uses)
        self.assertEqual(expressions, ["0x00000001u", "(c->at + 0x10u)", "c->k[0]"])
        for index, use in enumerate(uses):
            self.assertEqual(
                share_code.expand("", expressions, functions, use[1], values[index],
                                  callees[index]),
                (use[3], use[4]),
            )


class StagePolicyTests(unittest.TestCase):
    def test_the_stage_list_matches_the_configuration(self):
        with (TOOLS.parents[1] / "config" / "mga2.toml").open("rb") as stream:
            modules = tomllib.load(stream)["native_module"]
        expected = sorted(
            (path.removeprefix("disc0:/sce_"), module["sha1"],
             module["symbol_prefix"].removeprefix("mga2_stage_"))
            for module in modules if "/stage/" in module["file"]
            for path in module["load_paths"]
        )
        text = (TOOLS / "stage_modules.inc").read_text(encoding="utf-8")
        listed = re.findall(r'^STAGE\("(\w+)", "([0-9a-f]{40})", (\w+)\)$', text, re.M)
        self.assertEqual(sorted(listed), expected)
        self.assertEqual(text.count("STAGE("), len(listed))
        self.assertEqual(len({path for path, _, _ in listed}), len(listed))


if __name__ == "__main__":
    unittest.main()
