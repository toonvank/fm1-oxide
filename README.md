# OXIDE for the M-VAVE FM-1

A piano and a tape loop that wears out: Disintegration Loops meets Tim Hecker.

A piano plays itself (AUTO) or you play it (MANUAL). What is played goes onto a 3 to 8 second tape loop, and the loop
goes round and round: every pass loses highs and level, grows dropouts (holes in the oxide that stay holes) and clicks
(that come round again), and the pitch drifts. When the tape is dead a new one is recorded. After the tape come DIRT (a
crush and a push) and ROOM (a long reverb).

OXIDE is standalone firmware for the M-VAVE FM-1, built on the platform of
[fm1-dock](https://github.com/joakimeriksson/fm1-dock).

[![OXIDE running in the FM-1 emulator: the tape wears, freezes, plays backwards and starts again](docs/media/oxide-demo.gif)](docs/media/oxide-demo.mp4)

*Click for the full film with sound (80 s). Recorded in the [fm1-emu](https://github.com/joakimeriksson/fm1-emu) emulator with the v1.1 firmware, not on a real unit.*

![OXIDE on the FM-1, emulated: a frozen (blue) tape and a chord under the fingers](docs/media/hero.png)

## Playing OXIDE

Let AUTO record a phrase. When the loop has worn down to a sound you want to keep, press **LFO**.
The tape turns blue and keeps playing. Play over it freely, or press **REC** to overdub.
Press **LFO** again to resume the decay and restore the previous REC setting.

Press **SCL** once and play a single key. The other notes of the triad light up alongside it.
AUTO pulses the keys as it plays. Each playback head lights the notes again as it reaches their
recorded attacks, even in reverse. Quiet gaps stay dark. Pitches outside F3–G5 appear in a
nearby octave. Tap **GLO** to turn off the extra lights. The dock still lights the keys you press.

For a long wash behind a clear piano, try **ROOM** around 40. Hold **GLO** and turn **ROOM**
to set **TAIL** to 22 seconds. Turn TAIL back down to zero to let ROOM choose the decay again.

## Controls

| Control | Action |
|---|---|
| KNOB1 LIFE | Set tape lifetime from 1 to 60 minutes |
| KNOB2 WEAR | Set the amount of damage per pass |
| KNOB3 DIRT | Add drive and sample rate reduction |
| KNOB4 ROOM | Set reverb mix and automatic decay. Zero is dry |
| GLO + ROOM | Set a separate nominal decay of 1–40 seconds, or zero for AUTO |
| GLO + SELECT | Blend the centered loop with the split stereo repeats. ECHO OFF plays once per pass, 100 gives the original two heads |
| SELECT | Set the next loop length from 3 to 8 seconds in half-second steps |
| ALGORITHM | Choose AUTO or one of seven scales |
| GLO + ALGORITHM | Choose the tonic from C through B, or AUTO to follow the tape |
| PRESETS | Select PIANO, PIANO+PAD, PAD or ORGAN |
| SCL | Cycle through single notes, triads, sevenths and open triads |
| GLO | Toggle the generated note and tape lights |
| REC | Toggle recording of live notes. The lamp brightens when you play |
| PLAY | Stop or restart the tape. Live keys still work |
| SEQ | Start a new tape at the next wrap. In MANUAL the new tape starts blank |
| ARP | Switch between AUTO and MANUAL |
| LFO | Freeze or thaw the tape. During the first pass, freezing takes effect at the wrap |
| EDIT | Lock the AUTO phrase for future tapes, or unlock it |
| FX | Reverse both playback heads. Recording continues forward |
| ENV | Toggle sustain. MIDI CC 64 also works |
| SAVE | Save settings including echo, lights, voicing, tonic and decay |

Chords work on the panel and over MIDI. Out-of-scale triggers move down to the nearest scale note.
With AUTO key and scale, chords follow the current phrase. A fresh MANUAL tape defaults to C major.
The open voicing lifts the middle note of a triad by an octave. Scale and tonic changes affect new
chords immediately and the composer on the next tape.

The strip shows the white recording head and the active playback heads. Only AUTO replaces an expired
tape automatically. **SEQ** explicitly replaces even a frozen tape. **SAVE** keeps the controls across
restarts. The recording itself lives in RAM.

## Sounds

- **PIANO** uses the soft Iowa Steinway in the v1.1 release. Local builds also support the physical model and your own recordings.
- **PIANO+PAD** and **PAD**: a pad of two slightly detuned saws through a low-pass filter, alone or with the piano.
- **ORGAN**: a pipe organ built from looped samples. It holds its notes, and in AUTO it plays long drones.

### A piano of your own

Put single piano notes in a folder, one recording per note, named by note (`C4.wav`, `F#3.wav`, `060.wav`), then run:

    tools/new_piano.sh FOLDER NAME [--match TEXT] [--exclude TEXT]

The notes can be in any format ffmpeg reads (wav, aif, flac, ogg, mp3). The pitch of every file is measured, so the
names only need to tell the notes apart. `--match` keeps only the files whose path contains the text (for example `mf`), and `--exclude` drops those
whose path contains it. The script cuts silence and rumble, builds the piano, runs the tests with it, and writes
`out/oxide_NAME.fwsc` and a demo, `out/demo_NAME_auto.mp3`. `out/oxide.fwsc` and `out/piano.bin` are left alone.

For more detail in the attack, use `HQ=1` with clean recordings at least 2.5 seconds long.
This builds a 22.05 kHz piano with a crossfaded, decaying sustain loop. With nine notes the
bank holds about 1.77 seconds of each recording before it loops. The live piano goes directly
to the effects as well as the 11.025 kHz tape. The original 11.025 kHz one-shot format is
available by omitting `HQ=1`.

Try the two included Steinway dynamics with separate output names.

    HQ=1 tools/new_piano.sh samples/iowa_pp soft
    HQ=1 tools/new_piano.sh samples/iowa_mf medium

## The life of a tape

![Six screens of one tape: recording, wearing, frozen, worn out, a new tape](docs/media/tape-life.png)

LIFE is turned down to 1 minute here, so a tape wears out while you watch. It goes up to 60. In the maps below, black is
oxide that is gone for good.

![The disintegration map: one row per pass of the loop, one column per place on the tape](docs/media/disintegration-map.png)

![Three tapes side by side: WEAR 20, 50 and 100](docs/media/disintegration-compare.png)

![Spectrogram of five minutes of one tape: the highs fade away](docs/media/spectrogram.png)

All the pictures, and how to make them again: [docs/media](docs/media/README.md).

## Build

You need:

- Python 3 with numpy, and ffmpeg.
- fm1-dock, cloned into `vendor/fm1-dock`:

      git clone https://github.com/joakimeriksson/fm1-dock.git vendor/fm1-dock
      git -C vendor/fm1-dock checkout a974eb90c70e61f4ef827a57219da0c4282c984d

- JieLi's compiler for the FM-1's chip:

      sh vendor/fm1-dock/tools/get_toolchain.sh

- Three files of JieLi's AC79 SDK in `~/fw-AC79_AIoT_SDK` (another folder: set `AC79_SDK`): `cpu/wl82/tools/uboot.boot`,
  `cpu/wl82/tools/cfg_tool.bin` and `cpu/wl82/tools/cfg/eq_cfg_hw.bin`.

To build the release piano without overwriting an existing bank, run

    python3 tools/make_hq_piano.py samples/iowa_pp -o out/piano_iowa_hq.bin
    PIANO=out/piano_iowa_hq.bin ./build_chip.sh

The firmware lands in `out/oxide.fwsc`. Running `./build_chip.sh` alone uses `out/piano.bin` and
builds the physical model if the file is absent. To choose another piano or output name, use

    PIANO=out/piano_NAME.bin OUT=out/oxide_NAME.fwsc ./build_chip.sh

`ORGAN=none` builds a firmware with the piano only.

## Install

`out/oxide.fwsc` is installed like any other FM-1 firmware, for example with fm1-dock's `tools/fm1_install.py`. It
replaces the firmware on the unit, so back the unit up first, and it has to stay powered for the whole install. The
official firmware is restored with M-VAVE's FM1 Workbench.

## Tests

Run `./tests/run_all.sh` with GCC, Python 3, NumPy and the dock headers available. It checks the
transport, frozen samples, chords, key lights, settings, banks and stereo audio, then sweeps levels
across the scales. Set `PIANO=out/piano_soft.bin` to test another bank.

With Pillow installed and `fm1-live` built in `vendor/fm1-emu/target/release`, run
`python3 tests/emu_smoke.py out/oxide.fwsc` for a strict boot and playback check.
Use `--piano-only` for builds made with `ORGAN=none`. The final panel image, capture and statistics
go into `out/emu/` under the firmware name.

- `tests/render.c` renders a WAV with a scripted player.
- `tests/visualize.py` draws how a tape wears for any settings:
  `python3 tests/visualize.py life=10 wear=50 grit=25 space=45 -o out/map.png`
- `tests/make_screen_video.py` draws the module's screen as images or a video.

## License

GPL-3.0-only, see `LICENSE`. The piano recordings in `samples/` come from the University of Iowa Musical Instrument
Samples, which are free for any use.
