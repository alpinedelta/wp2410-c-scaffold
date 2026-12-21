#!/usr/bin/env python3
"""Convert an SDCC Intel HEX (.ihx) file into a Brother WP-2450DS .APL binary.

Validates that:
  - All emitted bytes fall within the Brother .APL load window (0x5000..0xFFFF).
  - Bytes 0x5000..0x5007 match the Brother WP-2450DS .APL magic header.
"""

from __future__ import annotations

import sys

LOAD_ADDR = 0x5000
MAX_ADDR = 0xCFFF
EXPECTED_HEADER = bytes([0x81, 0xC1, 0x01, 0x01, 0x00, 0x00, ord("B"), ord("R")])


def parse_ihx(path: str) -> dict[int, int]:
    mem: dict[int, int] = {}
    upper = 0

    with open(path, "r", encoding="ascii") as f:
        for lineno, raw in enumerate(f, 1):
            line = raw.strip()
            if not line:
                continue
            if not line.startswith(":"):
                raise ValueError(f"{path}:{lineno}: missing ':' prefix")

            data = bytes.fromhex(line[1:])
            if len(data) < 5:
                raise ValueError(f"{path}:{lineno}: record too short")

            count = data[0]
            addr = (data[1] << 8) | data[2]
            rectype = data[3]
            payload = data[4 : 4 + count]
            checksum = data[4 + count]

            if len(payload) != count:
                raise ValueError(f"{path}:{lineno}: byte count mismatch")
            if (sum(data[: 4 + count]) + checksum) & 0xFF != 0:
                raise ValueError(f"{path}:{lineno}: checksum error")

            if rectype == 0x00:
                base = upper + addr
                for i, b in enumerate(payload):
                    mem[base + i] = b
            elif rectype == 0x01:
                break
            elif rectype == 0x02:
                upper = ((payload[0] << 8) | payload[1]) << 4
            elif rectype == 0x04:
                upper = ((payload[0] << 8) | payload[1]) << 16

    return mem


def main() -> int:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <input.ihx> <output.APL>", file=sys.stderr)
        return 2

    ihx_path, out_path = sys.argv[1], sys.argv[2]
    mem = parse_ihx(ihx_path)
    if not mem:
        print("Error: input .ihx contains no data", file=sys.stderr)
        return 1

    min_addr = min(mem)
    max_addr = max(mem)

    if min_addr < LOAD_ADDR or max_addr > MAX_ADDR:
        print(
            f"Error: emitted bytes span 0x{min_addr:04X}..0x{max_addr:04X}, "
            f"outside Brother .APL window 0x{LOAD_ADDR:04X}..0x{MAX_ADDR:04X}",
            file=sys.stderr,
        )
        return 1

    size = max_addr - LOAD_ADDR + 1
    out = bytearray(size)
    for addr, b in mem.items():
        out[addr - LOAD_ADDR] = b

    if bytes(out[:8]) != EXPECTED_HEADER:
        print(
            f"Error: header at 0x5000 is {bytes(out[:8]).hex(' ')}, "
            f"expected {EXPECTED_HEADER.hex(' ')}",
            file=sys.stderr,
        )
        return 1

    with open(out_path, "wb") as f:
        f.write(out)

    print(
        f"Wrote {out_path}: {size} bytes "
        f"(0x{LOAD_ADDR:04X}..0x{max_addr:04X}, {32768 - size} bytes free below 0xD000)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
