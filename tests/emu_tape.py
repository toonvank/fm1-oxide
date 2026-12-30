#!/usr/bin/env python3
"""Test normal and rescue USB handshakes and pass a prepared loop through OXIDE in fm1-live."""
import argparse
import os
import struct
from pathlib import Path
import re
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import fm1_install
import oxide_usb
import tape


def usb_run(firmware, folder, env, duration):
    (folder / "work").mkdir(parents=True, exist_ok=True)
    result = subprocess.run([ROOT / "vendor/fm1-emu/target/release/fm1-live", "--fwsc", firmware,
                             "--usb", "--shot", str(duration)], cwd=folder, env=env,
                            stdout=subprocess.PIPE, text=True, check=True, timeout=300)
    (folder / "usb.log").write_text(result.stdout)
    return [bytes.fromhex(line.split("usb in:")[1]) for line in result.stdout.splitlines()
            if "usb in:" in line]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    firmware = parser.parse_args().firmware.resolve()
    product, image = fm1_install.load_package(firmware, force=False)
    if product != "FM-1_69433" or fm1_install.package_board(image) != "fm1":
        raise SystemExit("Incorrect OXIDE package identity or flash layout")
    rescue = ROOT / "out" / "emu" / (firmware.stem + "-rescue")
    env = dict(os.environ, FM1_STRICT="1", FM1_BENCH_KEYS="0:OCTDN,1100:OCTDN^",
               FM1_USB_SEND=f"1500:{fm1_install.HS_QUERY.hex()}")
    replies = usb_run(firmware, rescue, env, 1800)
    identity = fm1_install.parse_identity(replies[0]) if replies else None
    if not identity or identity.text != "FM-1_000":
        raise SystemExit("Holding OCT- at startup did not enter USB rescue")
    print("PASS  package integrity, FM-1 layout and OCT- USB rescue")
    folder = ROOT / "out" / "emu" / (firmware.stem + "-clip")
    (folder / "work").mkdir(parents=True, exist_ok=True)
    phase = np.arange(tape.RATE) / tape.RATE
    pcm = (16000 * np.sin(2 * np.pi * 317 * phase)).astype("<i2").tobytes()
    clip = tape.prepare(pcm, 1)
    sends, expected = [f"1200:{fm1_install.HS_QUERY.hex()}"], []

    end, delay = 1300, 25

    def schedule(frame, status=0):
        nonlocal end
        # fm1-live sends on a fixed clock, unlike the request/reply client.
        # Leave time for the larger data replies and a full panel refresh.
        end += delay
        sends.append(f"{end}:{frame.hex()}")
        expected.append(frame[:5] + bytes([status, 0xf7]))

    schedule(oxide_usb.frame(0, b"?"))
    # Start on A, as at power-on. Target B without touching the panel.
    for seq, payload in enumerate(oxide_usb.packets(clip, deck="B"), 1):
        frame = oxide_usb.frame(seq, payload)
        if seq == 3:
            schedule(frame[:10] + bytes([frame[10] ^ 1]) + frame[11:], status=7)
        schedule(frame)
        if seq == 4 or payload == b"E":
            schedule(frame)  # lost acknowledgement
    first_read, delay = len(expected), 60
    token = b"MOSS"
    for pos in range(0, len(pcm), 256):
        frame = oxide_usb.frame(100 + pos // 256, b"R" + token + struct.pack("<I", pos))
        schedule(frame)
        if not pos:
            schedule(frame)
    schedule(oxide_usb.frame(99, b"X" + token))
    events = [f"{end+500}:GLO", f"{end+700}:e2:1", f"{end+900}:e3:2",
              f"{end+1100}:e4:1", f"{end+1400}:GLO^", f"{end+1600}:HOME", f"{end+3300}:HOME^"]
    (folder / "usb.txt").write_text(";".join(sends))
    env = dict(os.environ, FM1_STRICT="1", FM1_BENCH_KEYS=",".join(events), FM1_USB_SEND="@usb.txt",
               FM1_USB_WAV="usb.raw", FM1_USB_RATE="44100",
               FM1_DUMPRAM="memory.bin")
    replies = usb_run(firmware, folder, env, end + 3700)
    identity = fm1_install.parse_identity(replies.pop(0)) if replies else None
    if not identity or identity.text != product:
        raise SystemExit("Install handshake failed")
    if len(replies) != len(expected):
        raise SystemExit(f"Unexpected USB replies ({len(replies)} of {len(expected)}). See {folder / 'usb.log'}")
    retrieved = bytearray()
    for i, reply in enumerate(replies):
        if i < first_read or i == len(replies) - 1:
            assert reply == expected[i], i
            continue
        assert reply[:6] == expected[i][:6] and reply[-1] == 0xf7, i
        decoded = oxide_usb.unpack_reply(reply)
        if i == first_read + 1:
            assert reply == replies[i - 1]
            continue
        assert decoded[:16] == token + struct.pack("<II", len(retrieved), len(pcm)) + clip[:4]
        retrieved.extend(decoded[16:])
    a = np.frombuffer(clip[4:], "<i2").astype(float)
    b = np.frombuffer(retrieved, "<i2").astype(float)
    assert len(a) == len(b) and np.corrcoef(a, b)[0, 1] > 0.999
    print("PASS  complete USB tape readback, duplicate request, sequence wrap and PCM correlation")
    with Image.open(folder / "work/panel.ppm") as panel:
        panel.save(folder / "panel.png")
    audio = np.fromfile(folder / "usb.raw", "<i2")[::2]
    memory = (folder / "memory.bin").read_bytes()
    if b"B VOL " not in memory:
        raise SystemExit("Targeted upload did not select tape B")
    if len(audio) < 88200 or not re.search(rb"CLIP \d+ ", memory):
        raise SystemExit("Missing USB audio or clip playback after HOME")
    for x in (audio[-44100:], audio[-88200:-44100]):
        peak = np.argmax(abs(np.fft.rfft(x * np.hanning(len(x)))))
        if max(abs(x)) < 512 or abs(peak - 317) > 3:
            raise SystemExit(f"Expected repeated 317 Hz tone, got {peak} Hz")
    print(f"PASS  {len(replies)} USB replies, correct pitch over two loops via USB audio. {folder / 'panel.png'}")


if __name__ == "__main__":
    main()
