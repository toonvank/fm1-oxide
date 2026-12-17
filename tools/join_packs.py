#!/usr/bin/env python3
"""Check OXIDE banks, join on page boundaries and optionally emit the chip layout."""
import argparse
from pathlib import Path
import struct


def read_bank(path, magic):
    data = path.read_bytes()
    if magic == b"PNO1" and data[:4] == b"PNO2":
        magic = b"PNO2"
    if len(data) < 8 or data[:4] != magic:
        raise ValueError(f"{path}: expected {magic.decode()} bank")
    count, = struct.unpack_from("<I", data, 4)
    stride = 12 if magic == b"PNO1" else 20
    start = 8 + count * stride
    if not 1 <= count <= 12 or start > len(data):
        raise ValueError(f"{path}: invalid zone table")
    roots = set()
    for i in range(count):
        entry = 8 + i * stride
        root, size, offset = struct.unpack_from("<B3xII", data, entry)
        if root > 127 or root in roots or size < 256 or offset < start or offset + size > len(data):
            raise ValueError(f"{path}: invalid note or data range in zone {i}")
        roots.add(root)
        if magic == b"PNO2":
            loop, decay = struct.unpack_from("<II", data, entry + 12)
            if (size | loop) % 64 or loop >= size or not 1 <= decay <= 100 or offset + size // 64 * 67 > len(data):
                raise ValueError(f"{path}: invalid PNO2 blocks in zone {i}")
        if magic == b"SMP2":
            a, b = struct.unpack_from("<II", data, entry + 12)
            if not a + 64 <= b <= size:
                raise ValueError(f"{path}: invalid loop in zone {i}")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("piano", type=Path)
    parser.add_argument("organ", nargs="?", type=Path)
    parser.add_argument("-o", "--out", type=Path, required=True)
    parser.add_argument("--header", type=Path)
    args = parser.parse_args()
    try:
        piano = read_bank(args.piano, b"PNO1")
        organ = read_bank(args.organ, b"SMP2") if args.organ else b""
    except (OSError, ValueError) as error:
        parser.error(str(error))
    first = piano + b"\xff" * (-len(piano) % 4096)
    blob = first + organ
    args.out.write_bytes(blob)
    if args.header:
        args.header.write_text(f"#define OX_PIANO_BYTES {len(piano)}u\n"
                               f"#define OX_ORGAN_OFFSET {len(first)}u\n"
                               f"#define OX_ORGAN_BYTES {len(organ)}u\n")
    print(f"{args.out}  {len(blob)} bytes")


if __name__ == "__main__":
    main()
