#!/usr/bin/env python3
"""Rename chosen functions of the generated code, so that hand-written ones take their place.

f_<address> becomes f_<address>_game in a copy of the file that defines it, and the program
supplies f_<address>, which may call the other. The generated files are not changed.
Prints one line for each file copied: the original and the copy, separated by a |."""

import argparse
from pathlib import Path
import re
import sys

# In mga2.exe. 088a2d00: a text box and its text (save_words.c). 088a7de0: which parts of the
# game are open (solid_eye.c). 089b05f4: the end of a film (film_stop.c). 088ce33c: drawing a
# layout (card_labels.c). 0880bc88: the matrices of a view (free_camera.c).
# game_library.c and runtime_exports.def have the same list.
WRAPPED = ("0880bc88", "088a2d00", "088a7de0", "088ce33c", "088cf268", "088dfcec", "089b05f4")


def extra_functions(path: Path | None) -> tuple[list[str], list[str]]:
    """What a build with more in it replaces as well, and what it calls and leaves as it is."""
    if path is None:
        return [], []
    lists = []
    for name in ("EXTRA_REPLACED", "EXTRA_CALLED"):
        line = re.search(rf"^#define {name}\(X\)(.*)$", path.read_text(encoding="utf-8"), re.M)
        if not line:
            raise ValueError(f"{path} has no {name}")
        lists.append(re.findall(r"\bX\(([0-9a-f]{8})\)", line.group(1)))
    return lists[0], lists[1]


def wrap(sources: list[Path], out: Path, addresses: list[str]) -> list[tuple[Path, Path]]:
    left = {f"void f_{address}(CpuState *s) {{": address for address in addresses}
    copies = []
    for source in sources:
        text = source.read_text(encoding="utf-8")
        here = [line for line in left if line in text]
        if not here:
            continue
        for line in here:
            name = f"f_{left.pop(line)}"
            if text.count(line) != 1:
                raise ValueError(f"{name} is defined more than once in {source}")
            text = text.replace(line, f"void {name}_game(CpuState *s) {{")
        copy = out / source.name
        out.mkdir(parents=True, exist_ok=True)
        if not copy.is_file() or copy.read_text(encoding="utf-8") != text:
            copy.write_text(text, encoding="utf-8", newline="\n")
        copies.append((source, copy))
    if left:
        raise ValueError("not in the generated code: " + ", ".join(sorted(left.values())))
    return copies


def addresses(source: Path) -> list[str]:
    """What a C file replaces: each f_<address>_game it declares."""
    text = source.read_text(encoding="utf-8")
    found = re.findall(r"^void f_([0-9a-f]{8})_game\(CpuState \*s\);$", text, flags=re.M)
    if not found:
        raise ValueError(f"{source} declares none of the game's functions")
    return found


def wrap_generated(gen: Path, out: Path, source: Path,
                   also: Path | None = None) -> list[tuple[Path, Path]]:
    """Everything that is replaced: WRAPPED, what `source` lists, and the extra functions."""
    return wrap(sorted(gen.glob("mga2_recomp_[0-9]*.c")), out,
                [*WRAPPED, *extra_functions(also)[0], *addresses(source)])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gen", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--with", dest="source", type=Path, required=True,
                        help="the C file that declares each f_<address>_game it calls")
    parser.add_argument("--also", type=Path, help="a list of extra functions")
    args = parser.parse_args()
    try:
        for source, copy in wrap_generated(args.gen, args.out, args.source, args.also):
            print(f"{source.name}|{copy.as_posix()}")
    except (OSError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
