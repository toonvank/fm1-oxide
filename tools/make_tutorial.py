#!/usr/bin/env python3
"""A step-by-step tutorial video for OXIDE, made from the firmware itself.

  tools/make_tutorial.py --fwsc out/release-v1.4/oxide.fwsc            docs/media/oxide-tutorial.mp4
  tools/make_tutorial.py --fwsc FILE --seconds 30                      the first 30 s only, to check a change

The firmware runs in fm1-emu (headless). A scripted player presses the controls in the order of the README's
"Playing OXIDE", "Dual tape" and "HOME menu" sections. Every control is ringed on the panel while it is used,
the step is captioned underneath, and the chapter list on the left shows where you are. The sound is what the
emulated unit played. Nothing here is a recording of real hardware.

--chapters prints YouTube chapter markers for the description.
Needs: fm1-emu built (cd vendor/fm1-emu && cargo build --release -p fm1-live), ffmpeg, Python 3 with numpy and Pillow."""
import argparse, math, os, subprocess, sys, tempfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageEnhance

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_media import font, smoother, fade, put, read_ppm, AMBER, GREY   # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
W, H, FPS = 1920, 1080, 30
SIDE, BAND = 520, 200                       # the chapter list on the left, the caption band at the bottom
VW, VH = W - SIDE, H - BAND                 # the camera's picture
PW, PH, PAD = 1280, 820, 240                # the emulated panel, and room around it for the camera
T0 = 0.8                                    # the first 0.8 s of an emulated boot is a black screen
WHITE, DIM = (240, 240, 244), (120, 120, 128)

# ---- where the controls are on the panel (vendor/fm1-emu/crates/fm1-live/src/panel.rs)
RING = {}
for name, x, y, r in (("SELECT", 250, 135, 44), ("PRESETS", 110, 295, 44), ("ALGORITHM", 250, 295, 44),
                      ("KNOB1", 935, 120, 36), ("KNOB2", 1027, 120, 36), ("KNOB3", 1119, 120, 36), ("KNOB4", 1211, 120, 36)):
    RING[name] = ("circle", x - r - 8, y - r - 8, x + r + 8, y + r + 8)
for name, x in (("OCTDN", 62), ("OCTUP", 186)):
    RING[name] = ("box", x - 6, 392, x + 118, 448)
for row, names in enumerate((("FX", "SCL", "ENV", "LFO", "EDIT", "GLO"), ("HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"))):
    for i, name in enumerate(names):
        x, y = 906 + i * 58, 232 + row * 76
        RING[name] = ("box", x - 5, y - 5, x + 55, y + 69)
for i, name in enumerate(("F3", "G3", "A3", "B3", "C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5", "D5", "E5", "F5", "G5")):
    x = 61 + i * 73
    RING[name] = ("box", x - 5, 675, x + 67, 791)
ENC = {"SELECT": 0, "ALGORITHM": 1, "KNOB1": 2, "KNOB2": 3, "KNOB3": 4, "KNOB4": 5, "PRESETS": 6}

# ---- the performance: key events and the rings drawn while they happen (seconds of emulated time)
EVENTS, RINGS = [], []
def ring(name, a, b): RINGS.append((a, b, name))
def tap(t, b, hold=0.15):
    EVENTS.extend([(t, b), (t + hold, b + "^")]); ring(b, t - 0.25, t + 1.3)
def combo(t, mod, b, n=1):                  # hold mod, tap b n times
    EVENTS.append((t, mod))
    for i in range(n): tap(t + 0.4 + 0.6 * i, b)
    end = t + 0.6 + 0.6 * n
    EVENTS.append((end, mod + "^")); ring(mod, t - 0.25, end + 0.4)
def note(t, n, dur, vel=95):
    EVENTS.extend([(t, f"{n}@{vel}"), (t + dur, n + "^")]); ring(n, t - 0.1, t + dur + 0.2)
def turn(t, knob, clicks):
    EVENTS.append((t, f"e{ENC[knob]}:{clicks:+d}")); ring(knob, t - 0.3, t + 1.8)

turn(14, "KNOB1", -9); turn(17.5, "KNOB2", +10)                              # LIFE 10 -> 1 min, WEAR 50 -> 70
tap(25, "LFO")                                                               # freeze
turn(30, "PRESETS", +2)                                                      # TINES
for t, n, d in ((32, "E4", .5), (32.6, "G4", .5), (33.2, "A4", 1.0), (34.4, "G4", .5), (35, "E4", 1.2)):
    note(t, n, d)
tap(38, "SCL"); note(40, "C4", 2.2); note(43, "F4", 2.2)                     # chords
tap(47, "FX"); tap(54, "FX")                                                 # backwards, forwards
tap(58, "REC"); note(60, "A4", 1.4); note(62.5, "G4", 1.4); note(65, "E4", 2.0); tap(68.5, "REC")
tap(71, "LFO"); turn(73, "KNOB1", +9)                                        # thaw; LIFE back to 10 min
combo(76, "GLO", "PLAY"); tap(80, "ARP"); tap(82, "SEQ")                     # tape B, AUTO, a new take
combo(98, "GLO", "PLAY")                                                     # back to A
tap(102, "HOME"); tap(105, "OCTUP"); turn(107, "SELECT", +1); turn(108.5, "SELECT", +1); tap(110.5, "OCTDN")
turn(112, "SELECT", +2); tap(114, "OCTUP"); turn(116, "SELECT", +9); turn(118.5, "KNOB4", +22); tap(122, "HOME")
turn(124, "KNOB4", +8)                                                       # ROOM
combo(129, "HOME", "REC", 2)                                                 # wet bounce
tap(146, "SAVE")
SHOT = 166.0

CHAPTERS = [(0.0, "Switch on and listen"), (11.0, "LIFE and WEAR"), (24.0, "Freeze the tape"),
            (29.5, "Play over the loop"), (57.5, "Record a layer"), (75.5, "A second tape"),
            (101.5, "The HOME menu"), (128.5, "Bounce and keep")]

# (in, out, what to do, what happens)
CAPTIONS = [
    (3.6, 10.7, "Switch on", "A piano plays itself for seven seconds onto tape A. Then the loop repeats."),
    (11.0, 13.8, "Listen to it repeat", "Each pass wears the tape: softer, darker, with clicks and holes."),
    (14.0, 17.3, "Turn KNOB1 · LIFE", "Minutes until the tape is worn out. Down to 1, so you hear it fast."),
    (17.5, 23.6, "Turn KNOB2 · WEAR", "How much damage each pass does."),
    (24.5, 29.2, "Tap LFO", "Freeze. The tape turns blue: it keeps playing, but stops wearing and recording."),
    (29.6, 31.8, "Turn PRESETS", "Choose a sound for the keys. TINES is an electric piano."),
    (32.0, 37.6, "Play the keys", "You play over the loop. The frozen tape doesn't record it."),
    (37.8, 46.6, "Tap SCL", "One key now plays a whole chord. The other notes light up."),
    (46.8, 53.6, "Tap FX", "The loop plays backwards. The reels turn the other way."),
    (53.8, 57.2, "Tap FX again", "Forwards again."),
    (57.6, 69.5, "Tap REC, play, tap REC", "REC adds your playing to the frozen loop, until you tap it again."),
    (70.5, 72.8, "Tap LFO again", "Thaw: the tape starts wearing again."),
    (73.0, 75.4, "Turn KNOB1 · LIFE up", "Ten minutes, so this take lasts a while."),
    (75.6, 79.6, "Hold GLO, tap PLAY", "Switch to tape B. Tape A keeps playing."),
    (79.8, 81.8, "Tap ARP", "AUTO: OXIDE writes the phrase for you."),
    (82.0, 89.2, "Tap SEQ", "A new take starts at the end of the loop: a choir on B."),
    (89.4, 97.6, "Listen", "A is 7 seconds, B is 5. They drift apart and line up again every 35 seconds."),
    (97.8, 101.2, "Hold GLO, tap PLAY", "Back to tape A."),
    (101.6, 104.8, "Tap HOME", "The menu. Both tapes keep running while you browse."),
    (105.0, 110.3, "OCT+ opens, SELECT browses", "Tape: switch, freeze, reverse, pause or stop everything."),
    (110.5, 113.8, "OCT− goes back", "Turn SELECT to Studio knobs."),
    (114.0, 118.3, "OCT+, then turn SELECT", "Eleven pages of sound settings. K1–K4 set the four values."),
    (118.5, 121.8, "Loop & FX page · KNOB4", "Tail: a 22-second reverb on both tapes."),
    (122.0, 123.8, "Tap HOME", "Back to playing."),
    (124.0, 128.6, "Turn KNOB4 · ROOM", "More reverb. With the long tail it becomes a wash."),
    (129.0, 138.0, "Hold HOME, tap REC twice", "Wet bounce: one lap of A and B, with the effects, printed onto A."),
    (138.3, 145.6, "A holds the mix, B is free", "Record a new part on B. The two originals can't be separated again."),
    (145.8, 151.2, "Tap SAVE", "Saves the settings. The recordings last until power-off."),
    (151.4, 157.6, "Keep the audio", "Get the tape over USB: the Android app or tools/tape_studio.py."),
]
END_CARD = (158.2, "OXIDE v1.4 for the M-VAVE FM-1", "github.com/toonvank/fm1-oxide",
            "Try it in the browser, install it, and the full manual: see the README.",
            "Recorded in the fm1-emu emulator running the release firmware.")

# ---- the camera: (seconds, centre x, centre y in panel pixels, zoom); 1.0 shows the whole panel
WIDE = (640, 410, 1.0)
SCREEN = (610, 282, 1.5)
CAMERA = [(0.0, *WIDE), (24.0, *WIDE), (25.2, 640, 300, 1.32), (28.8, 640, 300, 1.32), (29.8, *WIDE),
          (46.4, *WIDE), (47.4, *SCREEN), (56.4, *SCREEN), (57.4, *WIDE),
          (88.5, *WIDE), (89.6, 610, 282, 1.35), (97.2, 610, 282, 1.35), (98.2, *WIDE),
          (101.4, *WIDE), (102.6, 560, 300, 1.45), (117.6, 560, 300, 1.45), (118.4, 780, 300, 1.4), (121.6, 780, 300, 1.4),
          (122.6, *WIDE), (128.4, *WIDE), (129.4, 720, 300, 1.3), (145.0, 720, 300, 1.3), (146.0, *WIDE), (SHOT, *WIDE)]


def camera(t):
    for a, b in zip(CAMERA, CAMERA[1:]):
        if a[0] <= t <= b[0]:
            s = smoother((t - a[0]) / (b[0] - a[0])) if b[0] > a[0] else 1
            return (a[1] + (b[1] - a[1]) * s, a[2] + (b[2] - a[2]) * s, math.exp(math.log(a[3]) + (math.log(b[3]) - math.log(a[3])) * s))
    return CAMERA[-1][1:]


def wrap(d, s, f, width):
    lines, cur = [], ""
    for w in s.split():
        if cur and d.textlength(cur + " " + w, font=f) > width:
            lines.append(cur); cur = w
        else:
            cur = (cur + " " + w).strip()
    return lines + [cur]


def caption_layer(action, detail):
    fa, fd = font(44, "Bold"), font(30, "Regular")
    img = Image.new("RGBA", (VW, BAND), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    lines = wrap(d, detail, fd, VW - 120)
    y = 26 if len(lines) > 1 else 40
    d.text(((VW - d.textlength(action, font=fa)) / 2, y), action, font=fa, fill=AMBER)
    for i, l in enumerate(lines):
        d.text(((VW - d.textlength(l, font=fd)) / 2, y + 72 + 42 * i), l, font=fd, fill=WHITE)
    return img


def sidebar(current):
    img = Image.new("RGB", (SIDE, H), (17, 17, 20)); d = ImageDraw.Draw(img)
    d.text((48, 64), "OXIDE", font=font(76, "Bold"), fill=AMBER)
    d.text((52, 160), "tutorial · v1.4 · M-VAVE FM-1", font=font(22), fill=GREY)
    y = 250
    for i, (_, title) in enumerate(CHAPTERS):
        on = i == current
        if on:
            d.rounded_rectangle([30, y - 12, SIDE - 24, y + 48], radius=12, fill=(48, 36, 22))
        d.text((52, y), f"{i + 1}", font=font(29, "Bold"), fill=AMBER if on else DIM)
        d.text((94, y), title, font=font(29, "Medium" if on else "Regular"), fill=WHITE if on else DIM)
        y += 86
    d.text((48, H - 70), "recorded in fm1-emu", font=font(20), fill=(90, 90, 98))
    return img


def chapter_at(t):
    return max(i for i, (a, _) in enumerate(CHAPTERS) if a <= t)


def draw_rings(big, t):
    """Amber rings round the controls in use, drawn on the panel canvas (2x, offset by PAD)."""
    d = ImageDraw.Draw(big)
    for a, b, name in RINGS:
        if not a <= t <= b:
            continue
        al = min(fade(t, a, a + 0.2), 1 - fade(t, b - 0.35, b))
        pulse = 0.75 + 0.25 * math.sin((t - a) * 9)
        col = tuple(int(c * al * pulse + 30 * (1 - al * pulse)) for c in AMBER)
        kind, *box = RING[name]
        box = [2 * (v + PAD) for v in box]
        if kind == "circle":
            d.ellipse(box, outline=col, width=11)
        else:
            d.rounded_rectangle(box, radius=18, outline=col, width=11)


def keys_script():
    return ",".join(f"{round(t * 1000)}:{b}" for t, b in sorted(EVENTS, key=lambda e: e[0]))


def render(args):
    emu = Path(args.emu).resolve()
    if not emu.exists():
        sys.exit(f"no emulator at {emu}: cd vendor/fm1-emu && cargo build --release -p fm1-live")
    secs = args.seconds or SHOT
    out = args.out.resolve(); out.parent.mkdir(parents=True, exist_ok=True)
    caps = [(a, b, caption_layer(x, y)) for a, b, x, y in CAPTIONS]
    sides = [sidebar(i) for i in range(len(CHAPTERS))]
    title = Image.new("RGBA", (VW, VH), (0, 0, 0, 0)); d = ImageDraw.Draw(title)
    for s, f, y, c in (("How to play OXIDE", font(84, "Bold"), VH // 2 - 110, AMBER),
                       ("eight short steps, on the FM-1's own controls", font(34), VH // 2 + 10, WHITE)):
        d.text(((VW - d.textlength(s, font=f)) / 2, y), s, font=f, fill=c)
    end = Image.new("RGBA", (VW, VH), (0, 0, 0, 0)); d = ImageDraw.Draw(end)
    for s, f, y, c in ((END_CARD[1], font(56, "Bold"), VH // 2 - 150, AMBER), (END_CARD[2], font(40, "Medium"), VH // 2 - 50, WHITE),
                       (END_CARD[3], font(28), VH // 2 + 40, WHITE), (END_CARD[4], font(22), VH // 2 + 100, GREY)):
        d.text(((VW - d.textlength(s, font=f)) / 2, y), s, font=f, fill=c)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp); (tmp / "keys.txt").write_text(keys_script())
        silent = tmp / "silent.mp4"
        enc = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS),
                                "-i", "-", "-c:v", "libx264", "-preset", "slow", "-tune", "animation", "-crf", str(args.crf),
                                "-pix_fmt", "yuv420p", str(silent)], stdin=subprocess.PIPE)
        emu_p = subprocess.Popen([str(emu), "--fwsc", str(args.fwsc.resolve()), "--shot", str(int(secs * 1000)), "--record", "-"], cwd=tmp,
                                 env=dict(os.environ, FM1_BENCH_KEYS="@" + str(tmp / "keys.txt")),
                                 stdout=subprocess.PIPE, stderr=open(tmp / "emu.log", "wb"))
        big = None; k = -1; nxt = 0; total = int((secs - T0) * FPS)
        while True:
            panel = read_ppm(emu_p.stdout)
            if panel is None:
                break
            k += 1
            if big is None:
                assert panel.size == (PW, PH), panel.size
                bg = panel.getpixel((2, 2))
                base = Image.new("RGB", (2 * (PW + 2 * PAD), 2 * (PH + 2 * PAD)), (bg[0] // 2, bg[1] // 2, bg[2] // 2))
            while nxt < total and round((T0 + nxt / FPS) * 62.5) <= k:
                t = T0 + nxt / FPS
                big = base.copy()
                big.paste(panel.resize((2 * PW, 2 * PH), Image.NEAREST), (2 * PAD, 2 * PAD))
                draw_rings(big, t)
                cx, cy, z = camera(t)
                vh = PH * 1.04 / z; vw = vh * VW / VH
                box = tuple(2 * (v + PAD) for v in (cx - vw / 2, cy - vh / 2, cx + vw / 2, cy + vh / 2))
                view = big.resize((VW, VH), Image.BICUBIC, box=box)
                ta = fade(t - T0, 0.3, 0.9) * (1 - fade(t, 3.0, 3.6))
                ea = fade(t, END_CARD[0], END_CARD[0] + 0.8) if secs > END_CARD[0] else 0.0
                dim = (1 - 0.82 * ta) * (1 - 0.85 * ea)
                if dim < 0.998:
                    view = ImageEnhance.Brightness(view).enhance(dim)
                put(view, title, (0, 0), ta); put(view, end, (0, 0), ea)
                frame = Image.new("RGB", (W, H), (10, 10, 12))
                frame.paste(sides[chapter_at(t)], (0, 0)); frame.paste(view, (SIDE, 0))
                for a, b, layer in caps:
                    put(frame, layer, (SIDE, VH), min(fade(t, a, a + 0.35), 1 - fade(t, b - 0.35, b)))
                out_fade = fade(t, secs - 1.2, secs - 0.1) if secs >= SHOT else 0
                if t - T0 < 0.5 or out_fade:
                    frame = ImageEnhance.Brightness(frame).enhance(min(fade(t - T0, 0, 0.5), 1 - out_fade))
                enc.stdin.write(frame.tobytes()); nxt += 1
        enc.stdin.close(); enc.wait(); emu_p.stdout.close(); emu_p.wait()
        if k < 0 or enc.returncode:
            sys.exit("no frames or ffmpeg failed:\n" + (tmp / "emu.log").read_text(errors="replace")[-1500:])
        dur = nxt / FPS
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(silent), "-f", "s16le", "-ar", "44118", "-ac", "2", "-ss", str(T0),
                        "-i", str(tmp / "work/audio.raw"), "-t", f"{dur:.3f}", "-c:v", "copy", "-c:a", "aac", "-ar", "48000", "-b:a", "192k",
                        "-af", f"aresample=48000,loudnorm=I=-16:TP=-1.5:LRA=11,afade=t=in:st=0:d=0.8,afade=t=out:st={dur - 2.5:.2f}:d=2.4",
                        "-movflags", "+faststart", str(out)], check=True)
    print("tutorial:", out, f"{dur:.1f} s")


def chapters():
    """YouTube chapter markers: video time = emulated time - T0."""
    for a, title in CHAPTERS:
        s = max(0, round(a - T0 if a else 0))
        print(f"{s // 60}:{s % 60:02d} {title}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fwsc", type=Path, default=ROOT / "out/release-v1.4/oxide.fwsc")
    ap.add_argument("--out", type=Path, default=ROOT / "docs/media/oxide-tutorial.mp4")
    ap.add_argument("--emu", default=str(ROOT / "vendor/fm1-emu/target/release/fm1-live"))
    ap.add_argument("--seconds", type=float, default=0, help="render only the start, to check a change")
    ap.add_argument("--crf", type=int, default=30)
    ap.add_argument("--chapters", action="store_true", help="print YouTube chapter markers and exit")
    args = ap.parse_args()
    if args.chapters:
        return chapters()
    render(args)


if __name__ == "__main__":
    main()
