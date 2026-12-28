#!/usr/bin/env python3
"""Make the install assistant's single file from its parts.

    python tools/mga2/player/package.py --llvm DIR --python DIR --out MetalGearAcid2-Setup.exe

--llvm is an unpacked LLVM release and --python an unpacked embeddable Python. The programs come
from a build with -DMGA2_PLAYER_RUNTIME=ON. No file from the game is used or included; the check
at the end refuses anything that looks like one.
"""

import argparse
import hashlib
import json
import lzma
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE), str(HERE.parent)]

from check_release_contents import protected_path  # noqa: E402
from game_version import game_version  # noqa: E402
from make_msi import make_msi  # noqa: E402

MAGIC = b"MGAGA2K2"
ASSISTANT = "Install Metal Gear Acid 2.exe"      # player_main.c starts it by this name
NOT_SHIPPED = "font"        # in the toolkit: fonts of unknown origin that this game does not use
# The headers of the compiler that the game's code uses, directly or through each other.
CLANG_HEADERS = ("stdint.h", "stddef.h", "limits.h", "float.h", "stdarg.h", "__std*.h")
PROJECT_FILES = ("config/mga2.toml", "LICENSE")
OUR_BINARIES = {
    "runtime/mga2.exe", "runtime/SDL3.dll", "compiler/bin/clang.exe", "compiler/bin/lld-link.exe",
}


def copy(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination)


def copy_tree(source, destination):
    files = [path for path in source.rglob("*") if path.is_file()]
    if not files:
        raise SystemExit(f"nothing in {source}")
    for path in files:
        if "__pycache__" not in path.parts:
            copy(path, destination / path.relative_to(source))


def source_archive(repository, destination, without=None):
    """The complete source of the programs, as the GPL asks for."""
    destination.parent.mkdir(parents=True, exist_ok=True)
    changed = subprocess.run(
        ["git", "-C", repository, "status", "--porcelain"], capture_output=True, text=True,
        check=True,
    ).stdout
    subprocess.run(
        ["git", "-C", repository, "archive", "--format=tar.gz", "-o", destination, "HEAD",
         *(["--", ".", f":(exclude){without}"] if without else [])],
        check=True,
    )
    return not changed.strip()


def check_tools(args, pinned=HERE / "pinned_tools.txt"):
    """The tools come from elsewhere: only the very files that were checked may go in."""
    listed = {
        line.strip() for line in pinned.read_text(encoding="utf-8").splitlines()
        if line.strip() and not line.startswith("#")
    }
    files = {f"llvm/bin/{name}": args.llvm / "bin" / name for name in ("clang.exe", "lld-link.exe")}
    files.update((f"python/{path.relative_to(args.python).as_posix()}", path)
                 for path in args.python.rglob("*")
                 if path.is_file() and "__pycache__" not in path.parts)
    missing = [
        line for name, path in sorted(files.items())
        if (line := f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {name}") not in listed
    ]
    problems = ["not in pinned_tools.txt:\n" + "\n".join(missing)] if missing else []
    for path, words in ((args.llvm_license, "Apache License"),
                        (args.sdl_license, "This software is provided 'as-is'"),
                        (args.python / "LICENSE.txt", "PYTHON SOFTWARE FOUNDATION LICENSE")):
        if words not in path.read_text(encoding="utf-8", errors="replace"):
            problems.append(f"{path.name} is not the licence it should be")
    if problems and not args.test:
        raise SystemExit("\n".join(problems))
    if problems:
        print("WARNING: for tests only:", len(missing), "tools not pinned;", *problems[bool(missing):])


def collect(args, kit):
    check_tools(args)
    build = args.build
    for name in ("mga2.exe", "SDL3.dll"):
        copy(build / name, kit / "runtime" / name)
    copy_tree(build / "assets", kit / "runtime" / "assets")

    for name in ("clang.exe", "lld-link.exe"):
        copy(args.llvm / "bin" / name, kit / "compiler" / "bin" / name)
    versions = sorted((args.llvm / "lib" / "clang").iterdir())
    if len(versions) != 1:
        raise SystemExit("expected one version under lib/clang")
    headers = Path("lib") / "clang" / versions[0].name / "include"
    for pattern in CLANG_HEADERS:
        for path in sorted((args.llvm / headers).glob(pattern)):
            copy(path, kit / "compiler" / headers / path.name)

    copy_tree(args.python, kit / "python")
    # The same search path on every PC, whatever Python the player may have of their own.
    paths = [path.name for path in args.python.glob("python*._pth")]
    if len(paths) != 1:
        raise SystemExit("--python is not an embeddable Python")
    archive = paths[0].replace("._pth", ".zip")
    (kit / "python" / paths[0]).write_text(
        f"{archive}\n.\n../project/tools/mga2/player\n../project/tools/mga2\n"
        "../toolkit/tools\n", encoding="ascii")

    for name in PROJECT_FILES:
        copy(ROOT / name, kit / "project" / name)
    scripts = HERE.parent
    for pattern in ("*.py", "stage_code.*", "stage_modules.inc", "module_policy.c",
                    "wide_scene.c", "ultrawide.h"):
        for path in scripts.glob(pattern):
            copy(path, kit / "project" / "tools" / "mga2" / path.name)
    for name in ("build_game.py", "compile_settings.py", "game_version.py", "game_module.c", "runtime_exports.def"):
        copy(HERE / name, kit / "project" / "tools" / "mga2" / "player" / name)
    copy_tree(HERE / "include", kit / "project" / "tools" / "mga2" / "player" / "include")

    if args.extra_functions:
        copy(args.extra_functions, kit / "project" / "tools" / "mga2" / "extra_functions.inc")

    for path in (args.toolkit / "tools").glob("*.py"):
        copy(path, kit / "toolkit" / "tools" / path.name)
    copy(args.toolkit / "src" / "rt" / "recomp.h", kit / "toolkit" / "src" / "rt" / "recomp.h")
    copy_tree(args.toolkit / "assets" / "functions", kit / "toolkit" / "assets" / "functions")

    # These stay with the installed game.
    licenses = kit / "runtime" / "licenses"
    copy(ROOT / "LICENSE", licenses / "LICENSE.txt")
    copy(args.toolkit / "CREDITS.md", licenses / "CREDITS.md")
    copy(HERE / "THIRD_PARTY.md", licenses / "THIRD_PARTY.md")
    copy(args.python / "LICENSE.txt", licenses / "PYTHON.txt")
    copy(args.llvm_license, licenses / "LLVM.txt")
    copy(args.sdl_license, licenses / "SDL3.txt")
    copy(HERE / "licenses" / "LLVM-PARTS.txt", licenses / "LLVM-PARTS.txt")
    parts = args.toolkit / "third_party"
    copy(parts / "ppsspp_savedata" / "COPYING.GPLv3", licenses / "GPL-3.0.txt")
    copy(parts / "at3_standalone" / "COPYING.LGPLv2.1", licenses / "LGPL-2.1.txt")
    copy(parts / "smaa" / "LICENSE.txt", licenses / "SMAA.txt")
    clean = source_archive(ROOT, licenses / "source" / "MetalGearAcid2-Recomp.tar.gz")
    clean &= source_archive(args.toolkit, licenses / "source" / "psp-recomp.tar.gz",
                            NOT_SHIPPED)
    if not clean:
        message = "there are uncommitted changes, so the included source is not complete"
        if not args.test:
            raise SystemExit(message)
        print("WARNING:", message)
    version = game_version(args.toolkit, args.extra_functions)
    if version != game_version(kit / "toolkit", args.extra_functions):
        raise SystemExit("the kit would build another version than this one")
    if version.encode() not in (build / "mga2.exe").read_bytes():
        raise SystemExit("mga2.exe is from another version; build it again")
    check_exports(build / "mga2.exe")


def check_exports(program):
    """The game library finds the runtime by these names."""
    names = [
        line.split()[0] for line in
        (HERE / "runtime_exports.def").read_text(encoding="utf-8").splitlines()
        if line.startswith("    ")
    ]
    data = program.read_bytes()
    lost = [name for name in names if b"\0" + name.encode() + b"\0" not in data]
    if lost:
        raise SystemExit(f"{program.name} does not export {', '.join(lost)}")
    if b"\xe9\xfb\xff\xff\xff" in data:
        raise SystemExit(f"{program.name} has a function that only jumps to itself")


def check(kit):
    for path in kit.rglob("*"):
        name = path.relative_to(kit).as_posix()
        if path.is_file() and not name.startswith("python/") and name not in OUR_BINARIES:
            inner = name.split("/", 1)[1]
            if protected_path(inner):
                raise SystemExit(f"this must not be in a release: {name}")


def pack(kit):
    parts = []
    for path in sorted(kit.rglob("*")):
        if path.is_file():
            name = path.relative_to(kit).as_posix().replace("/", "\\").encode("utf-8")
            data = path.read_bytes()
            parts += [struct.pack("<IQ", len(name), len(data)), name, data]
    return b"".join(parts)


def compress(data):
    """Raw LZMA1, as unlzma.c reads it."""
    return lzma.compress(data, format=lzma.FORMAT_RAW, filters=[{
        "id": lzma.FILTER_LZMA1, "preset": 9, "dict_size": 1 << 28, "lc": 3, "lp": 0, "pb": 2,
    }])


def project_version():
    text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    return re.search(r"^project\(\w+ VERSION (\d+\.\d+\.\d+)", text, re.M).group(1)


def version_name():
    """What players see, such as 0.2.0-beta."""
    text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    name = re.search(r'^set\(MGA2_VERSION_NAME "\$\{PROJECT_VERSION\}([^"]*)"\)', text, re.M).group(1)
    return project_version() + name


def runtime_and_assistant(assistant, kit):
    files = {
        path.relative_to(kit / "runtime").as_posix(): path
        for path in (kit / "runtime").rglob("*") if path.is_file()
    }
    return {**files, ASSISTANT: assistant}


def launcher_file():
    """The project's recomplauncher.json, for a release that brings all it needs. The settings stay
    the same; the game keeps its files beside itself, as it does without a launcher."""
    text = (ROOT / "recomplauncher.json").read_text(encoding="utf-8")
    about = json.loads(text.replace("{data}/", "{install}/"))
    about["inputs"][0]["label"] = (
        "Your disc image (.iso, .cso or .chd) of the USA release, ULUS-10077 v1.00. Keep an .iso "
        "where it is: the game reads it while you play. Setting up builds the game on your PC, "
        "which takes 5 to 30 minutes the first time and needs nothing else installed."
    )
    about["prepare"] = {
        "program": [ASSISTANT],
        "args": ["--prepare", "{input:game}", "{install}"],
        "label": "Building the game from your disc",
        "done": [f"{{install}}/{name}" for name in
                 ("mga2_game.dll", "mga2_image.bin", "iso-path.txt")],
    }
    about["start"] = {"program": ["mga2.exe"], "args": ["--play"]}
    about["folders"] = {"saves": about["folders"]["saves"]}
    # Arguments, exit codes, logs and looks of play.bat, which is not in this release.
    about["settings"] = [item for item in about["settings"] if item.get("in") != "args"]
    for name in ("exit_codes", "looks", "actions"):
        about.pop(name, None)
    return json.dumps(about, indent=2) + "\n"


def launcher_zip(assistant, kit, output):
    """For game launchers: the runtime unpacked, and the assistant to build the rest."""
    partial = output.with_name(output.name + ".partial")
    with zipfile.ZipFile(partial, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, path in sorted(runtime_and_assistant(assistant, kit).items()):
            archive.write(path, name, zipfile.ZIP_STORED if path == assistant else None)
        archive.writestr("recomplauncher.json", launcher_file())
    os.replace(partial, output)
    print(f"{output}: {output.stat().st_size / 1e6:.1f} MB")


def main():
    if sys.argv[1:] == ["--print-version"]:
        print(version_name())
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "out" / "build" / "clang-cl")
    parser.add_argument("--toolkit", type=Path, default=ROOT.parent / "psp-recomp")
    parser.add_argument("--llvm", type=Path, required=True)
    parser.add_argument("--llvm-license", type=Path, required=True)
    parser.add_argument("--python", type=Path, required=True)
    parser.add_argument("--sdl-license", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--launcher-zip", type=Path, help="also make the ZIP for game launchers")
    parser.add_argument("--msi", type=Path, help="also make the MSI")
    parser.add_argument("--version", default=project_version(), help="the MSI's version")
    parser.add_argument("--extra-functions", type=Path,
                        help="the list of a build that replaces more of the game's functions")
    parser.add_argument("--test", action="store_true", help="allow uncommitted changes")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mga2-kit-", dir=args.out.resolve().parent) as folder:
        kit = Path(folder)
        collect(args, kit)
        check(kit)
        for part in sorted(kit.iterdir()):
            size = sum(path.stat().st_size for path in part.rglob("*") if path.is_file())
            print(f"  {part.name:10} {size / 1e6:7.1f} MB")
        data = pack(kit)
        packed = compress(data)
        partial = args.out.with_name(args.out.name + ".partial")
        with partial.open("wb") as stream:
            stream.write((args.build / "mga2_setup.exe").read_bytes())
            stream.write(packed)
            stream.write(struct.pack("<QQQ", len(packed), len(data), zlib.crc32(data)) + MAGIC)
        os.replace(partial, args.out)
        print(f"{args.out}: {args.out.stat().st_size / 1e6:.1f} MB")
        if args.launcher_zip:
            launcher_zip(args.out, kit, args.launcher_zip)
        if args.msi:
            make_msi(args.msi, runtime_and_assistant(args.out, kit), args.version, ASSISTANT,
                     version_name())
            print(f"{args.msi}: {args.msi.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
