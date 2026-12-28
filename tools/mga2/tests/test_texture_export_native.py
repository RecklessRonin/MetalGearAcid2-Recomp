from __future__ import annotations

import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import unittest
import zlib


MASK = (1 << 64) - 1


def mix(value, other):
    value = ((value ^ other) * 0x9E3779B97F4A7C15) & MASK
    return value ^ value >> 29


def fnv64(data):
    value = 14695981039346656037
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & MASK
    return value


def padded(data, boundary):
    return data + bytes(-len(data) % boundary)


class Picture:
    """A picture of indices and a palette, stored as the PSP reads it."""

    def __init__(self, stride, stored, width_log, height_log, bits, seed, packed):
        random.seed(seed)
        self.stride, self.stored, self.bits, self.packed = stride, stored, bits, packed
        self.logs = width_log, height_log
        self.colors = [random.getrandbits(32) for _ in range(1 << bits)]
        used = len(self.colors) // 2
        self.pixels = [[random.randrange(used) for _ in range(stride)] for _ in range(stored)]
        row = stride * bits // 8
        self.data = bytearray(row * stored)
        for y in range(stored):
            for x in range(stride):
                column = x * bits // 8
                at = y // 8 * row * 8 + column // 16 * 128 + y % 8 * 16 + column % 16
                self.data[at] |= self.pixels[y][x] << (4 * (x & 1) if bits == 4 else 0)

    @property
    def hash(self):
        value = mix(
            1 << self.logs[0] | 1 << self.logs[1] + 16,
            self.stored << 32 | self.stride << 8 | (4 if self.bits == 4 else 5) << 1 | 1,
        )
        value = mix(value, fnv64(self.data))
        for index in sorted({pixel for row in self.pixels for pixel in row}):
            value = mix(value, self.colors[index] << 32 | index)
        return value

    @property
    def rgba(self):
        shown = min(self.stride, 1 << self.logs[0])
        return b"".join(
            struct.pack("<I", self.colors[pixel]) for row in self.pixels for pixel in row[:shown]
        )


def texture_pack(pictures):
    data = bytearray(32 + 16 * len(pictures))
    struct.pack_into("<8I", data, 0, 0, 12, len(pictures), 32, len(pictures), 0, 0, 0)
    for index, picture in enumerate(pictures):
        source = len(data)
        if picture.packed:
            stream = zlib.compress(bytes(picture.data))
            data += padded(struct.pack("<I", len(stream)) + stream, 16)
        else:
            data += picture.data
        palette = len(data)
        data += struct.pack(f"<{len(picture.colors)}I", *picture.colors)
        struct.pack_into(
            "<HHHHII", data, 32 + 16 * index, picture.stride | picture.logs[0] << 12,
            picture.stored | picture.logs[1] << 12, 4 if picture.bits == 4 else 5,
            2 if picture.packed else 0, source, palette,
        )
    return bytes(data)


def archive(files):
    data, records, names = b"", b"", b""
    for name, content in files.items():
        data = padded(data, 128) + content
        records += struct.pack("<II", 0, len(content))
        names += name.encode() + b"\0"
    data = padded(data, 4)
    return data + struct.pack("<I", len(files)) + records + names + struct.pack("<I", len(data))


def stage_file(files):
    data = struct.pack("<I", len(files))
    for name, content in files.items():
        data = padded(data + name.encode() + b"\0", 4) + struct.pack("<I", len(content))
        data = padded(data, 16) + content + b"\0"
    return struct.pack("<I", len(data)) + zlib.compress(data, 9)


def read_png(path):
    """The pixels of an 8-bit PNG, as RGBA."""
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    at, packed, header = 8, b"", None
    while at < len(data):
        length, kind = struct.unpack_from(">I4s", data, at)
        if kind == b"IHDR":
            header = struct.unpack_from(">IIBBBBB", data, at + 8)
        elif kind == b"IDAT":
            packed += data[at + 8:at + 8 + length]
        at += 12 + length
    width, height = header[:2]
    assert header[2:] == (8, 6, 0, 0, 0)
    raw, stride, before, out = zlib.decompress(packed), width * 4, bytes(width * 4), []
    for y in range(height):
        kind, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:][:stride])
        for x in range(stride):
            left = line[x - 4] if x >= 4 else 0
            above, corner = before[x], before[x - 4] if x >= 4 else 0
            guess = left + above - corner
            paeth = min((left, above, corner), key=lambda near: abs(guess - near))
            line[x] = line[x] + (0, left, above, (left + above) // 2, paeth)[kind] & 255
        before = bytes(line)
        out.append(before)
    return width, height, b"".join(out)


@unittest.skipUnless(os.environ.get("MGA2_TEXTURE_TEST_EXE"), "native test host not configured")
class TextureExportTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="mga2-texture-export-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)

    def host(self, *args, **more):
        return subprocess.run(
            [os.environ["MGA2_TEXTURE_TEST_EXE"], *map(str, args)],
            capture_output=True, text=True, check=False, **more,
        )

    def stage(self, name, files):
        folder = self.root / "disc" / name
        folder.mkdir(parents=True)
        (folder / "_zar").write_bytes(files if isinstance(files, bytes) else stage_file(files))

    def test_pictures_are_saved_once_under_their_packs(self):
        small = Picture(32, 16, 5, 4, 4, 1, True)
        tall = Picture(48, 24, 6, 5, 8, 2, False)
        other = Picture(16, 8, 4, 3, 8, 3, True)
        huge = Picture(16, 8, 4, 10, 8, 6, True)        # cannot be replaced: left out
        self.stage("st0100", {
            "scene.gcx": b"not pictures",
            "cache.qar": archive({"snake.txp": texture_pack([small, tall]), "x.mdl": b"abc"}),
        })
        self.stage("st0200", {
            "cache.qar": archive({
                "snake.txp": texture_pack([small, tall]), "door_01.txp": texture_pack([huge, other]),
            }),
        })
        out = self.root / "new" / "originals"
        result = self.host("export", self.root / "disc", out)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("3 pictures saved", result.stdout)
        expected = {
            f"snake/000_{small.hash:016x}.png": (32, 16, small.rgba),
            f"snake/001_{tall.hash:016x}.png": (48, 24, tall.rgba),
            f"door_01/001_{other.hash:016x}.png": (16, 8, other.rgba),
        }
        written = {path.relative_to(out).as_posix(): read_png(path) for path in out.rglob("*.png")}
        self.assertEqual(written.keys(), expected.keys())
        for name, picture in expected.items():
            self.assertTrue(written[name] == picture, name)
        self.assertFalse(list(out.rglob("*.part")))

    def test_files_already_there_are_kept(self):
        picture = Picture(16, 8, 4, 3, 8, 3, True)
        self.stage("a", {"c.qar": archive({"p.txp": texture_pack([picture])})})
        settings = dict(os.environ, SR_SETTINGS_DIR=str(self.root))
        kept = self.root / "mods" / "textures" / "originals" / "p"
        kept.mkdir(parents=True)
        kept /= f"000_{picture.hash:016x}.png"
        kept.write_bytes(b"mine")
        self.assertEqual(self.host("export", self.root / "disc", env=settings).returncode, 0)
        self.assertEqual(kept.read_bytes(), b"mine")
        kept.unlink()
        self.assertEqual(self.host("export", self.root / "disc", env=settings).returncode, 0)
        self.assertEqual(read_png(kept)[2], picture.rgba)

    def test_damaged_files_are_reported_and_the_rest_is_saved(self):
        good = Picture(16, 8, 4, 3, 8, 3, True)
        bad = bytearray(texture_pack([good, Picture(16, 8, 4, 3, 8, 4, True)]))
        struct.pack_into("<I", bad, 32 + 16 + 8, 0x7FFFFFF0)
        whole = stage_file({"c.qar": archive({"p.txp": bytes(bad)})})
        self.stage("a", whole)
        self.stage("b", whole[:-20])
        self.stage("c", {"c.qar": archive({"..\\up.txp": texture_pack([good])})})
        self.stage("d", {"c.qar": b"\xff" * 64})
        self.stage("e", struct.pack("<I", 0xFFFFFFFF) + b"x" * 40)
        out = self.root / "out"
        result = self.host("export", self.root / "disc", out)
        self.assertEqual(result.returncode, 1)
        self.assertIn("1 pictures saved", result.stdout)
        self.assertIn("5 could not be saved", result.stdout)
        self.assertEqual(len(list(self.root.rglob("*.png"))), 1)

    def test_inflate_agrees_with_zlib(self):
        random.seed(5)
        text = b"".join(random.choice((b"snake ", b"venus ", b"card ")) for _ in range(9000))
        noise = random.randbytes(70000)
        path = self.root / "stream"
        for data in (b"a", text, noise, text + noise + text, bytes(66000)):
            for level in (0, 1, 6, 9):
                for strategy in (zlib.Z_DEFAULT_STRATEGY, zlib.Z_FIXED, zlib.Z_HUFFMAN_ONLY):
                    packer = zlib.compressobj(level, zlib.DEFLATED, 15, 8, strategy)
                    stream = packer.compress(data) + packer.flush()
                    path.write_bytes(stream)
                    self.assertEqual(self.host("inflate", path, len(data)).returncode, 0)
                    self.assertEqual((self.root / "stream.out").read_bytes(), data)
            self.assertEqual(self.host("inflate", path, len(data) + 1).returncode, 1)
            self.assertEqual(self.host("inflate", path, len(data) - 1).returncode, 1)
            path.write_bytes(stream[:-1])
            self.assertEqual(self.host("inflate", path, len(data)).returncode, 1)
        stream = bytearray(zlib.compress(text))
        for _ in range(150):
            broken = bytearray(stream)
            broken[random.randrange(len(broken))] ^= 1 << random.randrange(8)
            path.write_bytes(broken)
            self.assertEqual(self.host("inflate", path, len(text)).returncode, 1)


if __name__ == "__main__":
    unittest.main()
