from __future__ import annotations

import hashlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[3]
PLAYER = ROOT / "tools" / "mga2" / "player"
sys.path[:0] = [str(PLAYER), str(PLAYER.parent)]

import build_game  # noqa: E402
import game_version  # noqa: E402
import make_msi  # noqa: E402
import package  # noqa: E402

HEADER = """
extern uint8_t *g_mem;
extern uint8_t g_scratchpad[0x4000];
extern int g_sr_gpu_vram_read_watch;
extern int g_sr_gpu_vram_write_watch;
extern void sr_oor(uint32_t a, uint32_t v, int store);
extern int     sr_sched_on;
extern int32_t sr_timeslice;
"""


def make_toolkit(folder: Path, header: str = HEADER) -> Path:
    (folder / "src" / "rt").mkdir(parents=True)
    (folder / "tools").mkdir()
    (folder / "src" / "rt" / "recomp.h").write_text(header, encoding="utf-8")
    (folder / "tools" / "codegen.py").write_text("pass\n", encoding="utf-8")
    return folder


class PlayerInstallTests(unittest.TestCase):
    def setUp(self) -> None:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        output = mock.patch("sys.stdout", new_callable=io.StringIO)
        self.output = output.start()
        self.addCleanup(output.stop)

    def test_header_imports_only_the_runtime_variables(self) -> None:
        toolkit = make_toolkit(self.folder / "toolkit")
        build_game.write_headers(toolkit, self.folder / "include")
        text = (self.folder / "include" / "recomp.h").read_text(encoding="utf-8")
        self.assertEqual(text.count("__declspec(dllimport)"), len(build_game.IMPORTED_DATA))
        self.assertIn("__declspec(dllimport) extern uint8_t *g_mem;", text)
        self.assertIn("\nextern void sr_oor(", text)

    def test_header_that_changed_is_refused(self) -> None:
        toolkit = make_toolkit(self.folder / "toolkit", HEADER.replace("g_mem", "g_memory"))
        with self.assertRaises(ValueError):
            build_game.write_headers(toolkit, self.folder / "include")

    def test_every_imported_variable_is_exported(self) -> None:
        exports = (PLAYER / "runtime_exports.def").read_text(encoding="utf-8")
        data = {line.split()[0] for line in exports.splitlines() if line.endswith(" DATA")}
        self.assertEqual(data, set(build_game.IMPORTED_DATA))

    def test_functions_with_a_replacement_are_exported(self) -> None:
        exports = (PLAYER / "runtime_exports.def").read_text(encoding="utf-8").split()
        library = (PLAYER / "game_library.c").read_text(encoding="utf-8")
        for address in build_game.WRAPPED:
            self.assertIn(f"f_{address}", exports)
            self.assertIn(f"X({address})", library)

    def test_version_follows_the_generator_but_not_line_ends(self) -> None:
        toolkit = make_toolkit(self.folder / "toolkit")
        first = game_version.game_version(toolkit)
        source = toolkit / "tools" / "codegen.py"
        source.write_bytes(b"pass\r\n")
        self.assertEqual(game_version.game_version(toolkit), first)
        source.write_bytes(b"other\n")
        self.assertNotEqual(game_version.game_version(toolkit), first)

    def unpack(self, source: Path, wanted: bytes = b"12345") -> Path:
        disc = {"iso_size": len(wanted), "iso_sha1": hashlib.sha1(wanted).hexdigest()}
        work = self.folder / "work"
        work.mkdir(exist_ok=True)
        progress = build_game.Progress()
        progress.step()
        try:
            return build_game.disc_image(source, self.folder, work, disc, progress)
        finally:
            self.assertEqual(list(work.iterdir()), [])

    def zip_disc(self, data: bytes) -> Path:
        source = self.folder / "game.zip"
        with zipfile.ZipFile(source, "w") as archive:
            archive.writestr("inner/../Disc.ISO", data)
        return source

    def test_zip_with_one_disc_is_unpacked_into_the_game_folder(self) -> None:
        source = self.zip_disc(b"12345")
        disc = self.unpack(source)
        self.assertEqual(disc, self.folder / build_game.DISC_NAME)
        self.assertEqual(disc.read_bytes(), b"12345")
        self.assertEqual(self.unpack(source), disc)     # not unpacked twice
        for other in (b"123456", b"54321"):
            with self.assertRaises(build_game.DiscError):
                self.unpack(source, other)
        self.assertEqual(disc.read_bytes(), b"12345")

    def test_a_damaged_zip_says_what_to_do(self) -> None:
        source = self.folder / "game.zip"
        data = bytes(range(256)) * 64
        for method in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED, zipfile.ZIP_LZMA):
            with zipfile.ZipFile(source, "w", method) as archive:
                archive.writestr("Disc.iso", data)
            whole = source.read_bytes()
            start = 30 + len("Disc.iso")
            changed = whole[:start] + b"\xff" * 12 + whole[start + 12:]
            unknown = bytearray(whole)
            for signature, offset in ((b"PK\x03\x04", 8), (b"PK\x01\x02", 10)):
                struct.pack_into("<H", unknown, whole.rindex(signature) + offset, 97)
            for there in (False, True):                     # with the right disc in place too
                disc = self.folder / build_game.DISC_NAME
                disc.unlink(missing_ok=True)
                if there:
                    disc.write_bytes(data)
                for broken, says in ((b"", "Copy or make"), (whole[:-40], "Copy or make"),
                                     (changed, "Copy or make"), (unknown, "Unpack it first")):
                    source.write_bytes(broken)
                    with self.subTest(method=method, there=there, size=len(broken)):
                        with self.assertRaisesRegex(build_game.DiscError, says):
                            self.unpack(source, data)
                        self.assertEqual(disc.exists(), there)

    def test_the_chosen_disc_is_checked_when_the_right_one_is_there(self) -> None:
        self.unpack(self.zip_disc(b"12345"))
        for other in (b"54321", b"123456"):
            with self.assertRaises(build_game.DiscError):
                self.unpack(self.zip_disc(other))
        disc = self.folder / "game.cso"
        for data, right in ((b"12345", True), (b"54321", False), (b"123456", False)):
            image = mock.Mock(size=len(data))
            image.iter_blocks.return_value = iter([data[:3], data[3:]])
            disc.write_bytes(b"CISO")
            with mock.patch.object(build_game.discimage, "open_compressed", return_value=image), \
                    mock.patch.object(build_game.discimage, "image_kind", return_value="cso"):
                if right:
                    self.assertEqual(self.unpack(disc), self.folder / build_game.DISC_NAME)
                else:
                    with self.assertRaises(build_game.DiscError):
                        self.unpack(disc)
            image.close.assert_called_once()

    def test_a_refused_disc_leaves_no_build_folder(self) -> None:
        wrong = self.folder / "wrong.iso"
        wrong.write_bytes(b"wrong")
        toolkit = make_toolkit(self.folder / "toolkit")
        work = self.folder / "build" / "work"
        args = ["--install", str(self.folder / "game"), "--work", str(work), "--toolkit",
                str(toolkit), "--compiler", "none", "--runtime", "none"]
        with mock.patch.object(build_game.shutil, "disk_usage", return_value=mock.Mock(free=1 << 40)):
            self.assertEqual(build_game.main([str(wrong), *args]), 1)
            self.assertFalse(work.exists())
            work.mkdir()                                    # someone else's, though empty
            self.assertEqual(build_game.main([str(wrong), *args]), 1)
            self.assertTrue(work.exists())
            work.rmdir()
            work.mkdir()
            (work / "part").write_bytes(b"x")
            self.assertEqual(build_game.main([str(wrong), *args]), 1)
            self.assertTrue((work / "part").exists())

    def test_a_file_of_the_player_is_never_replaced(self) -> None:
        mine = self.folder / build_game.DISC_NAME
        mine.write_bytes(b"other")
        disc = self.unpack(self.zip_disc(b"12345"))
        self.assertNotEqual(disc, mine)
        self.assertEqual((disc.read_bytes(), mine.read_bytes()), (b"12345", b"other"))
        broken = self.folder / "broken.cso"
        broken.write_bytes(b"CISO" + b"\0" * 40)
        with self.assertRaises(build_game.DiscError):
            self.unpack(broken, b"abcde")
        self.assertEqual(mine.read_bytes(), b"other")

    def test_only_checked_tools_are_packed(self) -> None:
        llvm, python = self.folder / "llvm", self.folder / "python"
        (llvm / "bin").mkdir(parents=True)
        python.mkdir()
        for path in (llvm / "bin" / "clang.exe", llvm / "bin" / "lld-link.exe", python / "python.exe"):
            path.write_bytes(path.name.encode())
        texts = {"llvm.txt": "Apache License", "sdl.txt": "This software is provided 'as-is'"}
        for name, text in texts.items():
            (self.folder / name).write_text(text, encoding="utf-8")
        (python / "LICENSE.txt").write_text("PYTHON SOFTWARE FOUNDATION LICENSE", encoding="utf-8")
        args = mock.Mock(llvm=llvm, python=python, llvm_license=self.folder / "llvm.txt",
                         sdl_license=self.folder / "sdl.txt", test=False)
        pinned = self.folder / "pinned.txt"
        pinned.write_text("# none\n", encoding="utf-8")
        with self.assertRaises(SystemExit) as refused:
            package.check_tools(args, pinned)
        lines = str(refused.exception).split("\n")[1:]
        self.assertEqual(len(lines), 4)
        pinned.write_text("\n".join(lines), encoding="utf-8")
        package.check_tools(args, pinned)
        (llvm / "bin" / "clang.exe").write_bytes(b"changed")
        with self.assertRaises(SystemExit):
            package.check_tools(args, pinned)

    def test_parts_of_another_version_are_forgotten(self) -> None:
        part = self.folder / "objects" / "part.obj"
        for version, kept in (("1", False), ("1", True), ("2", False)):
            part.parent.mkdir(exist_ok=True)
            part.write_bytes(b"x")
            build_game.same_state(self.folder, {"version": version})
            self.assertEqual(part.exists(), kept)

    def test_update_keeps_a_library_of_the_same_version(self) -> None:
        self.assertFalse(build_game.already_built(self.folder, "abc"))
        (self.folder / "mga2_image.bin").write_bytes(b"image")
        (self.folder / build_game.LIBRARY).write_bytes(b"xx\0abc\0yy")
        self.assertTrue(build_game.already_built(self.folder, "abc"))
        self.assertFalse(build_game.already_built(self.folder, "abd"))

    def test_update_without_new_code_only_replaces_the_runtime(self) -> None:
        toolkit = make_toolkit(self.folder / "toolkit")
        game, runtime = self.folder / "game", self.folder / "runtime"
        game.mkdir()
        runtime.mkdir()
        disc = self.folder / "disc.iso"
        disc.write_bytes(b"12345")
        library = b"old\0" + game_version.game_version(toolkit).encode() + b"\0"
        for name, data in ((build_game.LIBRARY, library), ("mga2_image.bin", b"image"),
                           ("mga2.exe", b"old"), ("graphics.ini", b"mine")):
            (game / name).write_bytes(data)
        (runtime / "mga2.exe").write_bytes(b"new")
        settings = {"disc": {"iso_size": 5, "iso_sha1": hashlib.sha1(b"12345").hexdigest()}}
        with mock.patch.object(build_game.tomllib, "load", return_value=settings):
            code = build_game.main([
                str(disc), "--install", str(game), "--work", str(self.folder / "work"),
                "--toolkit", str(toolkit), "--compiler", "none", "--runtime", str(runtime),
            ])
        self.assertEqual(code, 0, self.output.getvalue())
        self.assertEqual((game / "mga2.exe").read_bytes(), b"new")
        self.assertEqual((game / "graphics.ini").read_bytes(), b"mine")
        self.assertEqual((game / build_game.LIBRARY).read_bytes(), library)
        self.assertEqual((game / "iso-path.txt").read_text("utf-8").strip(), str(disc.resolve()))

    def test_wrong_disc_is_explained(self) -> None:
        disc = self.folder / "other.iso"
        disc.write_bytes(b"0" * 100)
        toolkit = make_toolkit(self.folder / "toolkit")
        code = build_game.main([
            str(disc), "--install", str(self.folder / "game"), "--work", str(self.folder / "work"),
            "--toolkit", str(toolkit), "--compiler", "none", "--runtime", "none",
        ])
        self.assertEqual(code, 1)
        self.assertIn("@error This is not the disc", self.output.getvalue())
        self.assertFalse((self.folder / "game" / "mga2.exe").exists())

    def test_launcher_lines(self) -> None:
        self.addCleanup(setattr, build_game.Launcher, "on", False)
        code = build_game.main([
            str(self.folder / "none.iso"), "--install", str(self.folder / "game"),
            "--work", str(self.folder / "work"), "--launcher",
            "--toolkit", str(make_toolkit(self.folder / "toolkit")),
            "--compiler", "none", "--runtime", "none",
        ])
        self.assertEqual(code, 1)
        lines = self.output.getvalue().splitlines()
        self.assertEqual(lines[0], "progress 0.0000 Checking your disc image")
        self.assertTrue(lines[-1].startswith("wrong-input game This file is not there"), lines)
        self.assertNotIn("@", self.output.getvalue())

    def test_launcher_file_names_what_the_package_holds(self) -> None:
        about = json.loads(package.launcher_file())
        self.assertEqual(about["prepare"]["program"], [package.ASSISTANT])
        self.assertIn("internal_resolution", [item["id"] for item in about["settings"]])
        self.assertEqual(about["config"][0]["file"], [{"path": "{install}/graphics.ini"}])
        for left in ("play.bat", "{data}", "--show-setup", "Visual Studio"):
            self.assertNotIn(left, json.dumps(about))
        runtime = self.folder / "kit" / "runtime"
        runtime.mkdir(parents=True)
        (runtime / "mga2.exe").write_bytes(b"x")
        assistant = self.folder / "setup.exe"
        assistant.write_bytes(b"y")
        package.launcher_zip(assistant, self.folder / "kit", self.folder / "out.zip")
        with zipfile.ZipFile(self.folder / "out.zip") as archive:
            self.assertEqual(set(archive.namelist()), {
                "recomplauncher.json", *about["prepare"]["program"], *about["start"]["program"],
            })

    @unittest.skipUnless(sys.platform == "win32", "Windows Installer")
    def test_msi_holds_the_files_and_nothing_built(self) -> None:
        import msilib

        files = {}
        for name in ("mga2.exe", "assets/vfpu/a.dat", package.ASSISTANT):
            files[name] = self.folder / name.replace("/", "_")
            files[name].write_bytes(name.encode())
        output = self.folder / "game.msi"
        make_msi.make_msi(output, files, "1.2.3", package.ASSISTANT)
        db = msilib.OpenDatabase(str(output), msilib.MSIDBOPEN_READONLY)
        self.addCleanup(db.Close)

        def rows(query, count):
            view = db.OpenView(query)
            view.Execute(None)
            found = []
            while record := view.Fetch():
                found.append(tuple(record.GetString(i + 1) for i in range(count)))
            view.Close()
            return found

        names = {name.split("|")[1] for name, in rows("SELECT FileName FROM File", 1)}
        self.assertEqual(names, {"mga2.exe", "a.dat", package.ASSISTANT})
        self.assertFalse(names & set(make_msi.BUILT))
        self.assertEqual(len(rows("SELECT Component FROM Component", 1)), 3)
        # An installed pack of the same version is replaced, and a newer one is only noticed.
        found = {row[2]: row[:2] + row[3:] for row in rows(
            "SELECT VersionMin, VersionMax, ActionProperty, Attributes FROM Upgrade", 4)}
        self.assertEqual(found, {"OLDER": ("", "1.2.3", "512"), "NEWER": ("1.2.3", "", "2")})
        removed = {(folder, name.split("|")[1]) for folder, name in
                   rows("SELECT DirProperty, FileName FROM RemoveFile", 2)}
        self.assertEqual(removed, {("INSTALLDIR", name) for name in make_msi.BUILT}
                         | {("DesktopFolder", "Metal Gear Acid 2.lnk")})
        self.assertIn("iso-check.txt", make_msi.BUILT)
        with self.assertRaises(ValueError):
            make_msi.make_msi(output, files, "1.2", package.ASSISTANT)

    def test_msi_components_keep_their_codes(self) -> None:
        self.assertEqual(make_msi.component_code("mga2.exe"), make_msi.component_code("MGA2.exe"))
        self.assertNotEqual(make_msi.component_code("a"), make_msi.component_code("b"))

    def test_progress_never_leaves_its_step(self) -> None:
        progress = build_game.Progress()
        for _ in build_game.STEPS:
            progress.step()
            progress.at(7)
        values = [
            float(line.split()[1]) for line in self.output.getvalue().splitlines()
            if line.startswith("@progress")
        ]
        self.assertEqual(values, sorted(values))
        self.assertAlmostEqual(values[-1], 1)

    def test_kit_refuses_game_files(self) -> None:
        (self.folder / "runtime").mkdir()
        (self.folder / "runtime" / "mga2.exe").write_bytes(b"x")
        package.check(self.folder)
        for name in ("mga2_image.bin", "mga2_game.dll", "mga2_recomp_000.c", "game.iso"):
            path = self.folder / "runtime" / name
            path.write_bytes(b"x")
            with self.assertRaises(SystemExit, msg=name):
                package.check(self.folder)
            path.unlink()

    def test_kit_refuses_a_runtime_without_its_exports(self) -> None:
        exports = (PLAYER / "runtime_exports.def").read_text(encoding="utf-8").splitlines()
        names = [line.split()[0] for line in exports if line.startswith("    ")]
        program = self.folder / "mga2.exe"
        program.write_bytes(b"\0" + "\0".join(names).encode() + b"\0")
        package.check_exports(program)
        program.write_bytes(program.read_bytes() + b"\xe9\xfb\xff\xff\xff")
        with self.assertRaises(SystemExit):
            package.check_exports(program)
        program.write_bytes(b"\0" + "\0".join(names[1:]).encode() + b"\0")
        with self.assertRaises(SystemExit):
            package.check_exports(program)

    def test_pack_keeps_names_and_contents(self) -> None:
        (self.folder / "a").mkdir()
        (self.folder / "a" / "b.txt").write_bytes(b"hello")
        data = package.pack(self.folder)
        self.assertEqual(struct.unpack_from("<IQ", data), (7, 5))
        self.assertEqual(data[12:], b"a\\b.txthello")


if __name__ == "__main__":
    unittest.main()
