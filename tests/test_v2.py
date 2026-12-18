#!/usr/bin/env python3
"""Behaviour tests for OXIDE's new controls, run on the real DSP through tests/render.c. Prints PASS/FAIL per check."""
import subprocess, wave, sys
import numpy as np
FS = 44100
fails = 0

def run(secs, *args):
    subprocess.run(["./out/render", "out/t.wav", str(secs), *args], stderr=subprocess.DEVNULL, check=True)
    w = wave.open("out/t.wav")
    x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2).astype(float) / 32768
    if not np.isfinite(x).all() or np.abs(x).max() >= 0.8:
        raise AssertionError(f"invalid output on a stereo channel: {args}")
    return x.mean(axis=1)

def rms_db(x, a, b):
    s = x[int(a * FS):int(b * FS)]
    return 20 * np.log10(np.sqrt(np.mean(s ** 2)) + 1e-9)

def peak_hz(x, a, b, lo, hi):
    s = x[int(a * FS):int(b * FS)] * np.hanning(int(b * FS) - int(a * FS))
    sp = np.abs(np.fft.rfft(s, 1 << 18)); fr = np.fft.rfftfreq(1 << 18, 1 / FS)
    m = (fr > lo) & (fr < hi)
    return fr[m][np.argmax(sp[m])]

def check(name, ok, detail=""):
    global fails
    print(("PASS  " if ok else "FAIL  ") + name + (("   " + detail) if detail else ""))
    fails += 0 if ok else 1

quiet = ["grit=0", "space=0", "auto=0", "wear=0", "seed=4"]

# 1. a played piano key sounds at the right pitch (middle C = 261.6 Hz, A4 = 440 Hz)
x = run(8, *quiet, "at=2:note:60:2:100", "at=5:note:69:2:100")
c, a = peak_hz(x, 2.05, 3.0, 200, 330), peak_hz(x, 5.05, 6.0, 380, 500)
check("piano key 60 plays 261.6 Hz", abs(1200 * np.log2(c / 261.63)) < 25, f"{c:.1f} Hz")
check("piano key 69 plays 440 Hz", abs(1200 * np.log2(a / 440.0)) < 25, f"{a:.1f} Hz")

# 2. recording: a note played with REC on comes round again on the tape, with REC off it does not
loop = 7.0
on = run(26, *quiet, "at=2:note:60:1:100")
off = run(26, *quiet, "at=2:note:60:1:100", "at=1:rec0")
check("REC on: the note is back one loop later", rms_db(on, 2 + loop + 0.3, 2 + loop + 1.5) > -45, f"{rms_db(on, 9.3, 10.5):.1f} dB")
check("REC off: nothing comes round", rms_db(off, 2 + loop + 0.3, 2 + loop + 1.5) < -70, f"{rms_db(off, 9.3, 10.5):.1f} dB")
check("REC off: you still hear yourself", rms_db(off, 2.1, 2.8) > -40, f"{rms_db(off, 2.1, 2.8):.1f} dB")

# 3. the tape stops and starts
x = run(40, *quiet, "at=2:note:60:1:100", "at=12:stop", "at=22:go")
check("tape running: the loop is audible", rms_db(x, 9.3, 10.5) > -45)
check("tape stopped: the loop is silent", rms_db(x, 14.0, 21.0) < -70, f"{rms_db(x, 14, 21):.1f} dB")
check("tape started again: the loop returns", rms_db(x, 24.0, 40.0) > -50, f"{rms_db(x, 24, 40):.1f} dB")

# 4. the pedal: a released key keeps ringing with the pedal down
nop = run(8, *quiet, "at=2:note:48:0.4:100")
ped = run(8, *quiet, "at=1.9:pedal1", "at=2:note:48:0.4:100")
check("pedal down: the note rings after the key is up", rms_db(ped, 3.0, 4.0) > rms_db(nop, 3.0, 4.0) + 6, f"{rms_db(ped, 3, 4):.1f} vs {rms_db(nop, 3, 4):.1f} dB")

# 5. AUTO plays by itself, MANUAL stays silent until you play
auto = run(30, "grit=0", "space=0", "wear=0", "seed=4", "auto=1")
man = run(30, "grit=0", "space=0", "wear=0", "seed=4", "auto=0")
check("AUTO: the piano plays by itself", rms_db(auto, 0, 14) > -40, f"{rms_db(auto, 0, 14):.1f} dB")
check("MANUAL: silent (only tape hiss) until you play", rms_db(man, 0, 30) < -65, f"{rms_db(man, 0, 30):.1f} dB")

# 6. NEW TAPE in manual wipes what you recorded
x = run(45, *quiet, "at=2:note:60:1:100", "at=18:new")
check("new tape: the old recording is gone", rms_db(x, 36, 45) < -60 and rms_db(x, 9.3, 10.5) > -45, f"{rms_db(x, 36, 45):.1f} dB")

# 7. levels stay safe with the piano on every setting
for g, s in [(0, 0), (25, 45), (100, 100)]:
    x = run(60, f"grit={g}", f"space={s}", "wear=100", "seed=9")
    check(f"no clipping, dirt {g} room {s}", np.abs(x).max() < 0.8 and np.isfinite(x).all(), f"peak {np.abs(x).max():.3f}")
# 8. the organ: right pitch, holds a note for as long as the key is down, lets go when it comes up, no click at the loop
org = run(14, *quiet, "voice=3", "at=1:rec0", "at=2:note:60:6:100")      # REC off: the tape must not echo the note back into the window
pno = run(14, *quiet, "voice=0", "at=1:rec0", "at=2:note:60:6:100")
c = peak_hz(org, 2.3, 4.0, 200, 330)
check("organ key 60 plays 261.6 Hz", abs(1200 * np.log2(c / 261.63)) < 25, f"{c:.1f} Hz")
d_org = rms_db(org, 2.5, 3.5) - rms_db(org, 6.5, 7.5)
d_pno = rms_db(pno, 2.5, 3.5) - rms_db(pno, 6.5, 7.5)
check("organ holds a note (a piano dies away)", abs(d_org) < 3.0 and d_pno > 8.0, f"organ changes {d_org:+.1f} dB over 4 s, piano {d_pno:+.1f} dB")
check("organ lets go at key up", rms_db(org, 9.0, 10.0) < rms_db(org, 5.0, 7.0) - 25, f"{rms_db(org, 5, 7):.1f} -> {rms_db(org, 9, 10):.1f} dB")
import struct
bk = open("out/organ.bin", "rb").read()
for i in range(struct.unpack_from("<I", bk, 4)[0]):
    root, ln, off, ls, le = struct.unpack_from("<B3xIIII", bk, 8 + 20 * i)
    if root == 60: loop_s, loop_len = ls / 11025.0, (le - ls) / 11025.0
seg = org[int(3.0 * FS):int(7.0 * FS)]; st = np.abs(np.diff(seg)); worst = 0.0
for k in range(1, 6):                                  # the instants the voice wraps from the loop's end to its start
    t = np.ceil(2.0 * FS / 256) * 256 / FS + loop_s + k * loop_len
    if 3.1 < t < 6.9:
        i = int((t - 3.0) * FS); worst = max(worst, st[i - 40:i + 40].max() / np.delete(st, range(i - 40, i + 40)).max())
check("organ loop wraps without a click", worst < 1.15, f"the step at a wrap is {worst:.2f}x the steepest step elsewhere in the note")
auto_org = run(30, "grit=0", "space=0", "wear=0", "seed=4", "auto=1", "voice=3")
check("organ AUTO: long drones play by themselves", rms_db(auto_org, 1, 14) > -45, f"{rms_db(auto_org, 1, 14):.1f} dB")
x = run(60, "grit=100", "space=100", "wear=100", "seed=9", "voice=3")
check("organ: no clipping at dirt 100 room 100", np.abs(x).max() < 0.8 and np.isfinite(x).all(), f"peak {np.abs(x).max():.3f}")

# No sample banks: catch accidental piano, organ or pad routing. Compare
# early and late levels to distinguish struck notes from held drones.
for voice, name in enumerate(("TINES", "VIBES", "HARP", "MUSIC BOX", "STRINGS", "CHOIR", "REEDS", "GLASS"), 4):
    args = [f"voice={voice}", "piano=none", "organ=none"]
    x = run(8, *quiet, *args, "at=0:stop", "at=1:note:60:4:100")
    hz = peak_hz(x, 1.1, 2.2, 220, 310)
    early, late = rms_db(x, 1.1, 1.6), rms_db(x, 4, 5)
    shape = early - late > 6 if voice < 8 else late > -30
    check(f"{name}: middle C, envelope and key release",
          abs(hz - 261.63) < 2 and max(early, late) > -35 and shape and rms_db(x, 7.5, 8) < -55,
          f"{hz:.1f} Hz, {early:.1f} -> {late:.1f} dB")
    x = run(12, *args, "auto=1", "loop=50", "space=0", "grit=0", "seed=4")
    check(f"{name}: AUTO records a phrase and plays it back",
          rms_db(x, 0, 5) > -40 and rms_db(x, 7, 10) > -45)

for voice, name in enumerate(("CELLO", "BOWL", "FELT", "BROKEN"), 12):
    x = run(8, *quiet, f"voice={voice}", "at=0:stop", "at=1:note:60:4:100")
    hz = peak_hz(x, 1.15, 2.5, 110 if voice == 12 else 220, 160 if voice == 12 else 310)
    target = 130.81 if voice == 12 else 261.63
    check(f"{name}: middle C and decay after release",
          abs(hz - target) < (7 if voice == 15 else 2) and rms_db(x, 1.2, 2.3) > -40
          and rms_db(x, 7.5, 8) < -42, f"{hz:.1f} Hz, tail {rms_db(x, 7.5, 8):.1f} dB")

# Motor stopped to isolate the reverb from hiss and tape echoes.
note = ["auto=0", "at=0:stop", "at=0:rec0", "at=3:note:60:0.25:100"]
dry, room, short, long = [rms_db(run(8, *note, setting), 7, 7.5)
                          for setting in ("space=0", "tail=0", "tail=2", "tail=25")]
check("ROOM has a mono tail four seconds after a strike", dry < -90 and room > -65,
      f"dry {dry:.1f}, default {room:.1f} dB")
check("GLO + ROOM changes decay at fixed mix", long > short + 20,
      f"2 s {short:.1f}, 25 s {long:.1f} dB")
single = run(16, *quiet, "echo=0", "at=0.5:note:60:0.08:100", "at=1:freeze1")
check("ECHO OFF has one return per pass with no early repeats",
      rms_db(single, 1.5, 7.4) < -65 and rms_db(single, 7.5, 7.6) > -40 and rms_db(single, 14.5, 14.6) > -40)
sys.exit(1 if fails else 0)
