# OXIDE for the M-VAVE FM-1

**Two tape loops that slowly forget what you played.** OXIDE is standalone firmware for the M-VAVE FM-1.

[![OXIDE Motion on the FM-1: two waveforms, turning reels and stereo meters as the piano freezes and reverses over a choir loop](docs/media/oxide-motion.gif)](docs/media/oxide-motion.mp4)

**[Watch with sound · 28 seconds](docs/media/oxide-motion.mp4)** · [Original vs. Motion](docs/media/oxide-motion-compare.mp4)

*Recorded in [fm1-emu](https://github.com/joakimeriksson/fm1-emu). Listen for the choir continuing when the piano reel stops. The last lap prints both tapes and the reverb onto A.*

[Build](#build) · [Install](#install) · [Dual tape](#dual-tape) · [Journey](#journey) · [Studio](#studio) · [Controls](#controls) · [Sounds](#sounds) · [Save a recording](#keep-a-tape)

> All things come undone.\
> How beautiful to come undone slowly,\
> to return a little less each time\
> and reveal a little more.

Play one of [14 instruments](#sounds), let AUTO write a phrase, or [load a recording](#loop-your-own-recording).
Each tape holds up to 16 seconds. With every pass the sound gets softer and darker. The pitch drifts.
A click returns in the same place. A hole opens in the middle of a chord and stays there.

Freeze one tape while the other wears away. Bounce them together to make room for a third part.
Or choose one of six [Journey scenes](#journey) and let OXIDE do the playing, slowing and bouncing.

## Playing OXIDE

Let AUTO record a phrase. When the loop has worn down to a sound you want to keep, press **LFO**.
The tape turns blue and keeps playing. Play over it freely, or press **REC** to overdub.
Press **LFO** again to resume the decay and restore the previous REC setting.

Press **SCL** once and play a single key. The other notes of the triad light up alongside it.
AUTO pulses the keys as it plays. Each playback head lights the notes again as it reaches their
recorded attacks, even in reverse. Quiet gaps stay dark. Pitches outside F3–G5 appear in a
nearby octave. Tap **GLO** to turn off the extra lights. Keys you press still light up.

For a long wash behind a clear piano, try **ROOM** around 40. Hold **GLO** and turn **ROOM**
to set **TAIL** to 22 seconds. Turn TAIL back down to zero to let ROOM choose the decay again.

## Dual tape

### Play the demo

1. Start with the default **7-second piano** on A. Hold **GLO** and tap **PLAY** to select B.
2. B starts as an empty **5-second choir** tape in A's opening key and scale. Tap **ARP** for
   AUTO, then **SEQ** to start a phrase at the next wrap. At normal speed the loops meet every 35 seconds.
3. Switch back to A with **GLO + PLAY**. Tap **LFO** to freeze its wear, then **FX** to reverse it.
   Tap **PLAY** to stop just the piano. Tap again to bring it back, then **LFO** to thaw it.
4. To keep the two takes separately, [save each over USB](#keep-a-tape) first. To make the mix
   heard at the end of the video, hold **HOME** and tap **REC twice**. The [wet bounce](#bounce-and-add-another-layer)
   takes one lap of A and clears B for another instrument.

**GLO + PLAY** changes which deck you control, leaving the other playing. The top line names
the selected deck. When the other deck has audio, the strip shows A above B, with the selected
waveform brighter. Each has its own sound, phrase, transport, recording, freeze, reverse,
length, stock, wear, lifetime and echo. **DIRT**, **ROOM**, **TAIL**, pedal and key lights
are shared. Hold **HOME** and turn **SELECT** for level or **PRESETS** for pan.

Each deck holds 8 seconds at 11.025 kHz or 16 seconds at half speed (LP). The two recordings
use 8-bit logarithmic storage with rounding-error feedback. **SAVE** remembers both sets
of controls, including levels and pan. The recordings last until power-off.
To keep a recording, [get the tape over USB](#keep-a-tape).

### Bounce and add another layer

1. Let both tapes finish their first pass. Select the deck whose **length** you want to keep.
2. Hold **GLO** and tap **REC**. Check the destination on screen. Tap **REC** again while
   holding **GLO** within four seconds to commit, or let the prompt expire to cancel.
3. The selected deck now holds the mix in MANUAL with REC off. Switch to the other deck to
   record a new part. **The two original takes cannot be separated after bouncing.**

Bounce prints one lap from the current positions, following each deck's direction and level.
The other tape repeats or is cut to fit, with a short fade at an uneven join. The result is
mono, before echo, pan and master effects. The destination keeps its pan, echo and freeze
setting, returns to full level and starts a fresh wear cycle. The reverb rings through the edit.

**Wet bounce:** hold **HOME** and tap **REC twice** instead. This takes one real lap, including
any slowdown. Keep both tapes running. During the print the destination fades to a direct head
to avoid reading its own freshly printed echoes. The other deck plays through its usual heads
and effects. OXIDE records the mono sum after DIRT, the ambient bed and ROOM. It keeps the
destination's length, direction and motor speed, clears its echo, print-through, splice and
granular mix, and frees the other tape. The live master effects remain on after printing.
Turn ROOM down afterwards to hear how much of the space is now part of the recording.

**Mirror:** hold **HOME** and tap **FX twice** to copy the selected recording to the other
deck facing the opposite direction. This overwrites the other tape. Both types of bounce,
Mirror and Journey use a four-second confirmation window; let it expire to cancel.

## Journey

1. Hold **HOME** and turn **ALGORITHM** to choose a scene. **HOME + KNOB1** sets the length
   of each stage (10–600 seconds, default 60). Try 10 seconds for a quick listen.
2. **Starting replaces both tapes.** Hold **GLO**, tap **ARP twice** within four seconds,
   then release. Changes arrive on the next wraps. No keys are needed.
3. Listen for a second voice on B, the motor slowing, a wet print onto A, a third voice on B
   and a second print. After the last wash the next chapter opens a fifth away. The display
   names the scene, movement and chapter. Stages wait for complete takes, so they can run long.
4. **GLO + ARP once** stops the conductor between prints. The current tapes keep playing.
   Finish any print before using the panel or transferring audio. A stopped or frozen tape
   pauses progression; mute, solo and a hard crossfade also prevent the automatic bounce.

| Scene | Opening → answer → return |
|---|---|
| BASINSKI | Piano → choir → cello, widening gaps and a melody that forgets notes |
| HECKER | Strings → organ → broken piano, heavy drive and a lower octave in the room |
| ENO | Tines → vibraphone → harp, a delayed answer and sympathetic resonance |
| CATHEDRAL | Organ → choir → bowl, suspended chords and a high octave in the room |
| ABANDONED | Broken piano → glass → music box, fragments and crinkled tape |
| WINTER | Felt piano → strings → cello, soft attacks and mist |

Journey changes the working settings. **SAVE** remembers those controls and the selected
scene and stage time. It does not start Journey automatically at power-on.

## Studio

Press **GLO + EDIT** to enter or leave. Turn **SELECT** to change page. Read the bottom two
rows left to right, then top to bottom, for the four knob assignments. **GLO + PLAY** switches
decks without closing the editor. PRESETS still changes the sound.

| Page | KNOB1 | KNOB2 | KNOB3 | KNOB4 |
|---|---|---|---|---|
| 1 MOTOR | Pitch 0 to −24 semitones | Wow | Flutter | Slip 0–100 cents flat |
| 2 OXIDE | Ghost | Bleed from the other deck | Print-through | Dissolve |
| 3 SCORE | Composition style | Density | Mutation | Tension |
| 4 MIX | Duck this deck | A/B crossfade | Background texture | Texture level |
| 5 SPACE | Shift | Smear | Far | Ring |

**Motor.** The first pass records at normal speed. Subsequent laps glide to the chosen
speed: −12 gives half speed and −24 quarter speed. SLIP is fine detuning. WOW and FLUTTER
add instability even to new tape. LIFE follows the distance travelled, so slow tapes age slowly.

**Oxide.** GHOST retains some of the previous lap on the next SEQ or AUTO replacement. BLEED
gradually prints a small share of the other deck onto this one, even with REC off. Try it on both
for a bounded feedback loop. LFO freeze protects the recording from bleed and erasure.
PRINT adds a faint advance copy. DISSOLVE crossfades into overlapping grains taken from changing
spots on the tape, sometimes backwards or an octave down.

**Score.** Choose an instrument and style, enable AUTO with **ARP** if needed, then tap **SEQ**.
ORIGINAL keeps the instrument's default phrase. SOLITUDE leaves long rests. MEMORY loses notes
on successive new takes and starts again. CANON on B answers A's generated notes in its key.
PROCESSION and SUSPENSION build groups of chords. STARS scatters high notes over a bass note.
FLOOD accelerates the entrances. FRACTURE shortens the repeats. STILLNESS sustains one chord.
DECEMBER uses a soft, uneven melody. DENSITY changes note count; MUTATE changes scale degrees
on later takes, and TENSION raises some notes one scale step. EDIT locks the variation.
These controls shape the ten new styles, not ORIGINAL or imported audio.

**Mix and space.** DUCK makes the selected deck recede when the other sounds. The other controls
on these two pages are shared. Crossfade left for A, right for B; the centre plays both at full
level. Choose RAIN, WIND, VINYL, HUM, HISS or FIRE and raise AIR. These are synthesized backgrounds.
SHIFT blends an octave down (negative) or up (positive) into the room send. SMEAR replaces the
direct signal with the wash. FAR darkens and recedes. RING excites two resonators tuned to A's
tonic and fifth. **GLO + LFO** holds the reverb already in the room; new playing stays outside
the held sound. Press again to let the room decay.

### Performance shortcuts

| Hold HOME and … | Action |
|---|---|
| Tap PLAY | Mute or unmute this deck without stopping it |
| Tap SEQ | Solo this deck or return to both |
| Hold LFO | Erase the part passing the write head. Release either button to stop |
| Turn KNOB2 | Monitor a short splice in 125 ms steps. Turn back to zero for the whole reel |
| Turn KNOB3 | Move the splice start, 0–99% of the tape |
| Turn KNOB4 | Set the level fade time up to 10 seconds, including mute and solo |

The green bar marks the splice. Both reels keep turning underneath it. Use LFO freeze to
preserve the underlying take. Splice, mute, solo and room hold are temporary. Releasing
the eraser stops further damage but does not restore what it erased.

## Keep a tape

Select the deck with **GLO + PLAY**, let its first pass finish and stop Journey if running.
In `python3 tools/tape_studio.py` click **Get tape from FM-1**. The take is saved in `out/takes/`
and is immediately available to audition or send back. Or use:

    python3 tools/tape.py --receive -o out/takes/memory-A.oxt
    python3 tools/tape.py out/takes/memory-A.oxt --send

Repeat for the other deck. Each `.oxt` holds a single mono recording in tape order, including
the damage and any printed effects. It does not store live controls, playback direction or an
unprinted room tail. During readback the tape keeps playing with writes and wear paused. If
the computer disconnects, the panel and write head resume after four seconds.

## Loop your own recording

**Once:** [install](#install) the standalone firmware built from this tree.

**For each loop:**

1. Connect the FM-1 to the computer with a USB data cable. Start it normally and leave OXIDE playing.
2. On Linux, run `python3 tools/tape_studio.py`. **Open** a song or video, set the start and length,
   then **Cut loop**. Or select a microphone or other computer input and press **Record input**.
3. **Listen to cut** to check the splice. Select A or B with **GLO + PLAY** on the FM-1.
   Click **Send to FM-1 via USB**. The cut replaces just the selected tape; the other keeps playing.
   Wait for **Playing on FM-1**. You can now unplug USB if the FM-1 stays powered.

Playback starts in MANUAL with REC and ECHO off. Set the decay with the FM-1 knobs.
Play over it, press **REC** to overdub, **LFO** to keep a moment, or **FX** to reverse.
If a transfer stops, resend or press **SEQ** to start blank.

The FM-1 sends its audio **out** to the computer. To get audio **in**, Tape Studio records or cuts
1–16 seconds and sends the clip over USB MIDI. Above 8 seconds, LP trades high frequencies for time.
Reopen a saved `.oxt` in `out/takes/` to resend it.
**Render & play** previews a minute of wear locally. Only the original cut goes to the FM-1.

Studio uses Python 3, GTK 4.10+ with PyGObject and Cairo, FFmpeg/ffplay, GCC for previews,
and `python-rtmidi` for USB transfer. For the command line:

    python3 tools/tape.py song.mp3 --start 42 --length 6 -o out/song.oxt
    python3 tools/tape.py out/song.oxt --preview out/bloom.wav --stock ferric --pattern bloom
    python3 tools/tape.py out/song.oxt --send
    python3 tools/tape.py --mic --length 12 --send

Use `--input NAME` for a specific PulseAudio/PipeWire source and `--port NAME` for a MIDI device.

## How it falls apart

Hold **GLO** to see all three settings. Turn the first three knobs while holding it.
Changes affect the current tape; holes already made stay there. **SAVE** remembers the choices.

| Knob | Choices |
|---|---|
| **LIFE** · stock | **CLASSIC** original OXIDE · **FERRIC** dark and hissy · **CHROME** brighter, quieter · **METAL** stable and slow to shed · **CRINKLE** bent pitch, heavy crackle |
| **WEAR** · pattern | **SCATTER** random dropouts · **MIST** fades and loses highs without clicks · **BLOOM** eight widening weak spots · **SPLICE** unravels from the join · **SHRED** rhythmic cuts |
| **DIRT** · timing | **NATURAL** accelerates · **STEADY** constant rate · **EARLY** heaviest loss first · **LATE** holds on, then collapses |

Try **FERRIC / BLOOM / STEADY** with LIFE at 1 minute to hear the same holes widen each pass.
To compare patterns on a saved take, run:

    ./tests/build_host.sh
    python3 tests/visualize.py clip=out/song.oxt life=2 --compare pattern=scatter,mist,bloom,splice,shred -o out/patterns.png

## Controls

| Control | Action |
|---|---|
| KNOB1 LIFE | Set tape lifetime from 1 to 60 minutes |
| KNOB2 WEAR | Set the amount of damage per pass |
| KNOB3 DIRT | Add drive and sample rate reduction |
| KNOB4 ROOM | Set reverb mix and automatic decay. Zero is dry |
| GLO + ROOM | Set a separate nominal decay of 1–40 seconds, or zero for AUTO |
| GLO + SELECT | Blend the centered loop with the split stereo repeats. ECHO OFF plays once per pass, 100 gives the original two heads |
| SELECT | Next loop: 3–16 seconds in half-second steps. LP above 8 seconds |
| ALGORITHM | Choose AUTO or one of seven scales |
| GLO + ALGORITHM | Choose the tonic from C through B, or AUTO to follow the tape |
| PRESETS | Choose one of the [fourteen sounds](#sounds) for live keys and the next AUTO tape |
| GLO + PLAY | Switch between A and B |
| GLO + EDIT | Open or close [Studio](#studio). SELECT changes pages; KNOB1–4 edit the four values |
| GLO + LFO | Hold or release the shared reverb tail |
| GLO + REC twice | Dry bounce onto the selected tape, freeing the other |
| HOME + REC twice | Wet bounce through DIRT and ROOM, freeing the other tape |
| HOME + FX twice | Mirror the selected take onto the other deck in reverse, overwriting it |
| HOME + ALGORITHM / KNOB1 | Choose a [Journey](#journey) scene / set stage duration |
| GLO + ARP | Twice to start Journey and replace both tapes; once to stop between prints |
| HOME + SELECT | Selected tape level, 0–100 |
| HOME + PRESETS | Selected tape pan, left to right |
| SCL | Cycle through single notes, triads, sevenths and open triads |
| GLO | Toggle the generated note and tape lights |
| REC | Toggle recording of live notes. The lamp brightens when you play |
| PLAY | Stop or restart the tape. Live keys still work |
| SEQ | Queue a new tape at the next wrap. Press again while SEQ is lit to cancel |
| ARP | Switch between AUTO and MANUAL |
| LFO | Freeze or thaw the tape. During the first pass, freezing takes effect at the wrap |
| EDIT | Lock the AUTO phrase for future tapes, or unlock it |
| FX | Reverse both playback heads. Recording continues forward |
| ENV | Toggle sustain. MIDI CC 64 also works |
| HOME (hold) | Show deck and scene settings. See [performance shortcuts](#performance-shortcuts) for mute, solo, splice and erase |
| OCT− / OCT+ | Shift the keyboard down or up an octave |
| SAVE | Save settings including echo, lights, voicing, tonic and decay |

Chords work on the panel and over MIDI. Out-of-scale triggers move down to the nearest scale note.
With AUTO key and scale, chords follow the current phrase. A fresh MANUAL tape defaults to C major.
The open voicing lifts the middle note of a triad by an octave. Scale and tonic changes affect new
chords immediately and the composer on the next tape.

The strip shows the white recording head and the active playback heads. Only AUTO replaces an expired
tape automatically. While **SEQ** is lit, tap it again to keep the current tape, even when stopped.
Once the loop wraps and recording begins, the old tape cannot be recovered. A new MANUAL tape
starts blank unless GHOST or BLEED brings audio across. Cancelling SEQ leaves automatic LIFE expiry in effect. **SAVE** keeps the controls across
restarts. The recording itself lives in RAM.

### Reading the moving tape

[![Side-by-side emulator capture: original reels on the left and Motion's rotating spokes, moving tape and meters on the right](docs/media/oxide-motion-compare.gif)](docs/media/oxide-motion-compare.mp4)

[Watch the comparison with sound](docs/media/oxide-motion-compare.mp4) · The same panel gestures drive both builds.
In the emulator the reels went from about 10 updates per second to 24–25.

The reels follow the selected tape's speed and playback direction. The smaller reel spins faster.
Press PLAY to see the tape slacken as it coasts to a stop. The two meters beside the play symbol
follow the stereo output, including the other deck and the room tail. Ice blue means wear is
frozen, not that playback has stopped. During a wet bounce the red line follows the actual
print head and the red window between the reels fills over one lap.

## Sounds

Turn **PRESETS** and play a key to audition a sound. Held notes keep their original sound.
To hear AUTO play the new instrument, tap **SEQ** and wait for the next wrap. To layer two
instruments instead, leave the current tape running, turn on **REC** and play over it.
**SAVE** remembers the selected sound.

- **PIANO** uses the soft Iowa Steinway in the demo. Local builds also support the physical model and your own recordings.
- **ORGAN**: a pipe organ built from looped samples. It holds its notes, and in AUTO it plays long drones.
- **TINES**: electric piano with a bell-like strike that gets brighter as you play harder.
- **VIBES**: a ringing vibraphone with a gentle tremolo. Like TINES, it plays a phrase and a quieter reply in AUTO.
- **HARP**: a plucked string with a bright attack and a softer tail.
- **MUSIC BOX**: short metallic plucks. It plays the HARP broken chords an octave higher in AUTO.
- **STRINGS**: two slightly detuned bows, swelling into a chord.
- **CHOIR**: two overlapping vowel sounds that change with the register.
- **REEDS**: a hollow, pulsing reed tone with a quick attack.
- **GLASS**: a slow glassy drone with a high ringing overtone.
- **CELLO**: a dark bowed tone one octave below the key.
- **BOWL**: a long bronze ring and an inharmonic rim strike.
- **FELT**: a softer, filtered variation on the installed piano.
- **BROKEN**: the same piano with uneven tuning, dynamics and tone from key to key.

STRINGS through CELLO build sustained chords one note at a time in the original AUTO style.
TINES through BOWL are synthesized on the FM-1. No extra sample packs are needed.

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
to the effects as well as the tape (11.025 kHz, half that in LP). The original 11.025 kHz one-shot format is
available by omitting `HQ=1`.

Try the two included Steinway dynamics with separate output names.

    HQ=1 tools/new_piano.sh samples/iowa_pp soft
    HQ=1 tools/new_piano.sh samples/iowa_mf medium

## The life of a tape

![Six screens of one tape: recording, wearing, frozen, worn out, a new tape](docs/media/tape-life.png)

These [v1.1 screens](docs/media/README.md#v11-archive) show one tape with LIFE turned down to 1 minute.
LIFE goes up to 60 minutes. In the maps below, black is
oxide that is gone for good.

![The disintegration map: one row per pass of the loop, one column per place on the tape](docs/media/disintegration-map.png)

![Three tapes side by side: WEAR 20, 50 and 100](docs/media/disintegration-compare.png)

![Spectrogram of five minutes of one tape: the highs fade away](docs/media/spectrogram.png)

All the pictures, and how to make them again: [docs/media](docs/media/README.md).

## Build

`oxide/standalone.c` runs directly on the FM-1. The drivers and USB recovery loader are in
`firmware/`, and the build and installer are in `tools/`. The build links one instrument
and places the sample banks directly after its code in flash.

You need:

- Python 3.9+ with NumPy. FFmpeg is needed to prepare your own recordings.
- JieLi's compiler for the FM-1's chip:

      sh tools/get_toolchain.sh

- Three files of JieLi's AC79 SDK in `~/fw-AC79_AIoT_SDK` (another folder: set `AC79_SDK`): `cpu/wl82/tools/uboot.boot`,
  `cpu/wl82/tools/cfg_tool.bin` and `cpu/wl82/tools/cfg/eq_cfg_hw.bin`.

To build the release piano without overwriting an existing bank, run

    python3 tools/make_hq_piano.py samples/iowa_pp -o out/piano_iowa_hq.bin
    PIANO=out/piano_iowa_hq.bin ./build_chip.sh

The firmware lands in `out/oxide.fwsc`. Running `./build_chip.sh` alone uses `out/piano.bin` and
builds the physical model if the file is absent. To choose another piano or output name, use

    PIANO=out/piano_NAME.bin OUT=out/oxide_NAME.fwsc ./build_chip.sh

`ORGAN=none` omits the pipe organ. PRESETS skips missing banks.

## Install

Install `out/oxide.fwsc` once, like any other FM-1 firmware. This replaces the existing firmware.
Back up first and keep the unit powered and connected until it restarts. With `mido` and
`python-rtmidi` installed, connect the FM-1 by USB and run:

    python3 tools/fm1_install.py out/oxide.fwsc

The installer checks the package and asks before writing. After restart the USB device is
**FM-1 OXIDE**. Use Tape Studio for subsequent clips. The official firmware can be restored
with M-VAVE's FM1 Workbench.

For USB recovery, hold **OCT−** while powering on until **OXIDE USB RESCUE** appears.
Run the same installer command. Rescue starts the updater without starting the audio engine.

## Tests

Run `./tests/run_all.sh` with GCC, Python 3 and NumPy. It checks the
transport, frozen samples, chords, key lights, settings, banks and stereo audio, then sweeps levels
across the scales. Set `PIANO=out/piano_soft.bin` to test another bank.

With Pillow installed and `fm1-live` built in `vendor/fm1-emu/target/release`, run
`python3 tests/emu_smoke.py out/oxide.fwsc` for a strict boot and playback check.
Use `--piano-only` on the smoke test for builds made with `ORGAN=none`.
`python3 tests/emu_tape.py out/oxide.fwsc` checks the package, normal and rescue handshakes, clip transfer and readback with retries
over emulated USB MIDI and the pitch of two loops captured over USB audio. The panel image and captures
go into `out/emu/` under the firmware name.

- `tests/render.c` renders a WAV with a scripted player.
- `./tests/cpu_estimate.sh` compares render times on your computer using the selected piano bank.
- `tests/visualize.py` draws how a tape wears for any settings:
  `python3 tests/visualize.py life=10 wear=50 grit=25 space=45 -o out/map.png`
- `tests/make_screen_video.py` draws OXIDE's screen as images or a video.

## License

GPL-3.0-only, see [LICENSE](LICENSE). See [Credits and licenses](LICENSING.md) for the FM-1 platform,
tools, font, SDK and recordings.
