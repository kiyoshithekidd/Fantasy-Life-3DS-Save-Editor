#!/usr/bin/env python3
"""Inspect Fantasy Life (3DS) ExtData .fsd save slots and print verified fields.

Usage:
    python tools/fl_inspect.py <path_to_extdata_folder>
"""

import pathlib
import struct
import sys

from fl_verify_checksum import verify_file

EMPTY_NAME_MARKER = "未設定アバター"

# Known Life IDs (verified so far from real US+DLC dumps: 9=Paladin, 13=Cook, 17=Wizard)
LIFE_NAMES = {
    9: "Paladin",
    13: "Cook",
    17: "Wizard",
}

RANK_NAMES = {
    0: "Unstarted",
    1: "Fledgling",
    2: "Apprentice",
    3: "Adept",
    4: "Adept/Rank4",
    5: "Expert",
    6: "Master",
    7: "Hero",
    8: "Legend",
    9: "Demi-Creator",
    10: "Creator",
}


def read_utf16le_z(data: bytes, offset: int, max_chars: int = 16) -> str:
    raw = data[offset : offset + max_chars * 2]
    chars = []
    for i in range(0, len(raw), 2):
        code = struct.unpack_from("<H", raw, i)[0]
        if code == 0:
            break
        chars.append(chr(code))
    return "".join(chars)


def inspect_slot(path: pathlib.Path) -> None:
    ok, msg = verify_file(path)
    data = path.read_bytes()

    slot_magic = struct.unpack_from("<I", data, 0x10)[0]
    save_count = struct.unpack_from("<I", data, 0x18)[0]
    name = read_utf16le_z(data, 0x1FCAC, 12)
    occupied = (slot_magic == 0x3F00A170) and (name != EMPTY_NAME_MARKER)

    print(f"=== {path.name} ({'OK' if ok else 'BAD'}: {msg}) ===")
    if not occupied:
        print(f"  [EMPTY SLOT] (0x10=0x{slot_magic:08x})")
        return

    level = struct.unpack_from("<I", data, 0x1FCBC)[0]
    stat_pts = struct.unpack_from("<I", data, 0x1FCC0)[0]
    exp = struct.unpack_from("<I", data, 0x1FCC4)[0]
    bliss = struct.unpack_from("<I", data, 0x1FCC8)[0]
    dosh = struct.unpack_from("<I", data, 0x1FCCC)[0]
    play_sec = struct.unpack_from("<I", data, 0x1FCD0)[0]
    cur_life = struct.unpack_from("<I", data, 0x1FCD8)[0]
    max_hp, max_sp = struct.unpack_from("<2f", data, 0x1FCDC)
    pet1 = read_utf16le_z(data, 0x2FFEE, 12)
    pet2 = read_utf16le_z(data, 0x30000, 12)
    app_bytes = data[0x1FAB0:0x1FAC0].hex()

    life_label = LIFE_NAMES.get(cur_life, f"Life#{cur_life}")
    print(f"  Name      (0x1FCAC): {name!r}  (saves={save_count})")
    print(f"  CurLife   (0x1FCD8): {cur_life} ({life_label})")
    print(f"  Level     (0x1FCBC): {level}  (Points Remaining: {stat_pts})")
    print(f"  EXP       (0x1FCC4): {exp:,}")
    print(f"  Bliss     (0x1FCC8): {bliss:,}")
    print(f"  Dosh      (0x1FCCC): {dosh:,}")
    print(f"  PlayTime  (0x1FCD0): {play_sec // 3600:03d}:{(play_sec % 3600) // 60:02d}:{play_sec % 60:02d} ({play_sec}s)")
    print(f"  HP / SP   (0x1FCDC): {max_hp:.1f} / {max_sp:.1f}")
    print(f"  Pets      (0x2FFEE): {pet1!r}, {pet2!r}")
    print(f"  AppBytes  (0x1FAB0): {app_bytes}")

    # Life table: 0x1FC58 + life_id * 4 (u24 LE stars + u8 rank)
    started = []
    for lid in range(21):
        off = 0x1FC58 + lid * 4
        raw4 = struct.unpack_from("<I", data, off)[0]
        if raw4 != 0:
            stars = raw4 & 0xFFFFFF
            rank = (raw4 >> 24) & 0xFF
            lname = LIFE_NAMES.get(lid, f"Life#{lid}")
            started.append(f"{lname}(id={lid}, off=0x{off:05x}): {stars} stars, rank={rank}")
    print("  Lives     (0x1FC58):", "; ".join(started) if started else "(none with rank>0 yet)")


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: python tools/fl_inspect.py <extdata_folder>")
        return 2

    folder = pathlib.Path(sys.argv[1])
    for slot in range(3):
        p = folder / f"fl_ext{slot}.fsd"
        if p.exists():
            inspect_slot(p)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
