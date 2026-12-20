#!/usr/bin/env python3
"""Verify Fantasy Life (3DS) ExtData .fsd header and IEEE CRC-32 checksums.

Usage:
    python tools/fl_verify_checksum.py <path_to_extdata_folder_or_fsd_file>
"""

import pathlib
import struct
import sys
import zlib

EXPECTED_FILE_SIZE = 0x3B400  # 242,688 bytes
EXPECTED_PAYLOAD_LEN = 0x3B3F0  # 242,672 bytes
CRC_START_OFFSET = 0x0D


def compute_fsd_crc32(data: bytes, payload_len: int = EXPECTED_PAYLOAD_LEN) -> int:
    """Compute the standard IEEE CRC-32 stored at offset 0x00..0x03."""
    return zlib.crc32(data[CRC_START_OFFSET : CRC_START_OFFSET + payload_len]) & 0xFFFFFFFF


def verify_file(path: pathlib.Path) -> tuple[bool, str]:
    data = path.read_bytes()
    if len(data) != EXPECTED_FILE_SIZE:
        return False, f"unexpected size {len(data)} (expected {EXPECTED_FILE_SIZE})"

    crc_stored, len1, len2, pad = struct.unpack("<4I", data[:16])
    if len1 != EXPECTED_PAYLOAD_LEN or len2 != EXPECTED_PAYLOAD_LEN:
        return False, f"unexpected header lengths len1=0x{len1:x} len2=0x{len2:x}"

    crc_calc = compute_fsd_crc32(data, len1)
    if crc_calc != crc_stored:
        return False, f"CRC mismatch stored=0x{crc_stored:08x} calc=0x{crc_calc:08x}"

    return True, f"OK crc32=0x{crc_stored:08x} len=0x{len1:05x}"


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: python tools/fl_verify_checksum.py <folder_or_file>")
        return 2

    target = pathlib.Path(sys.argv[1])
    files = sorted(target.glob("*.fsd")) if target.is_dir() else [target]
    if not files:
        print(f"No .fsd files found in {target}")
        return 2

    all_ok = True
    for f in files:
        ok, msg = verify_file(f)
        status = "PASS" if ok else "FAIL"
        print(f"[{status}] {f.name:14s} {msg}")
        if not ok:
            all_ok = False

    # Also check mirror pairs if all 6 files exist in a directory
    if target.is_dir():
        for slot in range(3):
            main_f = target / f"fl_ext{slot}.fsd"
            bak_f = target / f"_fl_ext{slot}.fsd"
            if main_f.exists() and bak_f.exists():
                same = main_f.read_bytes() == bak_f.read_bytes()
                status = "PASS" if same else "WARN"
                print(f"[{status}] mirror slot {slot}: fl_ext{slot}.fsd == _fl_ext{slot}.fsd -> {same}")

    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
