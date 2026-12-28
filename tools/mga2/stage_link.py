"""Finish linking a stage module against the main program.

Stage modules refer to the main program through a second relocation table that the game applies
itself after loading a stage. The table is the .rlc entry of the stage's _zar archive. Code
generated without it expects addresses that are never in memory, so those functions would fail
their code check and run in the interpreter.
"""

import struct
import zlib

ARCHIVE = "_zar"
R_32, R_26, R_HI16, R_LO16 = 2, 4, 5, 6
TYPES = {R_32, R_26, R_HI16, R_LO16}
PT_LOAD = 1
SHT_PRX_RELOC = 0x700000A0


def _u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def _s16(value):
    value &= 0xFFFF
    return value - 0x10000 if value & 0x8000 else value


def load_segments(elf):
    """Return (file offset, address, file size) for each loaded segment."""
    if elf[:4] != b"\x7fELF":
        raise ValueError("stage linking needs a plaintext ELF module")
    table = _u32(elf, 28)
    entry_size, count = struct.unpack_from("<HH", elf, 42)
    segments = []
    for index in range(count):
        kind, offset, address, _, size = struct.unpack_from(
            "<5I", elf, table + index * entry_size
        )
        if kind == PT_LOAD:
            segments.append((offset, address, size))
    return segments


def _relocated_words(elf, segments):
    table = _u32(elf, 32)
    entry_size, count = struct.unpack_from("<HH", elf, 46)
    words = set()
    for index in range(count):
        header = table + index * entry_size
        if _u32(elf, header + 4) != SHT_PRX_RELOC:
            continue
        start, size = struct.unpack_from("<II", elf, header + 16)
        for position in range(start, start + size, 8):
            offset, info = struct.unpack_from("<II", elf, position)
            words.add(segments[(info >> 8) & 0xFF][0] + offset)
    return words


def read_link_table(archive):
    """Return the relocation table held in a stage's _zar archive."""
    try:
        data = zlib.decompress(archive[4:])
        position = 4
        for _ in range(_u32(data, 0)):
            end = data.index(b"\0", position)
            name = data[position:end]
            position = (end + 4) & ~3
            size = _u32(data, position)
            position = (position + 4 + 15) & ~15
            if name.endswith(b".rlc"):
                table = data[position:position + size]
                if len(table) != size or size % 8:
                    break
                return table
            position += size + 1
    except (ValueError, struct.error, zlib.error) as error:
        raise ValueError(f"invalid stage archive: {error}") from error
    raise ValueError("stage archive has no complete link table")


def link_stage(stage, table, main, main_base):
    """Return the stage module with its references to the main program's data filled in.

    Calls are left alone: generated code reads their targets from memory.
    """
    segments = load_segments(stage)
    targets = [main_base + address for _, address, _ in load_segments(main)]
    module_words = _relocated_words(stage, segments)
    records = []
    for position in range(0, len(table), 8):
        offset, kind, source, target = struct.unpack_from("<IBBB", table, position)
        if kind not in TYPES or source >= len(segments) or target >= len(targets):
            raise ValueError(f"unsupported stage relocation {kind} at {offset:#x}")
        if offset % 4 or offset + 4 > segments[source][2]:
            raise ValueError(f"stage relocation is out of range at {offset:#x}")
        word = segments[source][0] + offset
        if word in module_words:
            raise ValueError(f"stage word is relocated twice at {offset:#x}")
        records.append((word, kind, targets[target]))

    linked = bytearray(stage)
    for index, (word, kind, target) in enumerate(records):
        value = _u32(stage, word)
        if kind == R_32:
            value += target
        elif kind == R_LO16:
            value = value & 0xFFFF0000 | value + target & 0xFFFF
        elif kind == R_HI16:
            low = next((r[0] for r in records[index + 1:] if r[1] == R_LO16), None)
            if low is None:
                raise ValueError("stage relocation has no matching low half")
            address = ((value & 0xFFFF) << 16) + _s16(_u32(stage, low)) + target
            value = value & 0xFFFF0000 | (address - _s16(address)) >> 16 & 0xFFFF
        else:
            continue
        struct.pack_into("<I", linked, word, value & 0xFFFFFFFF)
    return bytes(linked)
