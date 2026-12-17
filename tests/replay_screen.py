#!/usr/bin/env python3
"""Replays tests/mock_host.c's screen log into a PNG (240x240, RGB565 colours). Text uses PIL's font, so widths differ from the FM-1's."""
import sys
from PIL import Image, ImageDraw, ImageFont
def rgb(c): return ((c >> 11 & 31) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)
f16 = ImageFont.load_default(size=16); f32 = ImageFont.load_default(size=30)
img = Image.new("RGB", (240, 240), (0, 0, 0)); d = ImageDraw.Draw(img); cv = None
for ln in open(sys.argv[1]):
    p = ln.rstrip("\n").split(" ", 1); op = p[0]; a = p[1] if len(p) > 1 else ""
    if op == "F":
        x, y, w, h, c = map(int, a.split()); d.rectangle([x, y, x + w - 1, y + h - 1], fill=rgb(c))
    elif op == "T":
        x, y, w, big, fg, ce, s = a.split(" ", 6); x, y, w, big, fg, ce = map(int, (x, y, w, big, fg, ce))
        font = f32 if big else f16
        d.rectangle([x, y, x + w - 1, y + (32 if big else 18)], fill=(0, 0, 0))
        tw = d.textlength(s, font=font); d.text((x + (w - tw) / 2 if ce else x, y), s, font=font, fill=rgb(fg))
    elif op == "CB":
        w, h, bg = map(int, a.split()); cv = Image.new("RGB", (w, h), rgb(bg)); cd = ImageDraw.Draw(cv)
    elif op == "CR":
        x, y, w, h, c = map(int, a.split()); cd.rectangle([x, y, x + w - 1, y + h - 1], fill=rgb(c))
    elif op == "BL":
        x, y = map(int, a.split()); img.paste(cv, (x, y))
img.resize((480, 480), Image.NEAREST).save(sys.argv[2])
