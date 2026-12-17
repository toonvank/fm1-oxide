# OXIDE for the M-VAVE FM-1

A piano and a tape loop that wears out: Disintegration Loops meets Tim Hecker.

A piano plays itself (AUTO) or you play it (MANUAL). What is played goes onto a 3 to 8 second tape loop, and the loop
goes round and round: every pass loses highs and level, grows dropouts (holes in the oxide that stay holes) and clicks
(that come round again), and the pitch drifts. When the tape is dead a new one is recorded. After the tape come DIRT (a
crush and a push) and ROOM (a long reverb).

OXIDE is standalone firmware for the M-VAVE FM-1, built on the platform of
[fm1-dock](https://github.com/joakimeriksson/fm1-dock).

## Controls

| | |
|---|---|
| KNOB1 LIFE | minutes the tape lives (1..60) |
| KNOB2 WEAR | how hard it wears |
| KNOB3 DIRT | crush and push |
| KNOB4 ROOM | the reverb: mix and length together |
| SELECT | loop length 3.0..8.0 s (from the next tape) |
| ALGORITHM | scale (AUTO + 7 modes) |
| PRESETS | PIANO / PIANO+PAD / PAD / ORGAN |
| REC | what you play goes onto the tape: on / off (the REC lamp lights when it is going on) |
| PLAY | tape start / stop (the wear pauses while it is stopped) |
| SEQ | new tape (starts at the loop point; in MANUAL it is an empty tape) |
| ARP | AUTO (the piano composes) / MANUAL (only what you play) |
| LFO | freeze the wear |
| ENV | sustain pedal (a MIDI pedal, CC 64, works too) |
| SAVE | keep the settings |

The screen shows two reels turning with the tape, the tape band at the head with its holes going past, a strip of
the whole tape (white = playhead, blue = the two playback heads), and a word for every press and turn.

## Sounds

- **PIANO**: a physical model of a piano. A piano made from real recordings can be built in its place (below).
- **PIANO+PAD** and **PAD**: a pad of two slightly detuned saws through a low-pass filter, alone or with the piano.
- **ORGAN**: a pipe organ built from looped samples. It holds its notes, and in AUTO it plays long drones.

### A piano of your own

Put single piano notes in a folder, one recording per note, named by note (`C4.wav`, `F#3.wav`, `060.wav`), then run:

    tools/new_piano.sh FOLDER NAME [--match TEXT] [--exclude TEXT]

The notes can be in any format ffmpeg reads (wav, aif, flac, ogg, mp3). The pitch of every file is measured, so the
names only need to tell the notes apart. `--match` keeps only the files whose path contains the text (for example `mf`), and `--exclude` drops those
whose path contains it. The script cuts silence and rumble, builds the piano, runs the tests with it, and writes
`out/oxide_NAME.fwsc` and a demo, `out/demo_NAME_auto.mp3`. `out/oxide.fwsc` and `out/piano.bin` are left alone.

Two sets of recordings of a Steinway are included, soft and mezzo-forte:

    tools/new_piano.sh samples/iowa_pp iowa_pp
    tools/new_piano.sh samples/iowa_mf iowa_mf

## Build

You need:

- Python 3 with numpy, and ffmpeg.
- fm1-dock, cloned into `vendor/fm1-dock`:

      git clone https://github.com/joakimeriksson/fm1-dock.git vendor/fm1-dock

- JieLi's compiler for the FM-1's chip:

      sh vendor/fm1-dock/tools/get_toolchain.sh

- Three files of JieLi's AC79 SDK in `~/fw-AC79_AIoT_SDK` (another folder: set `AC79_SDK`): `cpu/wl82/tools/uboot.boot`,
  `cpu/wl82/tools/cfg_tool.bin` and `cpu/wl82/tools/cfg/eq_cfg_hw.bin`.

Then:

    ./build_chip.sh

writes the firmware, `out/oxide.fwsc`. It uses the piano in `out/piano.bin`, and builds the physical model first if
there is none. A different piano or file name:

    PIANO=out/piano_NAME.bin OUT=out/oxide_NAME.fwsc ./build_chip.sh

`ORGAN=none` builds a firmware with the piano only.

## Install

`out/oxide.fwsc` is installed like any other FM-1 firmware, for example with fm1-dock's `tools/fm1_install.py`. It
replaces the firmware on the unit, so back the unit up first, and it has to stay powered for the whole install. The
official firmware is restored with M-VAVE's FM1 Workbench.

## Tests

`tests/run_all.sh` builds the sound engine for a computer, in strict 32-bit floats, and runs the behaviour checks
(pitch, REC on and off, tape stop and go, the pedal, AUTO and MANUAL, a new tape, the organ, no clipping) and a
level sweep.

- `tests/render.c` renders a WAV with a scripted player.
- `tests/visualize.py` draws how a tape wears for any settings:
  `python3 tests/visualize.py life=10 wear=50 grit=25 space=45 -o out/map.png`
- `tests/make_screen_video.py` draws the module's screen as images or a video.

## License

GPL-3.0-only, see `LICENSE`. The piano recordings in `samples/` come from the University of Iowa Musical Instrument
Samples, which are free for any use.
