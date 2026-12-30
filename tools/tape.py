#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Cut a song or microphone take, audition the real OXIDE DSP, or load a tape over USB MIDI."""
import argparse
from array import array
from datetime import datetime
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
RATE = 11025
MAX = 8 * RATE
STOCKS = ("classic", "ferric", "chrome", "metal", "crinkle", "clean")
PATTERNS = ("scatter", "mist", "bloom", "splice", "shred")
CURVES = ("natural", "steady", "early", "late")


def decode(source, start, duration, mic=None):
    """Keep 20 ms of post-roll when possible for a duration-preserving splice."""
    args = ["ffmpeg", "-nostdin", "-v", "error"]
    if mic is not None:
        args += ["-f", "pulse", "-i", mic]
    else:
        args += ["-ss", str(start), "-i", str(source)]
    args += ["-t", str(duration + 0.02), "-map", "0:a:0", "-ac", "1",
             "-ar", str(RATE), "-f", "s16le", "-"]
    return subprocess.check_output(args)


def prepare(pcm, seconds):
    """OXT1/2 = four-byte tag followed by exactly the PCM that goes on tape."""
    count = min(round(seconds * RATE), len(pcm) // 2)
    if not RATE <= count <= 2 * MAX:
        raise ValueError("Choose 1–16 seconds of audio (check the start point).")
    lp = count > MAX
    if lp:
        # Half rate is 5512.5 Hz. Resample at double clock to avoid pitch error.
        pcm = subprocess.check_output([
            "ffmpeg", "-v", "error", "-f", "s16le", "-ac", "1", "-ar", "22050",
            "-i", "-", "-ar", str(RATE), "-f", "s16le", "-"], input=pcm)
        count = (count + 1) // 2
    x = array("h", pcm)
    if sys.byteorder != "little":
        x.byteswap()
    extra = min(len(x) - count, 110 if lp else 220)
    if extra >= 16:
        for i in range(extra):
            x[i] = round(x[count + i] + (x[i] - x[count + i]) * i / (extra - 1))
    else:
        # A file ending exactly at the loop point has no post-roll.
        fade = 28 if lp else 55
        for i in range(fade):
            x[i] = round(x[i] * i / fade)
            x[count - 1 - i] = round(x[count - 1 - i] * i / fade)
    x = x[:count]
    peak = max(map(abs, x))
    if peak < 8:
        raise ValueError("No audible signal. Check the input or choose another section.")
    gain = min(16, 20000 / peak)
    x = array("h", (round(v * gain) for v in x))
    if sys.byteorder != "little":
        x.byteswap()
    return (b"OXT2" if lp else b"OXT1") + x.tobytes()


def duration(tape):
    if (tape[:4] not in (b"OXT1", b"OXT2") or len(tape) % 2
            or not RATE <= (len(tape) - 4) // 2 <= MAX):
        raise ValueError("Invalid OXIDE tape")
    return (len(tape) - 4) / (RATE if tape[:4] == b"OXT2" else 2 * RATE)


def send(tape, port=None, progress=None, deck=None):
    import oxide_usb
    duration(tape)
    oxide_usb.send(tape, port, progress, deck)
    target = f"tape {deck}" if deck else "selected tape"
    print(f"Playing on FM-1 · {target} · MANUAL · REC OFF · ECHO OFF")


def receive(path, port=None, progress=None):
    import oxide_usb
    if path.suffix.lower() != ".oxt" or path.exists():
        raise ValueError("Choose a new .oxt path.")
    data = oxide_usb.receive(port, progress)
    duration(data)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as f:
        f.write(data)
    return data


def preview(path, output, seconds, stock, pattern, curve, life, wear):
    exe = ROOT / "out/render"
    if not exe.exists() or any((ROOT / s).stat().st_mtime > exe.stat().st_mtime
                               for s in ("tests/render.c", "oxide/oxide_dsp.h")):
        subprocess.run([ROOT / "tests/build_host.sh"], check=True)
    subprocess.run([exe, output, str(seconds), f"clip={path}", "piano=none", "organ=none",
                    f"stock={STOCKS.index(stock)}", f"pattern={PATTERNS.index(pattern)}",
                    f"curve={CURVES.index(curve)}", f"life={life}", f"wear={wear}"], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("file", type=Path, nargs="?", help="audio, video or prepared .oxt")
    source.add_argument("--mic", action="store_true", help="record from the Linux PulseAudio/PipeWire input")
    source.add_argument("--receive", action="store_true", help="save the selected FM-1 tape over USB")
    parser.add_argument("--input", default="default", help="PulseAudio source for --mic")
    parser.add_argument("--start", type=float, default=0, help="start in seconds")
    parser.add_argument("--length", type=float, default=7, help="1–16 seconds, LP above 8 (default 7)")
    parser.add_argument("-o", type=Path, help="save a reusable .oxt (default: timestamped in out/)")
    parser.add_argument("--send", action="store_true", help="replace the playing tape over USB MIDI")
    parser.add_argument("--deck", choices=("A", "B"), help="destination for --send (default: FM-1 selection)")
    parser.add_argument("--port", help="part of the FM-1 MIDI port name")
    group = parser.add_argument_group("local preview only (set these on the FM-1 using its knobs)")
    group.add_argument("--preview", type=Path, metavar="OUT.wav")
    group.add_argument("--seconds", type=float, default=60)
    group.add_argument("--stock", choices=STOCKS, default="classic")
    group.add_argument("--pattern", choices=PATTERNS, default="scatter")
    group.add_argument("--curve", choices=CURVES, default="natural")
    group.add_argument("--life", type=int, default=1, help="minutes (default 1 for a quick listen)")
    group.add_argument("--wear", type=int, default=50)
    a = parser.parse_args()
    if a.deck and not a.send:
        parser.error("--deck requires --send.")
    if not (1 <= a.length <= 16 and 0 <= a.start and 0 < a.seconds <= 3600
            and 1 <= a.life <= 60 and 0 <= a.wear <= 100):
        parser.error("Check start, length (1–16), preview seconds (up to 3600), life (1–60) and wear (0–100).")
    if a.preview and (a.preview.suffix.lower() != ".wav" or a.preview.exists()):
        parser.error("Choose a new .wav path for the preview.")
    if a.receive:
        if a.send:
            parser.error("Choose either --receive or --send.")
        path = a.o or ROOT / "out/takes" / datetime.now().strftime("oxide-%Y%m%d-%H%M%S.oxt")
        tape = receive(path, a.port)
    elif a.file and a.file.suffix.lower() == ".oxt":
        path = a.file
        tape = path.read_bytes()
    else:
        path = a.o or ROOT / "out" / datetime.now().strftime("take-%Y%m%d-%H%M%S.oxt")
        if path.suffix.lower() != ".oxt" or path.exists():
            parser.error("Choose a new .oxt path.")
        if a.mic:
            print(f"Recording {a.length:g} seconds from {a.input}…", flush=True)
        tape = prepare(decode(a.file, a.start, a.length, a.input if a.mic else None), a.length)
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as f:
            f.write(tape)
    print(f"{path} · {duration(tape):.3f}s · {'LP' if tape[:4] == b'OXT2' else 'normal'}", flush=True)
    if a.preview:
        preview(path, a.preview, a.seconds, a.stock, a.pattern, a.curve, a.life, a.wear)
        print(a.preview)
    if a.send:
        send(tape, a.port, deck=a.deck)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as e:
        sys.exit(str(e))
