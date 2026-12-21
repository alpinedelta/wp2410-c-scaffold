#!/usr/bin/env python3
"""Create a standard 720kB MS-DOS FAT12 floppy image containing a .APL file.

Uses the exact 720kB DD floppy geometry expected by the Brother WP-2450DS:
  512 bytes/sector, 2 sectors/cluster (1024 B), 1 reserved sector,
  2 FATs (3 sectors each), 112 root dir entries, 1440 total sectors,
  media descriptor 0xF9, 9 sectors/track, 2 heads.
"""

from __future__ import annotations

import os
import struct
import sys

BYTES_PER_SECTOR = 512
SECTORS_PER_CLUSTER = 2
CLUSTER_SIZE = BYTES_PER_SECTOR * SECTORS_PER_CLUSTER  # 1024
RESERVED_SECTORS = 1
NUM_FATS = 2
ROOT_ENTRIES = 112
TOTAL_SECTORS = 1440
MEDIA_BYTE = 0xF9
SECTORS_PER_FAT = 3
SECTORS_PER_TRACK = 9
NUM_HEADS = 2

FAT1_OFFSET = RESERVED_SECTORS * BYTES_PER_SECTOR                     # 0x0200
FAT2_OFFSET = FAT1_OFFSET + SECTORS_PER_FAT * BYTES_PER_SECTOR        # 0x0800
ROOT_OFFSET = FAT2_OFFSET + SECTORS_PER_FAT * BYTES_PER_SECTOR        # 0x0E00
ROOT_SECTORS = (ROOT_ENTRIES * 32) // BYTES_PER_SECTOR                # 7
DATA_OFFSET = ROOT_OFFSET + ROOT_SECTORS * BYTES_PER_SECTOR           # 0x1C00
IMAGE_SIZE = TOTAL_SECTORS * BYTES_PER_SECTOR                         # 737280


def format_83_name(filename: str) -> bytes:
    base = os.path.basename(filename).upper()
    if "." in base:
        stem, ext = base.split(".", 1)
    else:
        stem, ext = base, ""
    if not stem or len(stem) > 8 or len(ext) > 3:
        raise ValueError(f"Filename '{base}' is not a valid 8.3 DOS name")
    return (stem.ljust(8) + ext.ljust(3)).encode("ascii")


def set_fat12_entry(fat: bytearray, cluster: int, value: int) -> None:
    off = (cluster * 3) // 2
    if cluster % 2 == 0:
        fat[off] = value & 0xFF
        fat[off + 1] = (fat[off + 1] & 0xF0) | ((value >> 8) & 0x0F)
    else:
        fat[off] = (fat[off] & 0x0F) | ((value << 4) & 0xF0)
        fat[off + 1] = (value >> 4) & 0xFF


def build_image(apl_path: str, out_path: str, dos_name: str | None = None) -> None:
    with open(apl_path, "rb") as f:
        payload = f.read()

    if not payload:
        raise ValueError("Input .APL file is empty")

    name83 = format_83_name(dos_name or apl_path)
    num_clusters = (len(payload) + CLUSTER_SIZE - 1) // CLUSTER_SIZE
    max_data_clusters = (IMAGE_SIZE - DATA_OFFSET) // CLUSTER_SIZE
    if num_clusters > max_data_clusters:
        raise ValueError("File exceeds 720kB floppy capacity")

    img = bytearray(IMAGE_SIZE)

    # Boot sector / BPB (matches standard 720kB DOS + cpmish wp2450/fat.z80)
    img[0:3] = bytes([0xEB, 0xFE, 0x90])
    img[3:11] = b"WP2410  "
    struct.pack_into(
        "<HBHBHHBHHHII",
        img,
        0x0B,
        BYTES_PER_SECTOR,
        SECTORS_PER_CLUSTER,
        RESERVED_SECTORS,
        NUM_FATS,
        ROOT_ENTRIES,
        TOTAL_SECTORS,
        MEDIA_BYTE,
        SECTORS_PER_FAT,
        SECTORS_PER_TRACK,
        NUM_HEADS,
        0,  # hidden sectors
        0,  # large total sectors
    )
    img[0x1FE:0x200] = bytes([0x55, 0xAA])

    # Build FAT12 table
    fat = bytearray(SECTORS_PER_FAT * BYTES_PER_SECTOR)
    fat[0:3] = bytes([MEDIA_BYTE, 0xFF, 0xFF])
    for i in range(num_clusters):
        cluster = 2 + i
        nxt = 0xFFF if (i == num_clusters - 1) else (cluster + 1)
        set_fat12_entry(fat, cluster, nxt)

    img[FAT1_OFFSET : FAT1_OFFSET + len(fat)] = fat
    img[FAT2_OFFSET : FAT2_OFFSET + len(fat)] = fat

    # Root directory entry (32 bytes)
    entry = bytearray(32)
    entry[0:11] = name83
    entry[11] = 0x20  # Archive attribute
    struct.pack_into("<H", entry, 26, 2)             # first cluster = 2
    struct.pack_into("<I", entry, 28, len(payload))  # exact file size
    img[ROOT_OFFSET : ROOT_OFFSET + 32] = entry

    # File data starting at cluster 2 (0x1C00)
    img[DATA_OFFSET : DATA_OFFSET + len(payload)] = payload

    with open(out_path, "wb") as f:
        f.write(img)

    print(
        f"Wrote {out_path} ({IMAGE_SIZE} bytes): "
        f"{name83[0:8].decode().strip()}.{name83[8:11].decode().strip()} "
        f"({len(payload)} bytes, {num_clusters} cluster(s))"
    )


def main() -> int:
    if len(sys.argv) not in (3, 4):
        print(
            f"Usage: {sys.argv[0]} <input.APL> <output.img> [DOSNAME.APL]",
            file=sys.stderr,
        )
        return 2

    dos_name = sys.argv[3] if len(sys.argv) == 4 else None
    build_image(sys.argv[1], sys.argv[2], dos_name)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
