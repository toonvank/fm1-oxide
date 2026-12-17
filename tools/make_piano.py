#!/usr/bin/env python3
"""Bakes OXIDE's piano: a few notes as 8-bit log samples at 11025 Hz, the same codec as the tape (so the piano
is already a little worn when it arrives), packed as out/piano.bin for the module to find in flash.

  make_piano.py                     synthesise: a physical model (inharmonic partials, a struck-string comb, two or
                                    three detuned strings, a fast and a slow decay, a hammer thump)
  make_piano.py --wav-dir DIR       use your own recordings instead: files named by MIDI note, 060.wav, or by name,
                                    C4.wav / F#3.wav (e.g. rendered from Ableton's Grand Piano), any rate, 16/24-bit

Pack format (little endian): "PNO1", u32 zones, per zone {u8 root, 3 pad, u32 length, u32 offset}, then the bytes."""
import argparse, re, struct, sys, wave
from pathlib import Path
import numpy as np

FS = 11025
ROOTS = [36, 43, 48, 55, 60, 67, 72, 79, 84]
DUR = 3.0


def enc(x):
    """The tape's byte (oxide_dsp.h ox_enc): sign, 3 bits of exponent (-48 dB), 4 of mantissa."""
    x = np.ascontiguousarray(x, dtype=np.float32)
    neg = x < 0
    ax = np.minimum(np.abs(x), np.float32(0.9990))
    u = ax.view(np.uint32) + np.uint32(0x40000)
    e = (u >> 23).astype(np.int64) - 119
    q = np.where(e > 7, 0x7F, (e << 4) | ((u >> 19) & 15).astype(np.int64))
    q = np.where(ax < 0.00390625, 0, q)
    q = np.where((q & 0x7F) == 0, 0, q)
    return (q | np.where(neg, 0x80, 0)).astype(np.uint8)


def dec_table():
    t = np.zeros(256, dtype=np.float32)
    for q in range(256):
        if not (q & 0x7F):
            continue
        v = (1 + (q & 15) / 16.0) * 2.0 ** (((q >> 4) & 7) - 8)
        t[q] = -v if q & 0x80 else v
    return t


def piano_note(m, vel=0.7):
    rng = np.random.default_rng(1000 + m)
    f0 = 440.0 * 2 ** ((m - 69) / 12)
    n = int(DUR * FS)
    t = np.arange(n) / FS
    B = 3.0e-4 * np.exp(0.04 * (m - 60))                  # inharmonicity: the partials ring a little sharp
    nstr = 1 if m < 41 else 2 if m < 53 else 3
    T1 = float(np.clip(9.0 * 2 ** (-(m - 48) / 14), 2.2, 14.0))   # seconds to -60 dB of the fundamental
    beta = 1 / 7.0 if m < 60 else 1 / 8.5                 # where the hammer strikes: kills partials k*7
    out = np.zeros(n)
    k = 1
    while k < 80:
        fk = k * f0 * np.sqrt(1 + B * k * k)
        if fk > 0.46 * FS:
            break
        a = (1.0 / k ** 0.9) * abs(np.sin(np.pi * k * beta)) ** 0.8 * np.exp(-(k - 1) / (8 + 12 * vel))
        Tk = T1 / (1 + 0.55 * (k - 1) ** 0.9)
        env = 0.55 * np.exp(-6.9 * t / (0.35 * Tk)) + 0.45 * np.exp(-6.9 * t / Tk)   # prompt sound, then aftersound
        s = np.zeros(n)
        for _ in range(nstr):
            det = rng.uniform(-1, 1) * 0.9 if nstr > 1 else 0.0            # cents: the strings beat
            s += np.cos(2 * np.pi * fk * 2 ** (det / 1200) * t + rng.uniform(0, 2 * np.pi))
        out += a * env * s / nstr
        k += 1
    # the hammer: a short band of noise
    noise = rng.standard_normal(n)
    sp = np.fft.rfft(noise)
    fr = np.fft.rfftfreq(n, 1 / FS)
    sp *= np.exp(-(fr / 1800.0) ** 2) * (fr > 120)
    thump = np.fft.irfft(sp, n) * np.exp(-t / 0.012)
    out += 0.9 * thump / (np.abs(thump).max() + 1e-9) * 0.12 * np.abs(out[:2000]).max()
    out *= np.minimum(1.0, t / 0.003)                      # no click at the start
    out *= np.where(t > DUR - 0.3, np.cos(0.5 * np.pi * (t - (DUR - 0.3)) / 0.3) ** 2, 1.0)
    return out


def note_of(name):
    s = name.stem
    if s.isdigit():
        return int(s)
    m = re.fullmatch(r"([A-Ga-g])([#b]?)(-?\d)", s)
    if not m:
        raise SystemExit(f"{name}: name it by MIDI note (060.wav) or note (C4.wav)")
    base = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}[m[1].upper()]
    return 12 * (int(m[3]) + 1) + base + (1 if m[2] == "#" else -1 if m[2] == "b" else 0)


def read_wav(path):
    with wave.open(str(path), "rb") as w:
        n, ch, sw, fs = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
        raw = w.readframes(n)
    if sw == 2:
        x = np.frombuffer(raw, "<i2").astype(np.float64) / 32768
    elif sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
        x = ((b[:, 0].astype(np.int32) | b[:, 1].astype(np.int32) << 8 | b[:, 2].astype(np.int32) << 16) << 8 >> 8) / 8388608.0
    else:
        raise SystemExit(f"{path}: use 16 or 24-bit PCM")
    x = x.reshape(-1, ch).mean(axis=1)
    if fs != FS:                                           # low-pass in the frequency domain, then resample
        sp = np.fft.rfft(x)
        fr = np.fft.rfftfreq(len(x), 1 / fs)
        sp[fr > 0.45 * FS] = 0
        x = np.fft.irfft(sp, len(x))
        x = np.interp(np.arange(int(len(x) * FS / fs)) * fs / FS, np.arange(len(x)), x)
    x = x[: int(DUR * FS)]
    return x * np.where(np.arange(len(x)) > len(x) - int(0.3 * FS), np.cos(0.5 * np.pi * (np.arange(len(x)) - (len(x) - int(0.3 * FS))) / (0.3 * FS)) ** 2, 1.0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--wav-dir", type=Path)
    ap.add_argument("-o", "--out", type=Path, default=Path(__file__).resolve().parent.parent / "out" / "piano.bin")
    a = ap.parse_args()
    zones = []
    if a.wav_dir:
        for f in sorted(a.wav_dir.glob("*.wav")):
            zones.append((note_of(f), read_wav(f)))
        if not zones:
            raise SystemExit("no .wav files there")
        if len(zones) > 12:                                # OX_MAXZ: the module rejects a bigger pack and stays silent
            raise SystemExit(f"{len(zones)} WAVs there; the module takes at most 12 notes (prep_samples.py picks 9)")
    else:
        zones = [(m, piano_note(m)) for m in ROOTS]
    table = dec_table()
    datas, report = [], []
    for root, x in sorted(zones):
        pk = np.abs(x[: int(0.5 * FS)]).max()
        rms = np.sqrt(np.mean(x[: int(0.4 * FS)] ** 2))
        x = x * (0.30 / (rms + 1e-9))                      # the same loudness for every note
        x = x * min(1.0, 0.92 / (np.abs(x).max() + 1e-9))   # and nothing above the codec's ceiling
        q = enc(x.astype(np.float32))
        back = table[q]
        err = back - x
        snr = 10 * np.log10(np.mean(x[: int(0.4 * FS)] ** 2) / (np.mean(err[: int(0.4 * FS)] ** 2) + 1e-12))
        datas.append((root, q))
        report.append((root, len(q), snr, float((q == 0).mean() * 100)))
    n = len(datas)
    off = 8 + 12 * n
    off = (off + 3) & ~3
    head = b"PNO1" + struct.pack("<I", n)
    body = b""
    for root, q in datas:
        head += struct.pack("<B3xII", root, len(q), off + len(body))
        body += q.tobytes()
        body += b"\x00" * (-len(body) % 4)
    blob = head + b"\x00" * (off - len(head)) + body
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_bytes(blob)
    print(f"{a.out}: {len(blob)} bytes, {n} zones, source: {'your WAVs' if a.wav_dir else 'physical model'}")
    for root, ln, snr, zero in report:
        print(f"  note {root:3d}  {ln/FS:4.1f} s  {ln:6d} B   codec SNR {snr:5.1f} dB   {zero:4.1f}% of bytes silent")
    return 0


if __name__ == "__main__":
    sys.exit(main())
