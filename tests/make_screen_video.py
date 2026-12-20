#!/usr/bin/env python3
"""Replays tests/mock_host.c's screen log into a video of the FM-1's screen.
The text is drawn with the firmware's own font (Terminus 16, 24 and 32 pixel sizes),
canvases and boxes as the panel does them, so the picture is the 240 x 240 screen pixel for pixel;
it is scaled 3x with hard pixel edges and a caption says what is being pressed.
  make_screen_video.py LOG.txt OUT_DIR  ->  OUT_DIR/frame_#####.png and OUT_DIR/../oxide_screen.mp4"""
import re, subprocess, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
HDR = (ROOT / "firmware/gen/felucca_font.h").read_text()

def arr(name):
    m = re.search(name + r"\[\d+\]\s*=\s*\{([^}]*)\}", HDR, re.S)
    return [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", m.group(1))]
DATA, OFF, ADV, BW = arr("FONT_S_DATA"), arr("FONT_S_OFF"), arr("FONT_S_ADV"), arr("FONT_S_BW")
FIRST, LAST, H_S, PAD_S = 32, 126, 16, 2

def glyph(ch):
    c = ord(ch)
    if c < FIRST or c > LAST: c = ord("?")
    return c - FIRST

def text_width(s, big):
    if big == 2: return 12 * len(s)
    return sum(ADV[glyph(c)] << (1 if big else 0) for c in s)

def rgb(c): return ((c >> 11 & 31) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)

def draw_glyphs(d, x, y, s, big, colour):
    k = 1 if big else 0
    for ch in s.upper() if big == 1 else s:
        gi = glyph(ch); w = BW[gi]; bpr = (w + 7) // 8; base = OFF[gi]
        if big == 2:
            for gy in range(16):
                row = DATA[base + 2*gy] << 8 | DATA[base + 2*gy + 1]
                for gx in range(8):
                    if row & (0x2000 >> gx):
                        u, v = x + gx*3//2, y + gy*3//2
                        d.rectangle((u, v, u+1, v+1), fill=colour)
            x += 12
            continue
        for gy in range(H_S << k):
            for gx in range(w << k):
                u = gx >> k
                if DATA[base + (gy >> k) * bpr + u // 8] >> (7 - (u & 7)) & 1:
                    d.point((x - (PAD_S << k) + gx, y + gy), fill=colour)
        x += ADV[gi] << k
    return x

log, outdir = Path(sys.argv[1]), Path(sys.argv[2]); outdir.mkdir(parents=True, exist_ok=True)
for old in outdir.glob("frame_*.png"): old.unlink()
lcd = Image.new("RGB", (240, 240), (0, 0, 0)); d = ImageDraw.Draw(lcd); cv = cd = None
caption, caption_t, n = "", -9.0, 0
S = 3; MARGIN = 28; CAP = 70
FONT = ImageFont.load_default(size=22)
W = 240 * S + 2 * MARGIN; Hh = 240 * S + 2 * MARGIN + CAP
for ln in open(log):
    p = ln.rstrip("\n").split(" ", 1); op = p[0]; a = p[1] if len(p) > 1 else ""
    if op == "F":
        x, y, w, h, c = map(int, a.split()); d.rectangle([x, y, x + w - 1, y + h - 1], fill=rgb(c))
    elif op == "T":
        x, y, w, big, fg, ce, s = a.split(" ", 6); x, y, w, big, fg, ce = map(int, (x, y, w, big, fg, ce))
        hh = (16, 32, 24)[big]
        d.rectangle([x, y, x + w - 1, y + hh - 1], fill=(0, 0, 0))          # the box is cleared to black first
        if s.startswith("CPU "): s = "CPU --"          # a laptop's clock says nothing about the chip: read it on the unit
        tw = text_width(s, big)
        tx = (w - tw) // 2 if ce == 1 else (w - tw if ce == 2 else 0)
        draw_glyphs(d, x + tx, y, s, big, rgb(fg))
    elif op == "CB":
        w, h, bg = map(int, a.split()); cv = Image.new("RGB", (w, h), rgb(bg)); cd = ImageDraw.Draw(cv)
    elif op == "CR":
        x, y, w, h, c = map(int, a.split()); cd.rectangle([x, y, x + w - 1, y + h - 1], fill=rgb(c))
    elif op == "CL":
        x0, y0, x1, y1, c = map(int, a.split()); cd.line([(x0, y0), (x1, y1)], fill=rgb(c), width=1)
    elif op == "CT":
        x, y, big, fg, s = a.split(" ", 4)
        draw_glyphs(cd, int(x), int(y), s, int(big), rgb(int(fg)))
    elif op == "BL":
        x, y = map(int, a.split()); lcd.paste(cv, (x, y))
    elif op == "EVT":
        caption, caption_t = a, None
    elif op == "SNAP":
        t = float(a)
        if caption_t is None: caption_t = t
        img = Image.new("RGB", (W, Hh), (18, 18, 20)); dd = ImageDraw.Draw(img)
        dd.rounded_rectangle([MARGIN - 10, MARGIN - 10, MARGIN + 240 * S + 10, MARGIN + 240 * S + 10], radius=14, fill=(5, 5, 6), outline=(60, 60, 66), width=3)
        img.paste(lcd.resize((240 * S, 240 * S), Image.NEAREST), (MARGIN, MARGIN))
        y0 = MARGIN * 2 + 240 * S - 6
        dd.text((MARGIN, y0), "t = %5.1f s" % t, fill=(110, 110, 120), font=FONT)
        if caption and t - caption_t < 3.0:
            dd.text((MARGIN, y0 + 30), caption, fill=(255, 210, 120), font=FONT)
        img.save(outdir / f"frame_{n:05d}.png"); n += 1
print(f"{n} frames in {outdir}")
mp4 = outdir.parent / "oxide_screen.mp4"
subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-framerate", "25", "-i", str(outdir / "frame_%05d.png"),
                "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "16", "-preset", "slow", str(mp4)], check=True)
print(mp4, mp4.stat().st_size, "bytes")
