#!/usr/bin/env python3
"""The disintegration map: runs the real DSP with the given settings and draws the whole life of the tape.
Each row is one pass of the loop (top: new tape, bottom: its end), each column a place on the tape, the colour how loud
the tape still is there. Holes (black) are oxide that is gone for good; bright specks are clicks written onto the tape.
  visualize.py life=10 wear=50 grit=25 space=45 loop=70 [seed=3] -o out/disintegration_map.png
  visualize.py --compare wear=20,50,100 life=10          three tapes side by side
  visualize.py clip=out/song.oxt life=1 --compare pattern=mist,bloom,splice,shred"""
import argparse, struct, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import tape

CHOICES = {"stock": tape.STOCKS, "pattern": tape.PATTERNS, "curve": tape.CURVES}
F10 = ImageFont.load_default(size=11); F13 = ImageFont.load_default(size=13); F20 = ImageFont.load_default(size=20)
TABLE = np.zeros(256, np.float32)
for q in range(256):
    if q & 0x7F:
        v = (1 + (q & 15) / 16) * 2.0 ** (((q >> 4) & 7) - 8); TABLE[q] = -v if q & 0x80 else v

def run(seed, secs, **kw):
    for key, names in CHOICES.items():
        if key in kw and kw[key].lower() in names:
            kw[key] = names.index(kw[key].lower())
    if "clip" in kw:
        kw["clip"] = Path(kw["clip"]).resolve()
        kw.setdefault("piano", "none")
        kw.setdefault("organ", "none")
    snap = ROOT / "out" / f"vis_{abs(hash(tuple(sorted(kw.items()))))}.tape"
    args = [str(ROOT / "out" / "render"), str(ROOT / "out" / "vis.wav"), str(secs), f"seed={seed}", f"snap={snap}"] + [f"{k}={v}" for k, v in kw.items()]
    subprocess.run(args, stderr=subprocess.DEVNULL, check=True, cwd=ROOT)
    rows, b = [], snap.read_bytes()[4:]
    i = 0
    while i + 16 <= len(b):
        p, n, fr, st = struct.unpack_from("<4I", b, i); i += 16
        rows.append((p, fr / 44100.0, st, TABLE[np.frombuffer(b[i:i + n], np.uint8)])); i += n
    snap.unlink()
    return rows

def colour(db):                       # -50 dB black ... -3 dB white, through red and amber
    t = np.clip((db + 50.0) / 47.0, 0, 1)
    r = np.clip(t * 2.2, 0, 1); g = np.clip((t - 0.35) * 1.9, 0, 1); b = np.clip((t - 0.75) * 3.5, 0, 1)
    return (np.stack([r, g, b], axis=-1) * 255).astype(np.uint8)

def heat(rows, width, rowh):
    img = np.zeros((len(rows) * rowh, width, 3), np.uint8)
    stats = []
    for r, (p, t, st, x) in enumerate(rows):
        cols = np.array_split(np.abs(x), width)
        pk = np.array([c.max() if len(c) else 0 for c in cols])
        db = 20 * np.log10(pk + 1e-6)
        img[r * rowh:(r + 1) * rowh] = colour(db)[None, :, :]
        stats.append((t, st, float((np.abs(x) < 0.004).mean() * 100), 20 * np.log10(np.abs(x).mean() + 1e-6)))
    return Image.fromarray(img), stats

def label(kw):
    length = tape.duration(Path(kw["clip"]).read_bytes()) if "clip" in kw else int(kw.get("loop", 70)) / 10
    names = " / ".join(str(kw.get(k, v[0])).upper() for k, v in CHOICES.items())
    return f"LIFE {kw.get('life', 10)} min   WEAR {kw.get('wear', 50)}   LOOP {length:.2f} s   {names}"

def single(kw, seed, out):
    life = int(kw.get("life", 10))
    rows = run(seed, life * 60 + 5, **kw)
    rows = [r for r in rows if r[1] <= life * 60 + 5]
    W, rowh = 520, max(3, min(7, 520 // max(1, len(rows))))
    hm, stats = heat(rows, W, rowh)
    H = hm.height
    img = Image.new("RGB", (W + 360, H + 130), (14, 14, 16)); d = ImageDraw.Draw(img)
    d.text((16, 12), "OXIDE: how one tape disintegrates", fill=(255, 190, 90), font=F20)
    d.text((16, 40), label(kw), fill=(200, 200, 200), font=F13)
    d.text((16, 58), "rows: one pass of the loop, top = new tape.  columns: position on the tape.  black = oxide gone.", fill=(130, 130, 130), font=F10)
    ox, oy = 60, 90
    img.paste(hm, (ox, oy))
    for r, (t, st, sil, lvl) in enumerate(stats):
        y = oy + r * rowh
        if r % max(1, len(stats) // 10) == 0:
            d.text((8, y), "%d:%02d" % (t // 60, t % 60), fill=(150, 150, 150), font=F10)
            d.line([(ox - 6, y), (ox, y)], fill=(110, 110, 110))
        if st == 0 and r > 0:
            d.line([(ox, y), (ox + W, y)], fill=(90, 160, 255)); d.text((ox + W + 8, y - 5), "new tape", fill=(90, 160, 255), font=F10)
    # the two curves, row for row beside the map
    cx = ox + W + 60; cw = 240
    d.text((cx, oy - 18), "tape left (%)", fill=(240, 200, 120), font=F10)
    d.text((cx, oy + H + 6), "silent: 100%", fill=(120, 120, 120), font=F10); d.text((cx + cw - 64, oy + H + 6), "intact: 100%", fill=(120, 120, 120), font=F10)
    pts = [(cx + cw * (1 - s / 100.0), oy + r * rowh + rowh // 2) for r, (t, st, s, l) in enumerate(stats)]
    d.line([(cx, oy), (cx, oy + H)], fill=(60, 60, 60)); d.line([(cx + cw, oy), (cx + cw, oy + H)], fill=(60, 60, 60))
    d.line(pts, fill=(255, 190, 90), width=2)
    d.text((cx, oy + H + 24), "level of the tape (dB, thin line)", fill=(150, 150, 150), font=F10)
    lv = [(cx + cw * np.clip((l + 60) / 45.0, 0, 1), oy + r * rowh + rowh // 2) for r, (t, st, s, l) in enumerate(stats)]
    d.line(lv, fill=(90, 160, 255), width=1)
    first = next((r for r, (t, st, s, l) in enumerate(stats) if s > 50), None)
    if first is not None:
        d.text((cx + 6, oy + first * rowh), "half the tape\nis gone here", fill=(255, 255, 255), font=F10)
    img.save(out)
    print(out, img.size, "rows:", len(rows))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("settings", nargs="*")
    ap.add_argument("-o", "--out", default=str(ROOT / "out" / "disintegration_map.png"))
    ap.add_argument("--seed", type=int, default=3)
    ap.add_argument("--compare", default="")
    a = ap.parse_args()
    kw = dict(s.split("=", 1) for s in a.settings)
    if a.compare:
        key, vals = a.compare.split("=", 1)
        maps = []
        for v in vals.split(","):
            k2 = dict(kw); k2[key] = v
            life = int(k2.get("life", 10))
            rows = [r for r in run(a.seed, life * 60 + 5, **k2) if r[1] <= life * 60 + 5]
            maps.append((v, heat(rows, 300, 4)[0]))
        H = max(m.height for _, m in maps)
        img = Image.new("RGB", (len(maps) * 330 + 20, H + 100), (14, 14, 16)); d = ImageDraw.Draw(img)
        d.text((16, 12), f"OXIDE: {key.upper()}   /   {kw.get('life', 10)} min life", fill=(255, 190, 90), font=F20)
        for i, (v, m) in enumerate(maps):
            x = 16 + i * 330; img.paste(m, (x, 80)); d.text((x, 56), f"{key.upper()} {v}", fill=(255, 255, 255), font=F13)
        d.text((16, 36), "top = new tape, down = each pass of the loop.  black = oxide gone, bright = still loud.", fill=(130, 130, 130), font=F10)
        img.save(a.out); print(a.out, img.size); return
    single(kw, a.seed, a.out)

if __name__ == "__main__":
    main()
