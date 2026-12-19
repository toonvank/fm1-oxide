#!/usr/bin/env python3
"""Boot an OXIDE package in fm1-live and exercise the panel across a full loop."""
import argparse
from array import array
import json
import os
from pathlib import Path
import subprocess
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
KEYS = ("1250:SCL,1400:SCL^,1600:SCL,1750:SCL^,2000:C4@102,2300:F3@102,2600:G4@102,"
        "3000:FX,3130:FX^,3200:EDIT,3300:EDIT^,3900:LFO,4050:LFO^,4400:C4^,4600:F3^,"
        "4800:G4^,5200:GLO,5400:e0:-10,5650:GLO^,7400:C4@98,7800:F3@95,8000:A3@80,8100:HOME")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("--piano-only", action="store_true")
    args = parser.parse_args()
    folder = ROOT / "out" / "emu" / args.firmware.stem
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, FM1_STRICT="1", FM1_BENCH_KEYS=KEYS,
               FM1_BENCH_PANEL="panel.ppm", FM1_BENCH_WAV="audio.raw",
               FM1_BENCH_JSON="stats.json", FM1_DUMPRAM="memory.bin")
    exe = ROOT / "vendor/fm1-emu/target/release/fm1-live"
    subprocess.run([exe, "--fwsc", args.firmware.resolve(), "--bench", "9600"],
                   cwd=folder, env=env, check=True, timeout=300)
    stats = json.loads((folder / "stats.json").read_text())
    memory = (folder / "memory.bin").read_bytes()
    marker = b"piano found" if args.piano_only else b"piano and organ found"
    if b"oxide: ready, " + marker not in memory:
        raise SystemExit("Required bank missing from boot log")
    if b"USB TO A   GLO + PLAY: A/B" not in memory or b"ARP: STOP ALL" not in memory:
        raise SystemExit("Holding HOME did not show OXIDE's USB instructions")
    if stats["starvedHalves"] or stats["audioFrames"] < 380000:
        raise SystemExit(f"Audio did not run cleanly: {stats}")
    audio = array("h", (folder / "audio.raw").read_bytes())
    # No panel notes until 2 s. Require music from AUTO as well as a live chord.
    if min(max(map(abs, audio[2*a:2*b])) for a, b in [(44100, 59535), (88200, 176400)]) < 512:
        raise SystemExit("Missing AUTO or live audio")
    with Image.open(folder / "panel.ppm") as panel:
        panel.save(folder / "panel.png")
    print(f"PASS  {args.firmware}  {stats['audioFrames']} frames, no missed buffers. {folder / 'panel.png'}")


if __name__ == "__main__":
    main()
