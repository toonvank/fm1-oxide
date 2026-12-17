#!/usr/bin/env python3
"""Bakes OXIDE's organ: a sustained bank ("SMP2": samples with a loop) of a pipe organ, synthesised here (additive:
a 16' sub, the 8' principal, an octave, a twelfth, a fifteenth and a mixture, a breath of wind, a short chiff at the
start). The loop is EXACTLY periodic (a whole number of cycles of a slightly adjusted pitch, noise made periodic in the
frequency domain), so a held note wraps without a click. Same 8-bit log codec as the tape and the piano.

  make_organ.py [-o out/organ.bin]
Pack format (little endian): "SMP2", u32 zones, per zone {u8 root, 3 pad, u32 length, u32 offset, u32 loop start,
u32 loop end}, then the bytes (the attack, then the loop)."""
import argparse, struct, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_piano import enc, dec_table

FS = 11025
ROOTS = [36, 43, 48, 55, 60, 67, 72, 79, 84]
ATT = 0.14          # seconds before the loop starts (the chiff)
LOOP = 0.65         # seconds of the loop, about
# partial -> amplitude (0.5 is the 16' sub: an even number of cycles per loop keeps it periodic)
REG = {0.5: 0.55, 1: 1.0, 2: 0.62, 3: 0.42, 4: 0.44, 5: 0.22, 6: 0.20, 8: 0.14, 10: 0.07, 12: 0.05}


def organ_note(m):
    rng = np.random.default_rng(500 + m)
    f0 = 440.0 * 2 ** ((m - 69) / 12)
    M = max(2, 2 * int(round(f0 * LOOP / 2)))          # cycles in the loop (even: the sub-octave fits too)
    L = int(round(M * FS / f0))
    f0p = M * FS / L                                   # the pitch that makes the loop exactly periodic
    A = int(ATT * FS)
    n = A + L
    t = np.arange(n) / FS
    y = np.zeros(n)
    for k, a in REG.items():
        fk = k * f0p
        if fk > 0.46 * FS:
            continue
        a = a * np.exp(-fk / 5200.0)                   # the top is gentler on a high note
        y += a * np.sin(2 * np.pi * fk * t + 0.7 * k)
    # wind: noise that repeats every L samples (made in the frequency domain), a little of it all the time
    sp = np.zeros(L // 2 + 1, complex)
    fr = np.fft.rfftfreq(L, 1 / FS)
    band = (fr > 250) & (fr < 2600)
    sp[band] = np.exp(1j * rng.uniform(0, 2 * np.pi, band.sum()))
    per = np.fft.irfft(sp, L)
    per /= np.abs(per).max() + 1e-9
    y += 0.035 * per[(np.arange(n) - A) % L]
    # the chiff: a burst of noise and of the 3rd and 4th, gone before the loop starts
    burst = rng.standard_normal(n)
    sb = np.fft.rfft(burst); sb *= np.exp(-(np.fft.rfftfreq(n, 1 / FS) / 1600.0) ** 2)
    burst = np.fft.irfft(sb, n)
    burst /= np.abs(burst).max() + 1e-9
    fade = np.where(t < ATT - 0.05, 1.0, np.where(t < ATT, np.cos(0.5 * np.pi * (t - (ATT - 0.05)) / 0.05) ** 2, 0.0))
    y += 0.30 * burst * np.exp(-t / 0.03) * fade
    for k in (3, 4):
        y += 0.35 * np.sin(2 * np.pi * k * f0p * t) * np.exp(-t / 0.05) * fade
    y *= np.minimum(1.0, t / 0.006)
    steady = y[A:]
    y *= 0.30 / (np.sqrt(np.mean(steady ** 2)) + 1e-9)
    y *= min(1.0, 0.92 / (np.abs(y).max() + 1e-9))
    return y, A, A + L, f0p, f0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", "--out", type=Path, default=Path(__file__).resolve().parent.parent / "out" / "organ.bin")
    a = ap.parse_args()
    table = dec_table()
    zones, rep = [], []
    for m in ROOTS:
        y, ls, le, f0p, f0 = organ_note(m)
        q = enc(y.astype(np.float32))
        back = table[q].astype(float)
        seg = back[ls:le]
        sn = 10 * np.log10(np.mean(y[ls:le] ** 2) / (np.mean((back - y)[ls:le] ** 2) + 1e-12))
        seam = abs(back[ls] - back[le - 1]) / (np.abs(seg).max() + 1e-9)       # the step at the wrap, against the peak
        zones.append((m, q, ls, le))
        rep.append((m, len(q), le - ls, 1200 * np.log2(f0p / f0), sn, seam))
    n = len(zones); off = (8 + 20 * n + 3) & ~3
    head = b"SMP2" + struct.pack("<I", n); body = b""
    for m, q, ls, le in zones:
        head += struct.pack("<B3xIIII", m, len(q), off + len(body), ls, le)
        body += q.tobytes(); body += b"\x00" * (-len(body) % 4)
    blob = head + b"\x00" * (off - len(head)) + body
    a.out.parent.mkdir(parents=True, exist_ok=True); a.out.write_bytes(blob)
    print(f"{a.out}: {len(blob)} bytes, {n} zones, a pipe organ with loops")
    for m, ln, ll, cents, sn, seam in rep:
        print(f"  note {m:3d}  {ln:6d} B  loop {ll/FS:4.2f} s   pitch {cents:+5.2f} cents from nominal   codec SNR {sn:5.1f} dB   wrap step {seam*100:4.1f}% of peak")


if __name__ == "__main__":
    main()
