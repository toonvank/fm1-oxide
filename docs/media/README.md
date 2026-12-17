# OXIDE in pictures

[![OXIDE demo](oxide-demo.gif)](oxide-demo.mp4)

*Click for the full film with sound (80 s, mp4).*

Everything here is made from the published firmware, the [v1.1 `oxide.fwsc`](https://github.com/toonvank/fm1-oxide/releases/tag/v1.1)
(sha256 `9c2cd7d5fd0b94c7e6671e408ef8df508f62129136d5948c700aeea48386e7a6`), running in the
[fm1-emu](https://github.com/joakimeriksson/fm1-emu) emulator, and from the real sound engine in `tests/`.
Nothing is filmed on a real unit, and the CPU figure on the screen is the emulator's, not the unit's.

## The unit

![OXIDE on the FM-1, emulated: a frozen tape and a chord under the fingers](hero.png)

A frozen tape (blue) with a chord held. SCL makes every key a triad, and the keys light up.

## The life of a tape

![Six screens of one tape: recording, wearing, frozen, worn out, a new tape](tape-life.png)

LIFE is turned down to 1 minute here, so a tape wears out while you watch. It goes up to 60.

## How a tape wears

![The disintegration map: one row per pass of the loop, black is oxide that is gone](disintegration-map.png)

One row per pass of the loop, one column per place on the tape. Black is oxide that is gone for good.

![Three tapes side by side: WEAR 20, 50 and 100](disintegration-compare.png)

The same tape with WEAR at 20, 50 and 100.

![Spectrogram of five minutes of one tape](spectrogram.png)

Five minutes of one tape, rendered by the sound engine: the highs fade away.

## Making them again

    tools/make_media.py --fwsc out/oxide.fwsc

runs the firmware in fm1-emu with a scripted player and a virtual camera, and draws the wear maps. It needs
fm1-emu built (`cargo build --release -p fm1-live` in `vendor/fm1-emu`), ffmpeg, and Python 3 with numpy and Pillow.
`--only film`, `--only stills` or `--only dsp` make one part. `social-preview.png` is for the repository's
social preview (Settings, then Social preview).
