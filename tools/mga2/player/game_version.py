#!/usr/bin/env python3
"""Print what mga2.exe and the game library must agree on, as a short hash.

It covers the code generator, its settings and the runtime header the game's code uses, so a
library built by another version is refused instead of misbehaving.
"""

import argparse
import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PROJECT_FILES = (
    "config/mga2.toml", "tools/mga2/extract.py", "tools/mga2/gen.py", "tools/mga2/share_code.py",
    "tools/mga2/stage_link.py", "tools/mga2/stage_code.c", "tools/mga2/stage_code.h",
    "tools/mga2/stage_modules.inc", "tools/mga2/module_policy.c",
    "tools/mga2/wrap_functions.py", "tools/mga2/wide_scene.c", "tools/mga2/ultrawide.h",
    "tools/mga2/player/compile_settings.py", "tools/mga2/player/game_module.c",
    "tools/mga2/player/runtime_exports.def",
)


def version_files(toolkit: Path) -> list[Path]:
    return [
        *(ROOT / name for name in PROJECT_FILES),
        toolkit / "src" / "rt" / "recomp.h",
        *sorted((toolkit / "tools").glob("*.py")),
    ]


def game_version(toolkit: Path, extra: Path | None = None) -> str:
    digest = hashlib.sha256()
    if extra:
        digest.update(b"extra\0" + extra.read_bytes().replace(b"\r\n", b"\n") + b"\0")
    for path in version_files(toolkit):
        data = path.read_bytes().replace(b"\r\n", b"\n")
        digest.update(path.name.encode() + b"\0" + len(data).to_bytes(8, "big") + data)
    return digest.hexdigest()[:16]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolkit", type=Path, required=True)
    parser.add_argument("--files", action="store_true", help="print the files it covers")
    parser.add_argument("--also", type=Path, help="a list of extra functions")
    args = parser.parse_args()
    if args.files:
        print("\n".join(path.resolve().as_posix() for path in version_files(args.toolkit)))
    else:
        print(game_version(args.toolkit, args.also))
