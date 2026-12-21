# OXIDE in pictures

## Tutorial

[![OXIDE tutorial](oxide-tutorial.gif)](https://toonvank.github.io/fm1-oxide/tutorial/)

[Full tutorial with sound · 2:45](https://toonvank.github.io/fm1-oxide/tutorial/). The v1.4 release firmware in fm1-emu, played by a script
that follows the README. Remake it with `tools/make_tutorial.py` (`--chapters` prints YouTube chapter markers).

## Motion

[![The FM-1 playing two loops in OXIDE Motion](oxide-motion.gif)](https://toonvank.github.io/fm1-oxide/media/oxide-motion.mp4)

[Full panel with sound · 28 s](https://toonvank.github.io/fm1-oxide/media/oxide-motion.mp4) · [Original vs. Motion · 28 s](https://toonvank.github.io/fm1-oxide/media/oxide-motion-compare.mp4)

The [fm1-emu](https://github.com/joakimeriksson/fm1-emu) capture follows a piano on A and a choir on B.
At **0:08** the piano freezes, at **0:10** it reverses, and at **0:12** its motor coasts to a stop.
At **0:18** a wet bounce begins. Watch the red print head travel backwards as the two tapes become one.

[![Original and Motion transports running side by side](oxide-motion-compare.gif)](https://toonvank.github.io/fm1-oxide/media/oxide-motion-compare.mp4)

Both builds received the same timed controls. AUTO generated a different phrase in each run.
The comparison uses Motion's stereo audio. The GIFs are silent excerpts at 25 frames per second.
The Motion firmware used for these captures has SHA-256
`ee9640b654b0d319e41c60d100f09e61ae53e8e4e0bf3288fe8a789cba37b0d9`.

## v1.1 archive

[![OXIDE demo](oxide-demo.gif)](https://toonvank.github.io/fm1-oxide/media/oxide-demo.mp4)

*Click for the full film with sound (80 s, mp4).*

The original film and stills below use the published [v1.1 `oxide.fwsc`](https://github.com/toonvank/fm1-oxide/releases/tag/v1.1)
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

## Recreating the archive

    tools/make_media.py --fwsc out/oxide.fwsc

runs the firmware in fm1-emu with a scripted player and a virtual camera, and draws the wear maps. It needs
fm1-emu built (`cargo build --release -p fm1-live` in `vendor/fm1-emu`), ffmpeg, and Python 3 with numpy and Pillow.
`--only film`, `--only stills` or `--only dsp` make one part. `social-preview.png` is for the repository's
social preview (Settings, then Social preview).
