#!/usr/bin/env python3
"""Merges Intel HEX files into one, for example the bootloader and the application, so that a fresh
board can be flashed in a single step. Fails if the images overlap. The start address record is taken
from the first file that has one (put the bootloader first, the chip boots into it).

Usage: merge_hex.py --output merged.hex bootloader.hex app.hex

MIT License, Copyright (c) 2026 Vaclav Mach
"""

import argparse
import sys


def read_hex(path):
    data = {}
    start = None
    base = 0
    with open(path, "r", encoding="ascii") as f:
        for line_no, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            if not line.startswith(":"):
                sys.exit(f"{path}:{line_no}: not an Intel HEX record")
            raw = bytes.fromhex(line[1:])
            if len(raw) < 5 or len(raw) != raw[0] + 5:
                sys.exit(f"{path}:{line_no}: bad record length")
            if sum(raw) & 0xFF:
                sys.exit(f"{path}:{line_no}: bad checksum")
            count, addr, rtype, payload = raw[0], (raw[1] << 8) | raw[2], raw[3], raw[4:4 + raw[0]]
            if rtype == 0x00:
                for i, byte in enumerate(payload):
                    a = base + addr + i
                    if a in data:
                        sys.exit(f"{path}:{line_no}: address 0x{a:08X} defined twice")
                    data[a] = byte
            elif rtype == 0x01:
                break
            elif rtype == 0x02:
                base = int.from_bytes(payload, "big") << 4
            elif rtype == 0x04:
                base = int.from_bytes(payload, "big") << 16
            elif rtype in (0x03, 0x05):
                start = (rtype, payload)
            else:
                sys.exit(f"{path}:{line_no}: unknown record type 0x{rtype:02X}")
    return data, start


def record(rtype, addr, payload):
    raw = bytes([len(payload), (addr >> 8) & 0xFF, addr & 0xFF, rtype]) + payload
    return ":" + (raw + bytes([(-sum(raw)) & 0xFF])).hex().upper() + "\n"


def write_hex(path, data, start):
    lines = []
    upper = None
    addresses = sorted(data)
    i = 0
    while i < len(addresses):
        # A run of up to 16 consecutive bytes that doesn't cross a 64K boundary.
        first = addresses[i]
        chunk = bytearray([data[first]])
        i += 1
        while (i < len(addresses) and len(chunk) < 16 and addresses[i] == first + len(chunk)
               and (addresses[i] & 0xFFFF) != 0):
            chunk.append(data[addresses[i]])
            i += 1
        if first >> 16 != upper:
            upper = first >> 16
            lines.append(record(0x04, 0, upper.to_bytes(2, "big")))
        lines.append(record(0x00, first & 0xFFFF, bytes(chunk)))
    if start:
        lines.append(record(start[0], 0, start[1]))
    lines.append(record(0x01, 0, b""))
    with open(path, "w", encoding="ascii", newline="") as f:
        f.writelines(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--output", "-o", required=True, help="merged HEX file to write")
    parser.add_argument("inputs", nargs="+", help="HEX files to merge")
    args = parser.parse_args()

    merged = {}
    start = None
    for path in args.inputs:
        data, file_start = read_hex(path)
        overlap = merged.keys() & data.keys()
        if overlap:
            sys.exit(f"{path} overlaps the previous images at 0x{min(overlap):08X}")
        merged.update(data)
        if start is None:
            start = file_start

    write_hex(args.output, merged, start)


if __name__ == "__main__":
    main()
