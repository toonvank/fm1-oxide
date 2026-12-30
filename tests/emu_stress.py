#!/usr/bin/env python3
"""Play both tapes hard in the strict fm1-live emulator and count missed audio blocks.

v1.4 dropped blocks when held chords on A met new chords on B. Needs a built
package and vendor/fm1-emu; not part of run_all.sh, which has no toolchain."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def tap(at, *names, hold=110):
    """Press names in order and let go in reverse: tap(t, "GLO", "PLAY") is GLO + PLAY."""
    down = [f"{at + 60 * i}:{n}" for i, n in enumerate(names)]
    end = at + 60 * len(names) + hold
    return down + [f"{end + 40 * i}:{n}^" for i, n in enumerate(reversed(names))]


def chords(at, notes, gap=200, hold=150, velocity=105):
    return [s for i, n in enumerate(notes) for s in
            (f"{at + gap * i}:{n}@{velocity}", f"{at + gap * i + hold}:{n}^")]


SEVENTHS = tap(1350, "SCL") + tap(1600, "SCL")
A = ["C4", "D4", "F4", "G4", "A4", "C5", "D5"]
B = ["C4", "F4", "G4", "A4", "B4", "D4", "E4"]


PIANO, STRINGS, CHOIR = 0, 6, 7                 # clicks of PRESETS; A starts on PIANO, B on CHOIR


def both_tapes(sound=PIANO, setup=(), gap=200, pedal=True):
    keys = [f"1050:e6:{sound}"] if sound else []
    keys += (tap(1100, "ENV") if pedal else []) + SEVENTHS + list(setup)
    keys += chords(3100, A, gap) + tap(4600, "GLO", "PLAY")
    if sound != CHOIR: keys += [f"4950:e6:{sound - CHOIR}"]
    return keys + tap(5050, "SCL") + tap(5300, "SCL") + chords(5600, B, gap)


# Studio: BLEED, PRINT and DISSOLVE on page 2, octave, smear and strings on page 5; then DIRT and ROOM.
# Every turn waits until GLO is up again, or it would reach the shifted setting.
HEAVY = (tap(1850, "GLO", "EDIT", hold=60) +
         ["2130:e0:1", "2160:e3:50", "2190:e4:50", "2220:e5:60",
          "2280:e0:3", "2310:e2:12", "2340:e3:50", "2370:e5:50"] +
         tap(2450, "GLO", "EDIT", hold=60) + ["2750:e4:100", "2800:e5:100"])
CASES = {
    "piano, pedal": both_tapes(),
    "piano, fast keys": both_tapes(gap=90, pedal=False),
    "choir, pedal": both_tapes(CHOIR),
    "strings, pedal": both_tapes(STRINGS),
    "piano, pedal, everything on": both_tapes(setup=HEAVY),
    "choir, pedal, everything on": both_tapes(CHOIR, HEAVY),
}


def run(firmware, name):
    folder = ROOT / "out/stress" / firmware.stem / name.replace(", ", "-").replace(" ", "_")
    folder.mkdir(parents=True, exist_ok=True)
    keys = sorted(CASES[name], key=lambda s: int(s.split(":")[0]))
    env = dict(os.environ, FM1_STRICT="1", FM1_BENCH_KEYS=",".join(keys), FM1_BENCH_WAV="audio.raw",
               FM1_BENCH_PANEL="panel.ppm", FM1_BENCH_JSON="stats.json")
    subprocess.run([ROOT / "vendor/fm1-emu/target/release/fm1-live", "--fwsc", firmware, "--bench", "8100"],
                   cwd=folder, env=env, check=True, timeout=600, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return json.loads((folder / "stats.json").read_text())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path, nargs="+")
    args = parser.parse_args()
    failed = 0
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        jobs = [(f, n, pool.submit(run, f.resolve(), n)) for f in args.firmware for n in CASES]
        for firmware, name, job in jobs:
            stats = job.result()
            missed = stats["starvedHalves"]
            ok = not missed and stats["audioFrames"] > 250000
            failed += not ok
            print(f"{'PASS' if ok else 'FAIL'}  {firmware.name}  {name}: {missed} missed of {stats['audioFrames'] // 256} blocks")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
