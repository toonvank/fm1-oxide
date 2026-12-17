#!/usr/bin/env python3
"""Measure what a rendered WAV does over time: level, brightness, silence, clicks.  analyze.py FILE.wav [WINDOW_S]"""
import sys, wave
import numpy as np

path = sys.argv[1]
win = float(sys.argv[2]) if len(sys.argv) > 2 else 10.0
with wave.open(path, "rb") as w:
    fs, n, ch = w.getframerate(), w.getnframes(), w.getnchannels()
    raw = np.frombuffer(w.readframes(n), dtype="<i2").reshape(-1, ch).astype(np.float64) / 32768.0
mono = raw.mean(axis=1)
print(f"{path}: {n/fs:.1f} s  peak {np.abs(raw).max():.3f}  finite={np.isfinite(raw).all()}  dc={mono.mean():+.5f}")
print(f"{'t(s)':>6} {'rms dB':>7} {'peak':>6} {'centroid Hz':>11} {'>2kHz %':>8} {'quiet %':>8} {'clicks':>6} {'L/R corr':>8}")
step = int(win * fs)
for s in range(0, n - step + 1, step):
    seg = mono[s:s + step]
    rms = np.sqrt(np.mean(seg ** 2)) + 1e-12
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    fr = np.fft.rfftfreq(len(seg), 1 / fs)
    cen = (spec * fr).sum() / (spec.sum() + 1e-30)
    hf = spec[fr > 2000].sum() / (spec.sum() + 1e-30) * 100
    # 10 ms frames more than 24 dB under the window's own rms count as quiet
    fl = int(0.01 * fs)
    fr_rms = np.sqrt((seg[: len(seg) // fl * fl].reshape(-1, fl) ** 2).mean(axis=1))
    quiet = (fr_rms < rms * 0.063).mean() * 100
    d = np.abs(np.diff(seg))
    clicks = int((d > 8 * (np.median(d) + 1e-9) + 0.02).sum())
    l, r = raw[s:s + step, 0], raw[s:s + step, 1]
    corr = np.corrcoef(l, r)[0, 1] if l.std() > 0 and r.std() > 0 else 0
    print(f"{s/fs:6.0f} {20*np.log10(rms):7.1f} {np.abs(seg).max():6.3f} {cen:11.0f} {hf:8.2f} {quiet:8.1f} {clicks:6d} {corr:8.2f}")
