#!/usr/bin/env python3
"""Build the game's code from the player's own disc and finish the installation.

The install assistant runs this with the Python, compiler and runtime it brought along. Nothing
else is needed on the PC. Lines that start with "@" are for its window:
    @step N TOTAL TEXT      a new step
    @progress FRACTION      how far the whole build is, from 0 to 1
    @error TEXT             what went wrong, in words for the player; tabs are line breaks
    @done                   the game is ready to play
Everything else is detail for the log. With --launcher the lines are the ones game launchers
such as Quiver read instead: "progress FRACTION TEXT" and "wrong-input game REASON". Finished parts are kept in the work folder until the
game is installed, so a build that was stopped carries on where it was.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import contextlib
import ctypes
import hashlib
import json
import lzma
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
import threading
import time
import tomllib
import zipfile
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE), str(HERE.parent)]

import discimage  # noqa: E402
from compile_settings import COMPILE_FLAGS, IMPORTED_DATA  # noqa: E402
from game_version import game_version  # noqa: E402
from wrap_functions import WRAPPED, extra_functions, wrap_generated  # noqa: E402

LIBRARY = "mga2_game.dll"
# Only in the kit of a build that has more in it (package.py --extra-functions).
EXTRA = HERE.parent / "extra_functions.inc"
EXTRA_FUNCTIONS = EXTRA if EXTRA.is_file() else None
DISC_NAME = "Metal Gear Acid 2 (USA).iso"
WORK_BYTES = 2_500_000_000
STEPS = (       # text, and its share of the whole time
    ("Checking your disc image", 0.02),
    ("Reading the game's code from the disc", 0.01),
    ("Translating the game's code for your PC", 0.22),
    ("Building the game", 0.73),
    ("Putting everything in place", 0.02),
)


class BuildError(Exception):
    """A problem worded for the player."""


class DiscError(BuildError):
    """The disc image is not one the game can be built from."""


class Launcher:
    """Whether a game launcher started the build, and the step it is at."""
    on = False
    step = ""


def say(text):
    if Launcher.on and text.startswith("@"):
        kind, _, rest = text.partition(" ")
        if kind == "@step":
            Launcher.step = rest.split(" ", 2)[2]
            return
        if kind == "@done":
            return
        text = f"progress {rest} {Launcher.step}" if kind == "@progress" else rest.replace("\t", "\n")
    print(text, flush=True)


class Progress:
    def __init__(self):
        self.index = -1

    def step(self):
        self.index += 1
        say(f"@step {self.index + 1} {len(STEPS)} {STEPS[self.index][0]}")
        self.at(0)

    def at(self, fraction):
        before = sum(share for _, share in STEPS[: self.index])
        say(f"@progress {before + STEPS[self.index][1] * min(1, max(0, fraction)):.4f}")


def run(command, what, *, cwd=None, env=None, progress=None, expected_seconds=0):
    """Run a tool; while it works, move the progress bar by the time it usually takes."""
    done = threading.Event()

    def creep():
        start = time.monotonic()
        while not done.wait(1):
            passed = (time.monotonic() - start) / expected_seconds
            progress.at(passed / (passed + 0.35) if passed < 1 else 1 - 0.26 / passed)

    if progress and expected_seconds:
        threading.Thread(target=creep, daemon=True).start()
    try:
        result = subprocess.run(
            [os.fspath(part) for part in command], cwd=cwd, env=env, text=True,
            encoding="utf-8", errors="replace", stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
        )
    finally:
        done.set()
    if result.stdout.strip():
        say(result.stdout.rstrip())
    if result.returncode:
        raise BuildError(f"{what} did not work.")
    return result


# ---- the disc ----

def sha1_with_progress(path, progress, share=1.0):
    digest = hashlib.sha1()
    size = path.stat().st_size
    done = 0
    with path.open("rb") as stream:
        while block := stream.read(8 << 20):
            digest.update(block)
            done += len(block)
            progress.at(share * done / size)
    return digest.hexdigest()


def right_disc(path, disc, progress):
    return (path.stat().st_size == disc["iso_size"]
            and sha1_with_progress(path, progress) == disc["iso_sha1"])


def place_disc(install, disc, progress):
    """Where an ISO of ours goes: (path, whether the right one is there already). A file that is
    there and is something else belongs to the player and is left alone."""
    path, number = install / DISC_NAME, 1
    while path.exists():
        if path.is_file() and right_disc(path, disc, progress):
            return path, True
        number += 1
        path = install / DISC_NAME.replace(".iso", f" {number}.iso")
    return path, False


def disc_image(source, install, work, disc, progress):
    """The checked ISO to play from. ZIP, CSO and CHD files are unpacked into the game's folder.
    Nothing is put there before it is known to be the right disc, and no file is replaced."""
    if not source.is_file():
        raise DiscError(f"This file is not there any more:\n{source}")
    zipped = source.suffix.lower() == ".zip"
    if not zipped and discimage.image_kind(source) == "iso":
        if not right_disc(source, disc, progress):
            raise DiscError(wrong_disc())
        return source
    destination, there = place_disc(install, disc, progress)
    if there:
        check_packed_disc(source, zipped, disc)
        say(f"already unpacked: {destination.name}")
        return destination
    unpacked = work / "unpacked.iso"
    try:
        if zipped:
            unzip_disc(source, unpacked, disc["iso_size"])
        else:
            say(f"converting {source.name}")
            try:
                discimage.convert_to_iso(source, unpacked, None)
            except discimage.DiscImageError as error:
                raise DiscError(f"The disc image could not be read: {error}") from error
        if not right_disc(unpacked, disc, progress):
            raise DiscError(wrong_disc())
        shutil.move(unpacked, destination)
    finally:
        unpacked.unlink(missing_ok=True)
    return destination


def check_packed_disc(source, zipped, disc):
    """The file that was chosen is the right disc too, even if there is no need to unpack it."""
    say(f"checking {source.name}")
    digest = hashlib.sha1()
    if zipped:
        with open_zip(source) as archive:
            with archive.open(disc_in_zip(archive, disc["iso_size"])) as packed:
                while block := packed.read(8 << 20):
                    digest.update(block)
    else:
        try:
            image = discimage.open_compressed(source)
            try:
                if image.size != disc["iso_size"]:
                    raise DiscError(wrong_disc())
                for block in image.iter_blocks():
                    digest.update(block)
            finally:
                image.close()
        except discimage.DiscImageError as error:
            raise DiscError(f"The disc image could not be read: {error}") from error
    if digest.hexdigest() != disc["iso_sha1"]:
        raise DiscError(wrong_disc())


@contextlib.contextmanager
def open_zip(source):
    """The ZIP file to read from. One that cannot be read is refused with what to do about it."""
    try:
        with zipfile.ZipFile(source) as archive:
            yield archive
    except (zipfile.BadZipFile, zlib.error, lzma.LZMAError, EOFError) as error:
        say(f"{source.name}: {error}")
        raise DiscError(
            "This ZIP file is damaged or incomplete, so the game can't be read from it.\n"
            "Copy or make the ZIP file again, or choose the ISO file itself."
        ) from error
    except NotImplementedError as error:
        say(f"{source.name}: {error}")
        raise DiscError(
            "This ZIP file is packed in a way that can't be read here.\n"
            "Unpack it first, then choose the ISO file."
        ) from error


def disc_in_zip(archive, expected_size):
    images = [
        entry for entry in archive.infolist()
        if PurePosixPath(entry.filename.replace("\\", "/")).suffix.lower() == ".iso"
    ]
    if len(images) != 1:
        raise DiscError("The ZIP file must hold exactly one ISO file.")
    if images[0].flag_bits & 1:
        raise DiscError("The ZIP file has a password. Unpack it first, then choose the ISO.")
    if images[0].file_size != expected_size:
        raise DiscError(wrong_disc())
    return images[0]


def unzip_disc(source, unpacked, expected_size):
    with open_zip(source) as archive:
        image = disc_in_zip(archive, expected_size)
        say(f"unpacking {image.filename}")
        with archive.open(image) as packed, unpacked.open("wb") as output:
            shutil.copyfileobj(packed, output, 8 << 20)


def wrong_disc():
    return (
        "This is not the disc this version supports. It needs an untouched copy of the USA "
        "version of Metal Gear Acid 2 (ULUS-10077, version 1.00)."
    )


# ---- the compiler ----

def write_headers(toolkit, folder):
    """The runtime's header, with the variables that live in mga2.exe marked as imported."""
    text = (toolkit / "src" / "rt" / "recomp.h").read_text(encoding="utf-8")
    for name in IMPORTED_DATA:
        text, count = re.subn(
            rf"^extern ([^;()]*\b{name}\b[^;()]*;)", r"__declspec(dllimport) extern \1",
            text, flags=re.M,
        )
        if count != 1:
            raise ValueError(f"{name} is not declared once in recomp.h")
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "recomp.h").write_text(text, encoding="utf-8")


def worker_count():
    """One compiler for each processor, if there is about 1 GB of free memory for each."""
    class Memory(ctypes.Structure):
        _fields_ = [("length", ctypes.c_uint32), ("load", ctypes.c_uint32)] + [
            (name, ctypes.c_uint64) for name in
            ("total", "free", "total_page", "free_page", "total_virtual", "free_virtual", "x")
        ]
    memory = Memory()
    memory.length = ctypes.sizeof(memory)
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(memory))
    return max(1, min(os.cpu_count() or 2, 60, memory.free // 1_000_000_000))


def compile_game(compiler, toolkit, gen, work, version, program, jobs, progress):
    headers = work / "include"
    write_headers(toolkit, headers)
    objects = work / "objects"
    objects.mkdir(exist_ok=True)
    common = [
        compiler / "bin" / "clang.exe", *COMPILE_FLAGS, "-I", headers, "-I", HERE / "include",
        "-I", gen, "-I", HERE.parent,
    ]
    names = (gen / "mga2_generated_sources.txt").read_text(encoding="utf-8").split()
    # Hand-written versions of a few functions, in mga2.exe or here, call the game's.
    wrapped = dict(wrap_generated(gen, work / "wrapped", HERE.parent / "wide_scene.c",
                                  EXTRA_FUNCTIONS))
    sources = [(wrapped.get(gen / name, gen / name), []) for name in names]
    sources += [
        (HERE.parent / "stage_code.c", []),
        (HERE.parent / "module_policy.c", []),
        (HERE.parent / "wide_scene.c", []),
        (HERE / "game_module.c", [f'-DMGA2_GAME_VERSION="{version}"']),
    ]
    # The largest first, so that no long one is left for the end.
    sources.sort(key=lambda item: -item[0].stat().st_size)
    sources.sort(key=lambda item: item[0].name != "mga2_sound_recomp_004.c")
    total = sum(path.stat().st_size for path, _ in sources)
    stop = threading.Event()

    def build(path, extra):
        if stop.is_set():
            return path, None
        target = objects / (path.stem + ".obj")
        if not target.is_file():
            partial = target.with_suffix(".partial")
            result = subprocess.run(
                [os.fspath(part) for part in [*common, *extra, path, "-o", partial]],
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                text=True, encoding="utf-8", errors="replace",
            )
            if result.returncode:
                stop.set()
                return path, result.stdout or f"exit code {result.returncode:#x}"
            os.replace(partial, target)
        return path, None

    done, failure = 0, None
    say(f"compiling {len(sources)} files, {jobs} at a time")
    with ThreadPoolExecutor(jobs) as pool:
        for future in as_completed([pool.submit(build, *source) for source in sources]):
            path, error = future.result()
            if error and not failure:
                failure = (path, error)
            done += path.stat().st_size
            if not failure:
                progress.at(0.97 * done / total)
    if failure:
        say(f"{failure[0].name}: {failure[1][:4000]}")
        raise BuildError("The game's code could not be built.")

    linker = compiler / "bin" / "lld-link.exe"
    exports = (HERE / "runtime_exports.def").read_text(encoding="utf-8")
    exports = re.sub(r" = \w+", "", exports).replace("mga2.exe", program)
    replaced, called = extra_functions(EXTRA_FUNCTIONS)
    exports += "".join(f"    f_{address}\n" for address in replaced)
    (work / "runtime.def").write_text(exports, encoding="utf-8")
    run([linker, "/lib", "/machine:x64", f"/def:{work / 'runtime.def'}",
         f"/out:{work / 'mga2_runtime.lib'}"], "Preparing the last step")
    response = work / "link.txt"
    response.write_text(
        "\n".join(f'"objects\\{path.stem}.obj"' for path, _ in sources) + "\n",
        encoding="utf-8",
    )
    run([linker, "/dll", "/nologo", "/nodefaultlib", "/machine:x64", "/opt:ref", "/opt:icf",
         "/entry:_DllMainCRTStartup", "/export:sr_register_all",
         "/export:sr_mga2_register_module_policy",
         *(f"/export:f_{address}_game" for address in [*WRAPPED, *replaced]),
         *(f"/export:f_{address}" for address in called), "/noimplib", f"/out:{LIBRARY}",
         "@link.txt", "mga2_runtime.lib"], "Joining the game's code", cwd=work)
    return work / LIBRARY


# ---- the installation ----

def already_built(install, version):
    """An update that leaves the game's code alone keeps the library the player has."""
    library = install / LIBRARY
    return (
        (install / "mga2_image.bin").is_file() and library.is_file()
        and version.encode() + b"\0" in library.read_bytes()
    )


def same_state(work, state):
    """Forget parts left by another version; keep those of a build that was stopped."""
    marker = work / "state.json"
    try:
        if json.loads(marker.read_text(encoding="utf-8")) == state:
            return
    except (OSError, ValueError):
        pass
    for name in ("disc", "gen", "wrapped", "objects", "include"):
        shutil.rmtree(work / name, ignore_errors=True)
    marker.write_text(json.dumps(state), encoding="utf-8")


def put(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    partial = destination.with_name(destination.name + ".new")
    shutil.copyfile(source, partial)
    os.replace(partial, destination)


def build(args):
    with (ROOT / "config" / "mga2.toml").open("rb") as stream:
        disc = tomllib.load(stream)["disc"]
    install, work = args.install.resolve(), args.work.resolve()
    install.mkdir(parents=True, exist_ok=True)
    ours = not work.exists()
    work.mkdir(parents=True, exist_ok=True)
    progress = Progress()
    version = game_version(args.toolkit, EXTRA_FUNCTIONS)

    progress.step()
    source = args.disc_image.resolve()
    built = already_built(install, version)
    if not built and shutil.disk_usage(work).free < WORK_BYTES and not (work / "objects").is_dir():
        raise BuildError("There is not enough free space. Building the game needs 2.5 GB; "
                         "most of it is freed again at the end.")
    try:
        iso = disc_image(source, install, work, disc, progress)
    except Exception:
        if ours and not any(work.iterdir()):
            work.rmdir()
        raise
    if args.copy_disc and iso.parent != install:
        destination, there = place_disc(install, disc, progress)
        if not there:
            say(f"copying {iso.name}")
            partial = work / "copied.iso"
            shutil.copyfile(iso, partial)
            shutil.move(partial, destination)
        iso = destination
    if built:
        say("the game's code has not changed: keeping it")
        progress.index = len(STEPS) - 2
        finish(args, install, work, iso, progress)
        return
    same_state(work, {"version": version})

    env = dict(os.environ, PYTHONUTF8="1", PSP_RECOMP_CODEGEN_CACHE=str(work / "cache"))
    env.pop("PSP_RECOMP_FUNCTION_CATALOG", None)
    progress.step()
    gen = work / "gen"
    if not (gen / "mga2_generated_sources.txt").is_file():
        run([sys.executable, HERE.parent / "extract.py", iso, "--out", work / "disc"],
            "Reading the disc", env=env)
    progress.step()
    if not (gen / "mga2_generated_sources.txt").is_file():
        run([sys.executable, HERE.parent / "gen.py", "--toolkit", args.toolkit,
             "--allow-unsupported-toolkit", "--disc", work / "disc", "--out", gen],
            "Translating the game's code", env=env, progress=progress, expected_seconds=240)
    progress.step()
    library = compile_game(
        args.compiler, args.toolkit, gen, work, version, args.program,
        args.jobs or worker_count(), progress)

    finish(args, install, work, iso, progress, gen / "mga2_image.bin", library)


def finish(args, install, work, iso, progress, image=None, library=None):
    progress.step()
    for path in sorted(args.runtime.rglob("*")):
        if path.is_file():
            put(path, install / path.relative_to(args.runtime))
    if library:
        put(image, install / "mga2_image.bin")
        put(library, install / LIBRARY)
    (install / "memstick").mkdir(exist_ok=True)
    (install / "iso-path.txt").write_text(f"{iso}\n", encoding="utf-8")
    if not args.keep_work:
        shutil.rmtree(work, ignore_errors=True)
    progress.at(1)
    say("@done")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc_image", type=Path)
    parser.add_argument("--install", type=Path, required=True, help="the game's folder")
    parser.add_argument("--work", type=Path, required=True, help="folder for the build")
    parser.add_argument("--toolkit", type=Path, required=True)
    parser.add_argument("--compiler", type=Path, required=True)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=0)
    parser.add_argument("--copy-disc", action="store_true",
                        help="copy the disc image into the game's folder")
    parser.add_argument("--keep-work", action="store_true")
    parser.add_argument("--program", default="mga2.exe",
                        help="the name of the program that loads the library, for tests")
    parser.add_argument("--launcher", action="store_true",
                        help="report to a game launcher instead of the install assistant's window")
    args = parser.parse_args(argv)
    Launcher.on = args.launcher
    try:
        build(args)
        return 0
    except BuildError as error:
        if Launcher.on and isinstance(error, DiscError):
            say("wrong-input game " + str(error).replace("\n", " "))
            return 1
        say("@error " + str(error).replace("\n", "\t"))
    except PermissionError as error:
        say(f"@error Windows did not allow writing here:\t{error.filename}\t"
            "Close the game if it is running, or choose another folder.")
    except (OSError, ValueError, KeyError) as error:
        say(f"@error Something went wrong: {error}".replace("\n", " "))
    return 1


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    raise SystemExit(main(sys.argv[1:]))
