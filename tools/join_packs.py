#!/usr/bin/env python3
"""Joins sample packs into one file for the firmware's --pack: each starts on a 4 KiB boundary, where the module looks.
  join_packs.py out/piano.bin out/organ.bin -o out/packs.bin"""
import argparse, sys
from pathlib import Path
ap = argparse.ArgumentParser(); ap.add_argument("packs", nargs="+", type=Path); ap.add_argument("-o", "--out", type=Path, required=True)
a = ap.parse_args(); blob = b""
for p in a.packs:
    d = p.read_bytes()
    if d[:4] not in (b"PNO1", b"SMP2"): sys.exit(f"{p}: not a pack")
    blob += d + b"\xff" * (-len(d) % 4096)
a.out.write_bytes(blob); print(a.out, len(blob), "bytes from", len(a.packs), "packs")
