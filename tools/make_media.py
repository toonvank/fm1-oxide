#!/usr/bin/env python3
"""Pictures and footage for the README, made from the firmware itself.

  tools/make_media.py --fwsc out/oxide_iowa_pp.fwsc            everything, into docs/media/
  tools/make_media.py --fwsc FILE --only film|stills|dsp       one part
  tools/make_media.py --fwsc FILE --seconds 14                 a short film, to try the camera

film + stills: the firmware runs in fm1-emu (headless, no window), a scripted player plays it for 80 s, and every
frame of the emulated panel goes through a virtual camera (slow pushes, pans, close-ups) with captions on top.
The sound is what the emulated unit played. Nothing here is a recording of real hardware.
dsp: the wear map, the three-tape comparison and a spectrogram, from the real sound engine (tests/render.c).

The script (keys, camera, captions) is written for the controls in the README.
Needs: fm1-emu built (cd vendor/fm1-emu && cargo build --release -p fm1-live), ffmpeg, Python 3 with numpy and Pillow."""
import argparse, math, os, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFont

ROOT = Path(__file__).resolve().parent.parent
W, H, FPS = 1920, 1080, 30
PAD = 200                                   # the panel sits in a bigger canvas, so the camera can leave its edge
T0 = 0.8                                    # the first 0.8 s of an emulated boot is a black screen
AMBER, GREY = (255, 170, 70), (150, 150, 158)

# ---- the performance (emulated ms from power-on; e2..e5 = knob 1..4 by clicks; buttons and keys by name, ^ lets go)
KEYS = ("1500:e2:-9,"                                                   # LIFE down to 1 minute, so a tape wears out on film
        "9000:e3:+10,"                                                  # WEAR 50 -> 70
        "20000:SCL,20150:SCL^,"                                         # chords: a triad on every key
        "22000:C4@100,25000:C4^,27000:G3@95,29500:G3^,"
        "31000:LFO,31150:LFO^,"                                         # freeze the tape: it turns blue
        "36000:F4@100,38500:F4^,"                                       # play over the frozen loop
        "40000:FX,40150:FX^,47000:FX,47150:FX^,"                        # both heads backwards, then forwards
        "49000:e5:+5,53000:e4:+10,"                                     # ROOM, DIRT
        "57000:LFO,57150:LFO^,"                                         # thaw: it wears again
        "63000:SEQ,63150:SEQ^")                                         # a new tape
SHOT_MS = 80000

# ---- the camera: (emu seconds, centre x, centre y in panel pixels, zoom); 1.0 = the whole panel.
# Subjects sit above the caption band at the bottom of the frame.
CAMERA = [(0.8, 640, 410, 1.00), (4.5, 640, 398, 1.10),                 # wide, a slow push under the title
          (8.0, 610, 330, 1.30), (16.5, 610, 336, 1.36),                # in on the screen
          (17.8, 610, 420, 2.70), (19.8, 610, 420, 2.70),               # the reels, close
          (21.8, 520, 632, 1.65), (26.5, 440, 632, 1.70), (30.0, 420, 628, 1.65),   # down to the keys, drifting with the chords
          (31.2, 610, 330, 1.30), (34.2, 610, 334, 1.33),               # the screen: the tape freezes
          (35.6, 520, 632, 1.65), (39.5, 480, 630, 1.65),               # the keys again: playing over the frozen loop
          (40.8, 610, 336, 1.32), (47.0, 610, 345, 1.38),               # reverse
          (48.5, 870, 300, 1.40), (55.5, 880, 300, 1.42),               # the knobs and the screen
          (56.8, 610, 330, 1.30), (62.5, 610, 330, 1.32),               # thaw
          (70.0, 610, 332, 1.38),                                       # a new tape
          (75.0, 640, 410, 1.00), (80.0, 640, 410, 1.00)]               # back to wide
# (in, out, text)
CAPTIONS = [(4.5, 11.0, "A piano plays itself. Everything it plays goes onto a tape loop."),
            (11.5, 17.5, "Each pass wears the tape: highs fade, holes appear.\nLIFE is 1 minute here, it goes up to 60."),
            (17.9, 20.6, "Two reels turn with the tape. The waveform is the tape."),
            (22.0, 30.2, "SCL: press one key, get a chord. The keys light up."),
            (31.0, 35.4, "LFO freezes the tape. It turns blue, keeps playing, stops wearing."),
            (35.9, 39.8, "Play over the frozen loop."),
            (40.3, 47.5, "FX plays the tape backwards. Press it again to go forwards."),
            (48.8, 56.0, "Four knobs: LIFE, WEAR, DIRT (crush and push) and ROOM (the reverb)."),
            (57.0, 62.5, "LFO again: the tape thaws and goes on wearing."),
            (63.2, 69.8, "SEQ: a new tape. The old one is gone."),
            (70.3, 74.0, "Then it starts over, and wears out again.")]
END_CARD = (75.5, 79.2, "OXIDE for the M-VAVE FM-1", "github.com/toonvank/fm1-oxide  \u00b7  recorded in the fm1-emu emulator")

# ---- stills: panel frames at these emulated seconds
HERO_T = 37.0                                           # a frozen (blue) tape and a chord under the fingers
LIFE_TS = [4.0, 14.0, 24.0, 34.0, 61.0, 67.0]           # new tape, wearing, frozen, worn out, a new one
LCD_BOX = (370, 42, 850, 522)
SHEET_TITLE = "OXIDE v1.1: the life of a tape (screen of the FM-1, LIFE 1 min, WEAR 70)"


def font(size, weight="Regular"):
    for p in (f"/usr/share/fonts/TTF/JetBrainsMono-{weight}.ttf", f"/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-{weight}.ttf",
              "/usr/share/fonts/TTF/DejaVuSansMono.ttf", "/usr/share/fonts/dejavu/DejaVuSansMono.ttf"):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default(size=size)


def smoother(x):
    x = min(1.0, max(0.0, x))
    return x * x * x * (x * (x * 6 - 15) + 10)


def camera(t):
    for a, b in zip(CAMERA, CAMERA[1:]):
        if a[0] <= t <= b[0]:
            s = smoother((t - a[0]) / (b[0] - a[0]))
            return (a[1] + (b[1] - a[1]) * s, a[2] + (b[2] - a[2]) * s, math.exp(math.log(a[3]) + (math.log(b[3]) - math.log(a[3])) * s))
    c = CAMERA[0] if t < CAMERA[0][0] else CAMERA[-1]
    return c[1], c[2], c[3]


def fade(t, a, b):                                       # 0 before a, 1 after b
    return smoother((t - a) / (b - a))


def text_layer(lines, size, fill, weight="Medium", pill=True, centre_w=W):
    """A caption as an RGBA picture: centred lines on a dark rounded pill."""
    f = font(size, weight)
    boxes = [f.getbbox(l) for l in lines]
    tw = max(b[2] - b[0] for b in boxes); lh = int(size * 1.35)
    px, py = int(size * 0.9), int(size * 0.5)
    img = Image.new("RGBA", (tw + 2 * px, lh * len(lines) + 2 * py - (lh - size) // 2), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    if pill:
        d.rounded_rectangle([0, 0, img.width - 1, img.height - 1], radius=int(size * 0.55), fill=(10, 10, 13, 205))
    for i, l in enumerate(lines):
        w = f.getbbox(l)[2] - f.getbbox(l)[0]
        d.text(((img.width - w) // 2 - f.getbbox(l)[0], py + i * lh), l, font=f, fill=fill)
    return img


def put(frame, layer, xy, alpha):
    if alpha <= 0.004:
        return
    a = layer.getchannel("A")
    if alpha < 0.996:
        a = a.point(lambda v: int(v * alpha))
    frame.paste(layer.convert("RGB"), xy, a)


def read_ppm(f):
    if not f.readline():
        return None
    w, h = map(int, f.readline().split()); f.readline()
    data = f.read(w * h * 3)
    return Image.frombytes("RGB", (w, h), data) if len(data) == w * h * 3 else None


def pipeline(args, out):
    emu = Path(args.emu).resolve()
    if not emu.exists():
        sys.exit(f"no emulator at {emu}: cd vendor/fm1-emu && cargo build --release -p fm1-live")
    secs = args.seconds or SHOT_MS / 1000
    out.mkdir(parents=True, exist_ok=True)
    stills = {round(t * 62.5): n for t, n in [(HERO_T, "hero")] + [(t, f"life{i}") for i, t in enumerate(LIFE_TS)]}
    caps = [(a, b, text_layer(t.split("\n"), 34, (240, 240, 244))) for a, b, t in CAPTIONS]
    title = text_layer(["OXIDE"], 190, AMBER, "Bold", pill=False)
    sub = text_layer(["a piano and a tape loop that wears out"], 40, (225, 225, 230), pill=False)
    endc = text_layer([END_CARD[2]], 46, AMBER, "Bold"); endc2 = text_layer([END_CARD[3]], 28, (210, 210, 216))
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp); (tmp / "work").mkdir()
        silent = tmp / "silent.mp4"
        enc = None if args.only == "stills" else subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS),
                                "-i", "-", "-c:v", "libx264", "-preset", "slow", "-tune", "animation", "-crf", str(args.crf), "-pix_fmt", "yuv420p", str(silent)],
                               stdin=subprocess.PIPE)
        emu_p = subprocess.Popen([str(emu), "--fwsc", str(args.fwsc.resolve()), "--shot", str(int(secs * 1000)), "--record", "-"], cwd=tmp,
                                 env=dict(os.environ, FM1_BENCH_KEYS=KEYS), stdout=subprocess.PIPE, stderr=open(tmp / "emu.log", "wb"))
        big = None; k = -1; i = 0; nxt = 0
        total = int((secs - T0) * FPS)
        while True:
            panel = read_ppm(emu_p.stdout)
            if panel is None:
                break
            k += 1
            if k in stills and not args.no_stills:
                panel.save(out / f"_{stills[k]}.png")
            if args.only == "stills":
                if k > max(stills):
                    break
                continue
            if big is None:
                bg = panel.getpixel((2, 2))
                big = Image.new("RGB", (2 * (panel.width + 2 * PAD), 2 * (panel.height + 2 * PAD)), bg)
            while nxt < total and round((T0 + nxt / FPS) * 62.5) <= k:
                t = T0 + nxt / FPS
                big.paste(panel.resize((2 * panel.width, 2 * panel.height), Image.NEAREST), (2 * PAD, 2 * PAD))
                cx, cy, z = camera(t)
                ww = panel.height * 16 / 9 / z; wh = panel.height / z
                cx = min(max(cx, ww / 2 - PAD + 8), panel.width + PAD - ww / 2 - 8); cy = min(max(cy, wh / 2 - PAD + 8), panel.height + PAD - wh / 2 - 8)
                box = tuple(2 * (v + PAD) for v in (cx - ww / 2, cy - wh / 2, cx + ww / 2, cy + wh / 2))
                frame = big.resize((W, H), Image.BICUBIC, box=box)
                ta = fade(t - T0, 0.4, 1.4) * (1 - fade(t - T0, 2.3, 3.2))             # the title
                ea = min(fade(t, END_CARD[0], END_CARD[0] + 0.6), 1 - fade(t, secs - 1.6, secs - 0.5)) if secs > 40 else 0.0
                dim = fade(t - T0, 0.6, 2.0) * (1 - 0.8 * ta) * (1 - 0.75 * ea) * (1 - fade(t, secs - 1.0, secs - 0.1) if secs > 40 else 1)
                if dim < 0.998:
                    frame = ImageEnhance.Brightness(frame).enhance(dim)
                put(frame, title, ((W - title.width) // 2, H // 2 - 310), ta)
                put(frame, sub, ((W - sub.width) // 2, H // 2), ta)
                for a, b, layer in caps:
                    al = min(fade(t, a, a + 0.5), 1 - fade(t, b - 0.5, b))
                    put(frame, layer, ((W - layer.width) // 2, H - layer.height - 46), al)
                if secs > 40:
                    put(frame, endc, ((W - endc.width) // 2, H // 2 - 120), ea); put(frame, endc2, ((W - endc2.width) // 2, H // 2), ea)
                enc.stdin.write(frame.tobytes()); nxt += 1
        if enc:
            enc.stdin.close(); enc.wait()
        emu_p.stdout.close(); emu_p.wait()
        if k < 0:
            sys.exit("the emulator gave no frames:\n" + (tmp / "emu.log").read_text(errors="replace")[-1500:])
        if args.only == "stills":
            return
        raw = tmp / "work/audio.raw"
        if not raw.exists() or raw.stat().st_size < 1000000:
            sys.exit("the emulator left no audio:\n" + (tmp / "emu.log").read_text(errors="replace")[-1500:])
        if enc.returncode:
            sys.exit("ffmpeg failed")
        dur = nxt / FPS
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(silent), "-f", "s16le", "-ar", "44118", "-ac", "2", "-ss", str(T0),
                        "-i", str(tmp / "work/audio.raw"), "-t", f"{dur:.3f}", "-c:v", "copy", "-c:a", "aac", "-ar", "48000", "-b:a", "192k",
                        "-af", f"aresample=48000,loudnorm=I=-18:TP=-2:LRA=11,afade=t=in:st=0:d=1.5,afade=t=out:st={dur - 2.5:.2f}:d=2.4",
                        "-movflags", "+faststart", str(out / "oxide-demo.mp4")], check=True)
    print("film:", out / "oxide-demo.mp4")


def gif(out, start, dur, name="oxide-demo.gif", width=640, fps=10):
    """A short loop for the README, from the finished film (no sound in a gif)."""
    vf = f"fps={fps},scale={width}:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=64:stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4"
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-ss", str(start), "-t", str(dur), "-i", str(out / "oxide-demo.mp4"), "-vf", vf, "-loop", "0", str(out / name)], check=True)


def finish_stills(out):
    """hero.png, the six screens of one tape, and the social preview, from the panel frames the film pass kept."""
    hero = Image.open(out / "_hero.png"); hero.save(out / "hero.png", optimize=True)
    n, gap, pad, head = len(LIFE_TS), 14, 28, 64
    cols = 3; rows = (n + cols - 1) // cols; s = LCD_BOX[2] - LCD_BOX[0]
    sheet = Image.new("RGB", (cols * s + (cols - 1) * gap + 2 * pad, rows * s + (rows - 1) * gap + 2 * pad + head), (14, 14, 17))
    d = ImageDraw.Draw(sheet)
    d.text((pad, pad - 6), SHEET_TITLE, font=font(24), fill=GREY)
    for i in range(n):
        lcd = Image.open(out / f"_life{i}.png").crop(LCD_BOX)
        sheet.paste(lcd, (pad + (i % cols) * (s + gap), pad + head + (i // cols) * (s + gap)))
    sheet.save(out / "tape-life.png", optimize=True)
    soc = Image.new("RGB", (1280, 640), hero.getpixel((2, 2))); d = ImageDraw.Draw(soc)
    ph = hero.resize((800, round(800 * hero.height / hero.width)), Image.LANCZOS)
    soc.paste(ph, (1280 - 800 - 24, (640 - ph.height) // 2))
    d.text((56, 190), "OXIDE", font=font(104, "Bold"), fill=AMBER)
    d.text((60, 322), "a piano and a tape\nthat wears out", font=font(30), fill=(228, 228, 232), spacing=10)
    d.text((60, 430), "firmware for the M-VAVE FM-1", font=font(22), fill=GREY)
    soc.save(out / "social-preview.png", optimize=True)
    for p in out.glob("_*.png"):
        p.unlink()


def dsp(out):
    """The wear map and the comparison (tests/visualize.py) and a spectrogram of 5 minutes of one tape."""
    (ROOT / "out").mkdir(exist_ok=True)
    if not (ROOT / "out/piano.bin").exists():                       # the release piano, as the CI builds it
        subprocess.run([sys.executable, "tools/make_hq_piano.py", "samples/iowa_pp", "-o", "out/piano.bin"], check=True, cwd=ROOT)
    if not (ROOT / "out/organ.bin").exists():
        subprocess.run([sys.executable, "tools/make_organ.py"], check=True, cwd=ROOT)
    if not (ROOT / "out/render").exists():
        subprocess.run([str(ROOT / "tests/build_host.sh")], check=True, cwd=ROOT)
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, "tests/visualize.py", "life=10", "wear=50", "grit=25", "space=45", "-o", str(out / "disintegration-map.png")], check=True, cwd=ROOT)
    subprocess.run([sys.executable, "tests/visualize.py", "--compare", "wear=20,50,100", "life=10", "-o", str(out / "disintegration-compare.png")], check=True, cwd=ROOT)
    wav = out / "_life5.wav"
    subprocess.run([str(ROOT / "out/render"), str(wav), "300", "life=5", "wear=50", "grit=25", "space=45", "seed=3"], check=True, cwd=ROOT, stderr=subprocess.DEVNULL)
    spectrogram(wav, out / "spectrogram.png", 300, "life 5 min, wear 50, dirt 25, room 45")
    wav.unlink()


def spectrogram(wav, out, secs, label):
    import wave
    with wave.open(str(wav)) as wf:
        ch, rate = wf.getnchannels(), wf.getframerate()
        x = np.frombuffer(wf.readframes(wf.getnframes()), np.int16).reshape(-1, ch).astype(np.float32).mean(1) / 32768
    n, cols, rows = 8192, 1500, 560
    hop = (len(x) - n) / (cols - 1)
    win = np.hanning(n).astype(np.float32)
    f_hz = 40 * (16000 / 40) ** (1 - np.arange(rows) / (rows - 1))
    pos = f_hz / (rate / n); lo = np.floor(pos).astype(int); w = (pos - lo).astype(np.float32)
    img = np.zeros((rows, cols), np.float32)
    for c in range(cols):
        s = int(c * hop)
        m = np.abs(np.fft.rfft(x[s:s + n] * win))
        db = 20 * np.log10(m + 1e-7)
        img[:, c] = db[lo] * (1 - w) + db[lo + 1] * w
    img = np.clip((img - (img.max() - 78)) / 78, 0, 1)
    stops = np.array([0, .22, .5, .78, 1.0]); cols_rgb = np.array([(8, 8, 12), (96, 14, 14), (222, 70, 22), (255, 184, 64), (255, 246, 214)], np.float32)
    rgb = np.stack([np.interp(img, stops, cols_rgb[:, i]) for i in range(3)], -1).astype(np.uint8)
    L, T, R, B = 84, 96, 24, 56
    sheet = Image.new("RGB", (cols + L + R, rows + T + B), (14, 14, 17)); sheet.paste(Image.fromarray(rgb), (L, T))
    d = ImageDraw.Draw(sheet)
    d.text((L, 22), "OXIDE: what five minutes of one tape sounds like", font=font(26, "Medium"), fill=AMBER)
    d.text((L, 58), f"spectrogram, {label}. Over the five minutes the highs fade away.", font=font(17), fill=GREY)
    for hz, lab in ((100, "100 Hz"), (1000, "1 kHz"), (10000, "10 kHz")):
        y = T + (1 - math.log(hz / 40) / math.log(16000 / 40)) * (rows - 1)
        d.line([(L - 6, y), (L, y)], fill=GREY); d.text((L - 12 - d.textlength(lab, font=font(15)), y - 9), lab, font=font(15), fill=GREY)
    for s in range(0, int(secs) + 1, 60):
        x0 = L + s / secs * (cols - 1)
        d.line([(x0, T + rows), (x0, T + rows + 6)], fill=GREY); d.text((x0 - 14, T + rows + 12), f"{s // 60}:{s % 60:02d}", font=font(15), fill=GREY)
    sheet.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).save(out, optimize=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fwsc", type=Path)
    ap.add_argument("--out", type=Path, default=ROOT / "docs/media")
    ap.add_argument("--emu", default=str(ROOT / "vendor/fm1-emu/target/release/fm1-live"))
    ap.add_argument("--only", choices=["film", "stills", "dsp"])
    ap.add_argument("--seconds", type=float, default=0, help="a shorter film (to try the camera)")
    ap.add_argument("--crf", type=int, default=28)
    ap.add_argument("--no-stills", action="store_true")
    ap.add_argument("--gif", default="15,14", help="START,SECONDS of the film that becomes oxide-demo.gif")
    args = ap.parse_args()
    if args.only != "dsp":
        if not args.fwsc:
            ap.error("--fwsc is needed for the film and the stills")
        pipeline(args, args.out)
        if args.only != "stills":
            a, b = map(float, args.gif.split(",")); gif(args.out, a, b)
        if not args.no_stills and not args.seconds:
            finish_stills(args.out)
    if args.only in (None, "dsp"):
        dsp(args.out)


if __name__ == "__main__":
    main()
