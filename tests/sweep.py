import subprocess, sys, wave, numpy as np
def run(label, secs, skip, **kw):
    args = ["./out/render", "out/c.wav", str(secs)] + [f"{k}={v}" for k, v in kw.items()]
    subprocess.run(args, stderr=subprocess.DEVNULL, check=True)
    w = wave.open("out/c.wav"); n = w.getnframes()
    x = np.frombuffer(w.readframes(n), dtype="<i2").reshape(-1, 2).astype(float) / 32768
    x = x[int(44100 * skip):]
    l, r = x[:, 0], x[:, 1]; mono = (l + r) / 2
    rms = np.sqrt((x ** 2).mean()) + 1e-12
    if not np.isfinite(x).all() or np.abs(x).max() >= 0.8 or min(l.std(), r.std()) < 0.0001:
        raise SystemExit(f"unsafe or silent stereo render: {label}")
    print("%-34s peak %.3f  rms %6.1f dB  corr %+.2f  mono loss %4.1f dB" % (
        label, np.abs(x).max(), 20 * np.log10(rms), np.corrcoef(l, r)[0, 1], -20 * np.log10(np.sqrt((mono ** 2).mean()) / rms + 1e-12)))
if __name__ == "__main__":
    for grit, space in [(0, 0), (0, 100), (100, 0), (25, 45), (100, 100)]:
        run(f"grit={grit} space={space}", 120, 15, life=10, seed=5, grit=grit, space=space)
    print("worst case, all scales (90 s, wear=100):")
    for sc in range(8):
        run(f"  scale={sc}", 90, 5, life=2, wear=100, grit=100, space=100, scale=sc, seed=11 + sc)
