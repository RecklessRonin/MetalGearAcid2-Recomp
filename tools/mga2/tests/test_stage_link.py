from __future__ import annotations

from pathlib import Path
import struct
import sys
import unittest
import zlib


TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import stage_link


def elf(code: bytes, data: bytes, data_address: int, relocations=()) -> bytes:
    """A module with one code and one data segment, and its own relocation section."""
    code_offset = 0x74
    data_offset = code_offset + len(code)
    table = b"".join(struct.pack("<II", *record) for record in relocations)
    table_offset = data_offset + len(data)
    sections = table_offset + len(table)
    header = b"\x7fELF".ljust(24, b"\0") + struct.pack(
        "<IIIIHHHHHH", 0, 0x34, sections, 0, 0x34, 0x20, 2, 0x28, 1, 0
    )
    programs = struct.pack(
        "<8I", 1, code_offset, 0, 0, len(code), len(code), 5, 16
    ) + struct.pack(
        "<8I", 1, data_offset, data_address, 0, len(data), len(data), 6, 16
    )
    section = struct.pack(
        "<10I", 0, 0x700000A0, 0, 0, table_offset, len(table), 0, 0, 0, 8
    )
    return header + programs + code + data + table + section


def archive(entries: dict[bytes, bytes]) -> bytes:
    data = struct.pack("<I", len(entries))
    for name, payload in entries.items():
        data += name + b"\0"
        data += b"\0" * (-len(data) % 4) + struct.pack("<I", len(payload))
        data += b"\0" * (-len(data) % 16) + payload + b"\0"
    return struct.pack("<I", len(data)) + zlib.compress(data)


def record(offset: int, kind: int, source: int, target: int) -> bytes:
    return struct.pack("<IBBBB", offset, kind, source, target, 0)


MAIN = elf(b"\0" * 16, b"\0" * 16, 0x1DE280)
BASE = 0x08804000


class StageLinkTests(unittest.TestCase):
    def test_finds_the_link_table_after_other_entries(self) -> None:
        table = record(0, 4, 0, 0)
        packed = archive({b"data.cnf": b"x" * 61, b"a.qar": b"yy", b"st.rlc": table})
        self.assertEqual(stage_link.read_link_table(packed), table)

    def test_rejects_an_archive_without_a_complete_table(self) -> None:
        for packed in (
            b"",
            b"\0\0\0\0not compressed",
            archive({b"data.cnf": b"x"}),
            archive({b"st.rlc": b"short"}),
        ):
            with self.subTest(packed=packed), self.assertRaises(ValueError):
                stage_link.read_link_table(packed)

    def test_fills_in_addresses_in_the_main_program(self) -> None:
        # The tutorial stage's own words: a pair whose low half is negative, and a call.
        code = struct.pack("<4I", 0x3C03000B, 0xAC62E7F8, 0x0C061F9C, 0x24020001)
        stage = elf(code, struct.pack("<2I", 0x100, 7), 0x1000)
        table = (
            record(0, 5, 0, 1) + record(4, 6, 0, 1) + record(8, 4, 0, 0)
            + record(0, 2, 1, 0)
        )
        linked = stage_link.link_stage(stage, table, MAIN, BASE)
        self.assertEqual(
            struct.unpack_from("<6I", linked, 0x74),
            (0x3C0308A9, 0xAC620A78, 0x0C061F9C, 0x24020001, 0x08804100, 7),
        )
        self.assertEqual(len(linked), len(stage))

    def test_rejects_tables_that_do_not_fit_the_module(self) -> None:
        stage = elf(b"\0" * 16, b"\0" * 16, 0x1000, [(4, 0x0002)])
        for table in (
            record(0, 9, 0, 0),
            record(0, 2, 2, 0),
            record(0, 2, 0, 2),
            record(16, 2, 0, 0),
            record(2, 2, 0, 0),
            record(0, 5, 0, 1),
            record(4, 2, 0, 0),
        ):
            with self.subTest(table=table), self.assertRaises(ValueError):
                stage_link.link_stage(stage, table, MAIN, BASE)


if __name__ == "__main__":
    unittest.main()
