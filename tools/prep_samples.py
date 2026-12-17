#!/usr/bin/env python3
"""Turns a folder of piano recordings (any format ffmpeg reads: wav, aif, flac, ogg, mp3) into the WAVs that
make_piano.py --wav-dir wants: one per root note (C2 G2 C3 G3 C4 G4 C5 G5 C6), mono 16-bit, the silence before
the hammer cut off, named by MIDI note (036.wav ...).

The note of every file is MEASURED (harmonic product spectrum), not trusted from its name: Ableton calls middle C
"C3", most libraries call it "C4". A name is only used to pick between files, e.g. a dynamic with --match pp.

  prep_samples.py SRC_DIR [SRC_DIR ...] -o OUT_DIR [--match pp] [--exclude rel] [--dry-run]

Then:  make_piano.py --wav-dir OUT_DIR -o out/piano.bin   and   ./build_chip.sh"""
import argparse, subprocess, sys, wave
from pathlib import Path
import numpy as np

ROOTS = [36, 43, 48, 55, 60, 67, 72, 79, 84]
EXTS = {".wav", ".aif", ".aiff", ".flac", ".ogg", ".mp3"}
FS = 44100
NAMES = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]


def name(m):
    return f"{NAMES[m % 12]}{m // 12 - 1}"


def decode(path, seconds=8.0):
    """ffmpeg -> float mono at 44.1 kHz, at most `seconds` long."""
    r = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", str(path), "-t", str(seconds), "-ac", "1",
                        "-ar", str(FS), "-f", "s16le", "-"], capture_output=True)
    if r.returncode or not r.stdout:
        return None
    return np.frombuffer(r.stdout, "<i2").astype(np.float64) / 32768


def hint_of(path):
    """MIDI note named in a file name, if any: 060.wav, Piano.pp.C4.aiff, GrandPiano_F#2_mf.wav, Db5 ... Octave as
    written (may be the C3-is-middle-C convention; measure() settles the octave)."""
    import re
    s = path.stem
    m = re.fullmatch(r"(\d{2,3})", s)
    if m and 21 <= int(m[1]) <= 108:
        return int(m[1])
    for m in re.finditer(r"(?<![A-Za-z])([A-Ga-g])([#b]?)(-?\d)(?![\d])", s):
        base = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}[m[1].upper()]
        return 12 * (int(m[3]) + 1) + base + (1 if m[2] == "#" else -1 if m[2] == "b" else 0)
    return None


def highpass(x, fc=35.0):
    """Zero-phase 4th-order high-pass (24 dB/octave) in the frequency domain: takes out DC and room rumble, which
    the tape's two playback heads would otherwise turn into an out-of-phase, mono-cancelling low end."""
    n = 1 << int(np.ceil(np.log2(len(x) + FS)))
    sp = np.fft.rfft(x, n)
    r = (np.fft.rfftfreq(n, 1 / FS) / fc) ** 4
    return np.fft.irfft(sp * r / (1 + r), n)[: len(x)]


def onset(x):
    """First sample within 30 dB of the peak, minus 3 ms: the hammer, not the room tone before it."""
    pk = np.abs(x).max()
    if pk < 1e-4:
        return None
    i = int(np.argmax(np.abs(x) > pk * 10 ** (-30 / 20)))
    return max(0, i - int(0.003 * FS))


def measure(x, hint=None):
    """MIDI note (float) of a piano tone, from 50..550 ms after the onset. For every candidate note the odd
    harmonics (1, 3, 5 x f) must be loud and the gaps between them (1.5, 2.5, 3.5, 5.5 x f) quiet. Only the true
    fundamental passes both: an octave too low puts its odd harmonics in the gaps, an octave too high puts its gaps
    on real harmonics. Piano bass has a weak fundamental, so 3f and 5f carry most of the vote."""
    seg = x[int(0.05 * FS): int(0.55 * FS)]
    if len(seg) < 4096:
        return None
    n = 1 << 17
    sp = np.log(np.abs(np.fft.rfft(seg * np.hanning(len(seg)), n)) + 1e-9)
    df = FS / n

    def peak(f, cents=40):
        lo, hi = int(f * 2 ** (-cents / 1200) / df), int(f * 2 ** (cents / 1200) / df) + 1
        return sp[lo:hi + 1].max()

    def score(m):
        f = 440.0 * 2 ** ((m - 69) / 12)
        on = np.mean([peak(k * f) for k in (1, 3, 5)])
        off = np.mean([peak(k * f, 25) for k in (1.5, 2.5, 3.5, 5.5)])
        return on - off

    if hint is not None:                                   # the name is right up to the octave (C3 vs C4 for middle C)
        bm = max((h for h in (hint - 12, hint, hint + 12) if 24 <= h <= 96), key=score)
    else:                                                  # no name: the lowest note that scores near the best
        sc = {m: score(m) for m in range(24, 97)}
        top = max(sc.values())
        bm = min(m for m, s in sc.items() if s >= 0.75 * top)
    # fine tuning: the parabolic peak of the strongest of the first three harmonics, divided back down
    f0 = 440.0 * 2 ** ((bm - 69) / 12)
    cand = []
    for k in (1, 2, 3):
        lo, hi = int(k * f0 * 2 ** (-60 / 1200) / df), int(k * f0 * 2 ** (60 / 1200) / df) + 1
        i = lo + int(np.argmax(sp[lo:hi]))
        a, b, c = sp[i - 1: i + 2]
        den = a - 2 * b + c
        cand.append((b, (i + (0.5 * (a - c) / den if den else 0)) * df / k))
    f = max(cand)[1]
    return 69 + 12 * np.log2(f / 440.0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("src", nargs="+", type=Path)
    ap.add_argument("-o", "--out", type=Path, required=True)
    ap.add_argument("--match", default="", help="only files whose path contains this (case-insensitive), e.g. pp")
    ap.add_argument("--exclude", default="", help="skip files whose path contains this, e.g. rel (release samples)")
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()

    files = [p for s in a.src for p in (sorted(s.rglob("*")) if s.is_dir() else [s]) if p.suffix.lower() in EXTS]
    if a.match:
        files = [p for p in files if a.match.lower() in str(p).lower()]
    if a.exclude:
        files = [p for p in files if a.exclude.lower() not in str(p).lower()]
    if not files:
        raise SystemExit("no audio files found")

    found = {}                                             # measured note -> (cents off, path, samples)
    for p in files:
        x = decode(p)
        if x is None:
            print(f"  skip {p.name}: ffmpeg could not read it")
            continue
        x = highpass(x)
        i = onset(x)
        if i is None:
            print(f"  skip {p.name}: silent")
            continue
        x = x[i:]
        h = hint_of(p)
        m = measure(x, h)
        if m is None:
            print(f"  skip {p.name}: too short")
            continue
        note = int(round(m))
        cents = (m - note) * 100
        print(f"  {p.name:40s} measured {name(note):4s} ({note:3d}) {cents:+5.0f} cents")
        if note not in found or abs(cents) < abs(found[note][0]):
            found[note] = (cents, p, x)

    if not found:
        raise SystemExit("nothing usable")
    picks = []
    for r in ROOTS:                                        # each root: the measured note nearest to it
        best = min(found, key=lambda m: (abs(m - r), m))
        if abs(best - r) <= 2 and best not in [p[0] for p in picks]:
            picks.append((best, r))
    missing = [name(r) for r in ROOTS if r not in [p[1] for p in picks]]
    print(f"\n{len(picks)} of {len(ROOTS)} roots covered" + (f"; missing {' '.join(missing)} (the module stretches the "
          "nearest note over the gap)" if missing else ""))
    if a.dry_run:
        for m, r in picks:
            print(f"  {name(r):4s} <- {found[m][1]}")
        return 0
    if not picks:
        raise SystemExit("no notes close enough to the piano roots")
    a.out.mkdir(parents=True, exist_ok=True)
    # Do not silently erase the input or leave stale zones in a new bank.
    out = a.out.resolve()
    if any((src.is_dir() and out.is_relative_to(src.resolve())) or
           (src.is_file() and src.parent.resolve() == out) for src in a.src):
        raise SystemExit("use a separate output directory outside the source recordings")
    targets = {f"{m:03d}.wav" for m, _ in picks}
    if any(f.name not in targets or f.is_symlink() for f in out.glob("*.wav")):
        raise SystemExit("output contains other recordings, use a separate directory")
    for m, r in picks:
        cents, p, x = found[m]
        x = x[: int(6.0 * FS)]
        x = x / (np.abs(x).max() + 1e-9) * 0.89
        pcm = (x * 32767).astype("<i2")
        with wave.open(str(a.out / f"{m:03d}.wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(FS)
            w.writeframes(pcm.tobytes())
        print(f"  {a.out / f'{m:03d}.wav'}  <- {p.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
