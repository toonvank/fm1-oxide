#!/usr/bin/env python3
"""Build a PNO2 piano from prepared, MIDI-numbered recordings.

22.05 kHz mono. Each 64-sample block stores an absolute Q15 sample,
a Q19 step and 63 signed differences, with rounding error fed back.
Each zone stores root, sample count, data offset, loop start and decay
in parts per million per output frame. The loop ends at the sample count.
"""
import argparse
from pathlib import Path
import struct
import wave
import numpy as np
from prep_samples import measure

RATE = 22050
BLOCK = 64
BLOCK_BYTES = 67
BUDGET = 360 * 1024  # leave room for the firmware and the original organ


def encode(x):
    frames = x.reshape(-1, BLOCK)
    peak_delta = np.abs(np.diff(frames)).max(axis=1)
    steps = np.maximum(1, np.ceil(peak_delta * (2**19 / 126))).astype(int)
    first = np.rint(frames[:, 0] * 32768).astype(int)
    # Quantize the displacement from the absolute anchor, then take
    # differences. The error stays within half a step throughout a block.
    rel = np.rint((frames - first[:, None] / 32768) * (2**19 / steps[:, None])).astype(int)
    rel[:, 0] = 0
    delta = np.diff(rel)
    if np.abs(delta).max() > 127 or steps.max() > 65535:
        raise ValueError("unrepresentable differential sample")
    rows = np.empty((len(frames), BLOCK_BYTES), np.uint8)
    rows[:, :2] = first.astype("<i2").view(np.uint8).reshape(-1, 2)
    rows[:, 2:4] = steps.astype("<u2").view(np.uint8).reshape(-1, 2)
    rows[:, 4:] = delta.astype(np.int8).view(np.uint8)
    back = first[:, None] / 32768 + rel * (steps[:, None] / 2**19)
    snr = 10 * np.log10(np.mean(x*x) / np.mean((frames - back)**2))
    return rows.tobytes(), snr


def prepare(path, root, size):
    with wave.open(str(path), "rb") as wav:
        if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, 44100):
            raise ValueError(f"{path}: run prep_samples.py first for mono 16-bit 44.1 kHz PCM")
        raw = np.frombuffer(wav.readframes(44100 * 4), "<i2").astype(np.float64) / 32768
    if len(raw) < 2.1 * size or np.max(np.abs(raw)) < 0.001:
        raise ValueError(f"{path}: need a clean note with at least {2.1*size/44100:.2f} s of audio")
    pitch = measure(raw, root)
    if pitch is None or abs(pitch - root) > 0.4:
        raise ValueError(f"{path}: pitch does not match root {root}")
    # Anti-alias before downsampling, remove the few cents of stretch
    # tuning that otherwise beat against the organ and sustained pad.
    padded = np.pad(raw, 4096)
    freq = np.fft.rfftfreq(len(padded), 1 / 44100)
    filt = np.clip((10300 - freq) / 1400, 0, 1)
    filtered = np.fft.irfft(np.fft.rfft(padded) * filt, len(padded))[4096:-4096]
    factor = 2 ** ((root - pitch) / 12)
    x = np.interp(np.arange(size) * (2 * factor), np.arange(len(filtered)), filtered)
    x[:45] *= np.linspace(0, 1, 45)
    # Choose the best phase match in the late decay. Compensate for
    # the runtime exponential envelope before blending into the loop.
    fade = int(RATE * 0.18)
    decay = round(21 + (root - 36) * 0.48)
    starts = range(size - 240*BLOCK, size - 120*BLOCK, BLOCK)
    tail = x[-fade:]
    def score(i):
        pre = x[i-fade:i]
        return np.dot(pre, tail) / (np.linalg.norm(pre) * np.linalg.norm(tail) + 1e-12)
    start = max(starts, key=score)
    x[start:] *= np.exp(np.arange(size - start) * (2 * decay / 1e6))
    weight = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, fade))
    x[-fade:] = x[-fade:] * (1 - weight) + x[start-fade:start] * weight
    rms = np.sqrt(np.mean(x[:int(RATE * 0.4)] ** 2))
    if rms < 1e-5:
        raise ValueError(f"{path}: no attack")
    x *= min(0.20 / rms, 0.88 / np.abs(x).max())
    return x, start, decay


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("-o", "--out", required=True, type=Path)
    args = parser.parse_args()
    files = sorted(args.folder.glob("*.wav"))
    if not 1 <= len(files) <= 12:
        parser.error("expected 1..12 prepared WAVs")
    header = bytearray(struct.pack("<4sI", b"PNO2", len(files)))
    data = bytearray()
    first = 8 + 20 * len(files)
    size = min(780, (BUDGET - first) // (len(files) * BLOCK_BYTES)) * BLOCK
    for path in files:
        root = int(path.stem)
        x, start, decay = prepare(path, root, size)
        encoded, snr = encode(x)
        header.extend(struct.pack("<B3xIIII", root, size, first + len(data), start, decay))
        data.extend(encoded)
        print(f"note {root:3d}  loop {start/RATE:.3f}..{size/RATE:.3f}s  codec SNR {snr:.1f} dB")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(header + data)
    print(f"{args.out}  {len(header) + len(data)} bytes")


if __name__ == "__main__":
    main()
