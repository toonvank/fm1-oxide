# OXIDE for the M-VAVE FM-1

[![Try in browser](docs/media/try.svg)][emu]
[![Install on FM-1](docs/media/install.svg)][installer]

**[First loop in 30 seconds](#playing-oxide)** · [Video tutorial](https://toonvank.github.io/fm1-oxide/tutorial/) · [Download firmware](https://github.com/toonvank/fm1-oxide/releases/download/v1.4/oxide.fwsc) · [Android companion](#android) · [Release notes](https://github.com/toonvank/fm1-oxide/releases/tag/v1.4)

**[New in v1.4: HOME menu, larger text and backlit buttons](#home-menu)**

**Next, in v1.5:** tap **GLO** to switch between tapes A and B, choose [Clean sound](#clean-sound) for loops
without hiss or wear, and play chords on both tapes without dropouts. [Build it](#build) to try it now.

[emu]: https://joakimeriksson.github.io/fm1-emu/?package=https%3A%2F%2Ftoonvank.github.io%2Ffm1-oxide%2Foxide.fwsc&name=OXIDE%20v1.4#play
[installer]: https://toonvank.github.io/fm1-oxide/install/

**Two tape loops that slowly forget what you played.** OXIDE is standalone firmware for the M-VAVE FM-1.

[![OXIDE Motion on the FM-1: two waveforms, turning reels and stereo meters as the piano freezes and reverses over a choir loop](docs/media/oxide-motion.gif)](https://toonvank.github.io/fm1-oxide/media/oxide-motion.mp4)

**[Watch with sound · 28 seconds](https://toonvank.github.io/fm1-oxide/media/oxide-motion.mp4)** · [Original vs. Motion](https://toonvank.github.io/fm1-oxide/media/oxide-motion-compare.mp4)

*Recorded in [fm1-emu](https://github.com/joakimeriksson/fm1-emu). Listen for the choir continuing when the piano reel stops. The last lap prints both tapes and the reverb onto A.*

[Build](#build) · [Install](#install) · [Dual tape](#dual-tape) · [Journey](#journey) · [Studio](#studio) · [Android](#android) · [Controls](#controls) · [Sounds](#sounds) · [Save a recording](#keep-a-tape)

> All things come undone.\
> How beautiful to come undone slowly,\
> to return a little less each time\
> and reveal a little more.

Play one of [14 instruments](#sounds), let AUTO write a phrase, or [load a recording](#loop-your-own-recording).
Each tape holds up to 16 seconds. With every pass the sound gets softer and darker. The pitch drifts.
A click returns in the same place. A hole opens in the middle of a chord and stays there.

Freeze one tape while the other wears away. Bounce them together to make room for a third part.
Or let [Journey](#journey) do the playing, slowing and bouncing. In [Endless](#endless),
an opening phrase keeps finding its way back through different instruments.

## Playing OXIDE

[![Tutorial: the FM-1 panel with the pressed control ringed, a chapter list and a caption for each step](docs/media/oxide-tutorial.gif)](https://toonvank.github.io/fm1-oxide/tutorial/)

**[Watch the tutorial with sound · 2:45](https://toonvank.github.io/fm1-oxide/tutorial/)**: eight steps, from switching on to
bouncing two tapes. The control being used is ringed on the panel and every step is captioned.
Chapters: 0:00 listen · 0:10 LIFE and WEAR · 0:23 freeze · 0:29 play over the loop ·
0:57 record a layer · 1:15 a second tape · 1:41 HOME menu · 2:08 bounce and keep.
*Recorded in fm1-emu running the v1.4 release; made by `tools/make_tutorial.py`.*

**Your first loop, no button combinations.** Open [OXIDE in FM-1 Emulator][emu]
and press **Start**, or switch on the FM-1. The emulator runs the same v1.4 firmware.

1. **Listen.** With factory settings, a piano plays for seven seconds on tape A, then repeats.
2. **Keep the sound.** Tap **LFO**. The tape turns blue. It keeps playing but stops wearing out and recording.
3. **Play over it.** Turn **PRESETS** to choose a sound. Play the keys or use `A W S E D F T G Y H U J K` in the browser. The piano stays on tape.
4. **Try it backwards.** Tap **FX** to reverse the loop, then tap it again to go forward.

**What next?** Tap **REC** to add your playing to the frozen loop. Tap **LFO**
again to resume wear and restore the previous REC setting. **PLAY** pauses just
the selected tape. **HOME → Tape → Stop all** stops everything. **SAVE** remembers settings;
[export a tape](#keep-a-tape) to keep the audio after power-off.

Press **SCL** once and play a single key. The other notes of the triad light up alongside it.
AUTO pulses the keys as it plays. Each playback head lights the notes again as it reaches their
recorded attacks, even in reverse. Quiet gaps stay dark. Pitches outside F3–G5 appear in a
nearby octave. **HOME → Keys & Auto → Key lights off** hides them. Keys you press still light up.

For a long wash behind a clear piano, try **ROOM** around 40. Open **HOME → Studio knobs**,
turn **SELECT** to **Loop & FX** and set **K4 Tail** to 22 seconds. Turn it back down to zero
to let ROOM choose the decay again.

### HOME menu

**Tap HOME. Turn SELECT to browse. Press OCT+ to open or choose, OCT− to go back.**
Tap HOME to exit. Both tapes keep running while you browse. The octave buttons
change pitch again when you return to playing.

[![OXIDE screens: HOME pages, recording and erasing, and confirmation before clearing tape A](docs/media/oxide-home.png)][emu]

- **Tape → Switch to tape B.** Play a few notes while the piano on A keeps looping.
  Tapping **GLO** does the same. **Clean sound** removes [hiss and wear](#clean-sound) from both tapes.
  **Freeze tape** pauses wear and recording. **Stop all** silences both tapes.
- **Record / erase → Clear tape.** Check the tape letter, then press **OCT+** again
  within four seconds to start blank. **OCT−** or **HOME** cancels. To rub out just
  part of the recording, choose **Erase section**, then hold **OCT+** while it passes.
  **Save settings** keeps your controls; use [USB export](#keep-a-tape) for audio.
- **Studio knobs.** Turn **SELECT** to change pages, **K1–K4** to adjust the four
  labelled values and **HOME** to exit. See [all eleven pages](#studio).
- **Keys & Auto.** Choose a chord, sustain notes, lock a phrase or start Journey.
- **Mix & effects.** Mute, solo, change the playback sound or hold the reverb.
- **Copy / combine.** Mirror a recording or merge both tapes with or without effects.

All **14 panel buttons** glow in the dark. Active controls light up more brightly.
**GLO** is bright while you are on tape B. **ENV** always controls
sustain, even with HOME held. **EDIT** locks the phrase. Hold **HOME** or **GLO**
to see optional shortcuts.

## Dual tape

### Play the demo

1. Start with the default **7-second piano** on A. Tap **GLO** to select B.
2. B starts as an empty **5-second choir** tape in A's opening key and scale. Tap **ARP** for
   AUTO, then **SEQ** to start a phrase at the next wrap. At normal speed the loops meet every 35 seconds.
3. Tap **GLO** to go back to A. Tap **LFO** to freeze its wear, then **FX** to reverse it.
   Tap **PLAY** to stop just the piano. Tap again to bring it back, then **LFO** to thaw it.
4. To keep the two takes separately, [save each over USB](#keep-a-tape) first. To make the mix
   heard at the end of the video, hold **HOME** and tap **REC twice**. The [wet bounce](#bounce-and-add-another-layer)
   takes one lap of A and clears B for another instrument.

**Tapping GLO** changes which deck you control, leaving the other playing. Holding GLO and
tapping PLAY still works. The top line names
the selected deck. When the other deck has audio, the strip shows A above B, with the selected
waveform brighter. Each has its own sound, phrase, transport, recording, freeze, reverse,
length, stock, wear, lifetime and echo. **DIRT**, **ROOM**, **TAIL**, pedal and key lights
are shared. Hold **HOME** and turn **SELECT** for tape playback level or **PRESETS** for pan.

**To add a quiet part over a loud loop**, choose CHOIR with **PRESETS**. Hold **GLO** and
turn **PRESETS** down to 25. Turn **REC** on and play. The choir goes onto the tape at
quarter level. Switch back to PIANO and its own level returns. Turning either input down
later leaves the recorded layers alone. The red **IN** meter shows what is going to tape,
the blue **TP** meter shows tape playback, and the two bars between the reels show stereo output.

**To stop everything**, hold **HOME** and tap **ARP**. Both tapes stop in place. Journey,
AUTO, queued replacements, held notes, room tails and background sound stop too. A print
already underway finishes silently. Tap **PLAY** to restart the selected tape in MANUAL.
**To start blank**, choose **HOME → Record / erase → Clear tape**. Check the deck
letter and press **OCT+** again within four seconds. Only that deck clears, with REC on and BLEED off.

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

### Tape personalities

Hold **HOME** and tap **EDIT** to cycle the selected tape's playback sound. **HOME + SCL**
returns to PLAIN. Try it on an imported clip or a finished loop. The head keeps moving and
the other deck keeps its own sound. Ordinary wear, recording and AUTO replacement still run;
tap **LFO** to freeze a finished take while listening. **SAVE** remembers a personality per deck.

| Personality | What you hear |
|---|---|
| BASINSKI | Seven gaps that widen as the tape ages |
| HECKER | Saturation that grows stronger with age |
| ENO | A gently drifting stereo answer |
| CATHEDRAL | Four staggered reflections feeding the room |
| VHS | Pitch wobble with brief tracking dips |
| WALKMAN | Soft compression and flutter |
| ARCHIVE | Dust, crackle and rolled-off highs |
| UNDERWATER | Slow pitch bends behind a low-pass filter |

These are playback effects. USB export and dry bounce use the underlying recording.
For a wet print, put the personality on the **source** deck: the destination switches
to its direct head during the print. Journey below is a separate performance that replaces both tapes.

## Journey

1. Hold **HOME** and turn **ALGORITHM** to choose a scene. **HOME + KNOB1** sets the length
   of each stage (10–600 seconds, default 60). Try 10 seconds for a quick listen.
2. **Starting replaces both tapes.** Hold **GLO**, tap **ARP twice** within four seconds,
   then release. Changes arrive on the next wraps. No keys are needed.
3. In the six scenes below, listen for a second voice on B, the motor slowing, a wet print
   onto A, a third voice on B and a second print. After the last wash the next chapter opens
   a fifth away. The display names the scene, movement and chapter. Stages wait for complete
   takes, so they can run long.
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

### Endless

[Listen to two chapters · 5:52](https://github.com/toonvank/fm1-oxide/releases/download/v1.3/oxide-endless.mp3)
· [Opening phrase and two returns · 24 seconds](https://github.com/toonvank/fm1-oxide/releases/download/v1.3/oxide-endless-refrains.wav)

The seventh Journey scene changes **one tape at a time**. The other plays through the
change. Each chapter opens with a variation on the first phrase, moves through a duet,
then returns to the opening notes on piano or felt piano. The next chapter borrows a
different set of instruments from the six scenes above. There are no automatic bounces.

1. For a personal theme, play a short melody on **A** with REC on. Try **C4, G4, B♭4,
   F4, E♭4, D4, G3** over seven seconds, leaving space before the last note. Otherwise let AUTO
   play, or start with empty tapes for a four-note theme. OXIDE remembers up to eight
   note entrances, not a copy of the sound. Imported audio isn't transcribed.
2. Hold **HOME** and turn **ALGORITHM** to **ENDLESS**. Set **HOME + KNOB1** to 10 seconds
   for quick changes. **Both recordings will be replaced over time.** Hold **GLO** and
   tap **ARP twice** within four seconds to start.
3. Watch the bottom line for the chapter, deck and movement. **NEXT** means the change
   is queued for that deck's wrap. Once both tapes finish recording, the countdown shows
   how long they'll play together before the next change is queued.
4. Stop a motor with **PLAY** or freeze a deck with **LFO** to pause the conductor,
   including a queued change. Restart or thaw to resume. **SEQ** while lit cancels the
   queued change and ends Endless, even if you're looking at the other deck.
5. Tap **ARP** once, with or without **GLO**, to end Endless and keep both loops playing.
   A take already being recorded finishes its lap. **HOME + ARP** stops everything immediately.

To keep the whole performance, use [USB stereo recording](#record-a-stereo-performance)
on Android. To save the current pair as a session, end Endless first and let both decks
finish their laps. The opening phrase memory lives only in the running instrument.

## Studio

Choose **HOME → Studio knobs** to enter, then tap **HOME** to leave. Turn **SELECT** to change
page and read K1–K4 down the screen. **GLO + EDIT** toggles Studio and **GLO + PLAY** switches
decks without closing the editor. PRESETS still changes the sound.

| Page | KNOB1 | KNOB2 | KNOB3 | KNOB4 |
|---|---|---|---|---|
| 1 MOTOR | Pitch 0 to −24 semitones | Wow | Flutter | Slip 0–100 cents flat |
| 2 OXIDE | Ghost | Bleed from the other deck | Print-through | Dissolve |
| 3 SCORE | Composition style | Density | Mutation | Tension |
| 4 MIX | Duck this deck | A/B crossfade | Background texture | Texture level |
| 5 SPACE | Shift | Smear | Far | Ring |
| 6 INPUT | Tone | Added attack | Release | Detune ±50 cents |
| 7 FEEL | Nostalgia | Distance | Fragility | Loneliness |
| 8 LEVELS | Tape volume | Pan | Instrument input | Level fade time |
| 9 TAPE WEAR | Stock | Pattern | Curve | Wear |
| 10 LOOP & FX | Cut length | Start | Echo | Reverb tail |
| 11 JOURNEY | Scene | Stage duration | Tonic | Scale |

**Input.** Page 6 follows PRESETS. Each of the 14 instruments has one set of controls shared
across A and B. Tone changes sample brightness or the balance of the synth's two layers.
Attack adds up to a second of fade-in. Release ranges from a quarter to four times the usual
release time. These four edits apply to new notes. **GLO + PRESETS** also adjusts held notes
of that instrument, from 0 to 100. The settings apply to your playing and AUTO. **SAVE**
keeps them across restarts. Zero on all four knobs and level 100 restore the original sound.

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
These controls shape the twelve alternative scores. They don't change ORIGINAL or imported audio.

**RECALL** lets an old phrase return in another voice. Record a few notes with REC on,
switch instruments, then select RECALL, enable AUTO and queue **SEQ**. Each deck remembers
up to eight note entrances and their relative timing from each of its last four replaced
takes. Once there are two, RECALL reaches past the most recent one. DENSITY chooses how
much of the phrase returns. Change the key, scale or loop length to hear it move.

**DIALOGUE** listens to the other deck. A asks in the first half of its loop; B answers
in the second half of its own. Try piano on A, choir on B, with DIALOGUE and AUTO on both.
Queue **SEQ** on each deck. Equal lengths keep their relative timing steady; different
lengths let the voices drift past each other. Play a new line with REC on, then queue
the other deck to hear its answer. **EDIT** locks the chosen phrase.

Both scores use notes from playing or AUTO. A recorded live line takes priority; a chord
contributes its bottom note. With nothing to draw on, a short opening theme starts the
exchange. Imported audio isn't transcribed. Clearing or importing a deck, restoring a
session or switching off clears the corresponding phrase history. **SEQ** can still be
cancelled before the wrap.

**Feel.** Page 7 works separately on each deck. Try it on a frozen loop:

| Knob | What you hear |
|---|---|
| NOSTALGIA | A darker, wavering copy of an earlier part of the loop |
| DISTANCE | The stereo image narrows, softens and recedes |
| FRAGILITY | Uneven dips in level, without permanent dropouts |
| LONELINESS | Slow swells and silences; fewer notes on the next AUTO take, down to one at 100 |

Turn all four to zero for clean bypass. These controls leave the stored audio intact.
**SAVE** remembers both decks' settings.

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
Cancel a queued replacement with **SEQ** before reading.

On [Android](#android), open **Library → Get tape from FM-1**, name the take and tap
**Read tape**. Both v1.2.1 and newer builds read the deck selected on the keyboard.
The app adds a copy to the library and leaves the current studio clip open.

On Linux, in `python3 tools/tape_studio.py` click **Get tape from FM-1**. The take is saved in `out/takes/`
and is immediately available to audition or send back. Or use:

    python3 tools/tape.py --receive -o out/takes/memory-A.oxt
    python3 tools/tape.py out/takes/memory-A.oxt --send

Repeat for the other deck. Each `.oxt` holds a single mono recording in tape order, including
the damage and any printed effects. It does not store live controls, playback direction or an
unprinted room tail. During readback the tape keeps playing with writes and wear paused. If
the computer disconnects, the panel and write head resume after four seconds.

## Loop your own recording

**Once:** [install](#install) the standalone firmware built from this tree.

### Android

[OXIDE Tape](android/) is a native Kotlin app using Jetpack Compose and Material 3 Expressive.
It works offline. You need Android 8 or later with USB host and MIDI support.

**[Download OXIDE Tape 0.5 for Android](https://github.com/toonvank/fm1-oxide/releases/download/v1.3/OXIDE-Tape-0.5.apk)** (debug build).
For development builds, sign in to GitHub, open **Actions → Android APK**, select a
successful run and download `OxideTape-debug.apk` under **Artifacts**. The workflow runs
on Android changes in pull requests and on `main`, or manually via **Run workflow**.
Each runner generates a debug signing key, so you may need to uninstall a previous
test build before installing a new one. **Export takes, sessions and performances before uninstalling.**

1. Try **Preview** on the built-in loop, record the phone microphone, or open a local audio
   file, video or `.oxt`. Android's Share menu also accepts audio and video. For media files,
   set the start and length, then listen to the cut. Loops over eight seconds use LP.
2. Connect the running FM-1 with a USB data cable or OTG adapter. **On FM-1** sends to the
   deck selected with **GLO + PLAY** and works on v1.2.1. **Tape A** and **Tape B** address
   a deck directly on the newer firmware. Sending replaces that recording.
3. Tap **Send** and wait for confirmation. This transfers a finished clip over USB MIDI.
   If interrupted, resend or press **SEQ** on the FM-1 to discard a partial load.

**Library:** Tap **Save take** to keep a named copy of a cut or mic recording on the
phone. You can also [read a tape from the FM-1](#keep-a-tape). Tap a play button to
audition a saved take, or tap its name to open it in the studio for sending.
Use **⋮ → Export .oxt** to save a portable copy outside the app. **Open file** loads
it again without trimming or changing its level. The same menu lets you rename or
delete a library entry. Uninstalling the app removes its private library.

#### Sessions and live mixer

These features need OXIDE Tape 0.3 or later and the matching firmware built from this tree.
On v1.2.1, use the single-tape library and **On FM-1** instead.

1. Stop Journey, finish any bounce, cancel pending SEQ replacements and let **both** decks
   complete their first lap. In **Sessions**, tap **Save session from FM-1**. The tapes
   keep playing with writes and ageing paused while the phone reads them.
2. **View mix** shows the saved controls offline. **⋮ → Export .oxs** makes a portable
   session file. Use **Open file** in the studio to import it to the phone.
3. **Restore** replaces both recordings and the working controls. The app saves the
   current pair as a **Recovery** session first. Keep USB connected while the FM-1
   goes silent and loads both tapes. If interrupted, the FM-1 discards any partially
   overwritten deck after four seconds or when you press **SEQ**. Let both decks
   finish a lap again, then restore the desired session or its recovery copy.

An `.oxs` keeps the original tape bytes, head positions, direction, motor, freeze,
wear age, instruments, input edits, mix, personalities and effect settings.
Held notes, phrase and key-light history, temporary splices, reverb tails and a running
Journey are not part of the snapshot. **SAVE** on the keyboard still stores
settings only; keep your audio on the phone before powering off.

**Live mixer** follows the keyboard over USB MIDI. Adjust level, pan, mute, solo
and transport for each deck, plus crossfade, dirt and room. Select **A · Sound**
or **B · Sound** to change instrument, input level, personality, wear and echo.
Input level follows the instrument across both decks. The two tape faders
control playback independently. Changes take effect immediately.
With OXIDE Tape 0.5 and FEEL firmware, scroll down for the four **Feel** sliders
and **Score** on each deck. The score starts with the next AUTO take. The FM-1's
**SEQ** button still controls when to replace the loop. **View mix** shows these
settings offline for sessions made with FEEL firmware.

#### Record a stereo performance

Connect the FM-1, then choose **Record → USB performances → Record USB stereo** in
OXIDE Tape 0.4 or later. Android asks for microphone permission for USB inputs too.
The app checks that it is recording from the FM-1. **Record mic** is a separate
option for short mono loops.

The stereo WAV captures the complete output including both decks, live playing,
pan and reverb. You can also start recording inside **Live mixer** and adjust
the mix as you play. Watch the L/R meters, keep the app in the foreground and
tap **Finish** when done. Leaving the app ends the recording. A USB disconnect
stops capture and keeps the audio already written.

Open **Record → USB performances** to play the recording, **Export WAV** to a
folder of your choice, or **Cut loop** to make a mono tape from a section of
the performance. The original stays in the app. A 16-bit stereo WAV uses
about 11 MB per minute at 44.1 or 48 kHz, with a 4 GiB limit per file.

To build the APK, open `android/` in Android Studio or use JDK 17, Gradle 9.1.0 and
Android SDK 36 with `ANDROID_HOME` set:

    gradle -p android testDebugUnitTest lintDebug assembleDebug

The installable debug APK is `android/build/outputs/apk/debug/OxideTape-debug.apk`.

### Linux Tape Studio

1. Connect the FM-1 to the computer with a USB data cable. Start it normally and leave OXIDE playing.
2. On Linux, run `python3 tools/tape_studio.py`. **Open** a song or video, set the start and length,
   then **Cut loop**. Or select a microphone or other computer input and press **Record input**.
3. **Listen to cut** to check the splice. Choose **Tape A** or **Tape B** in Tape Studio,
   then click **Send to A** or **Send to B**. That deck becomes selected on the FM-1.
   The cut replaces just that tape; the other keeps playing.
   Wait for **Playing on FM-1**. You can now unplug USB if the FM-1 stays powered.

For v1.2.1 or earlier, select the deck on the FM-1 with **GLO + PLAY** and choose
**FM-1 selection (legacy)** in Tape Studio. The CLI uses the hardware selection by default.
With the current build, `python3 tools/tape.py my-loop.oxt --send --deck B` targets B directly.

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
| **LIFE** · stock | **CLASSIC** original OXIDE · **FERRIC** dark and hissy · **CHROME** brighter, quieter · **METAL** stable and slow to shed · **CRINKLE** bent pitch, heavy crackle · **CLEAN** no hiss, no wear |
| **WEAR** · pattern | **SCATTER** random dropouts · **MIST** fades and loses highs without clicks · **BLOOM** eight widening weak spots · **SPLICE** unravels from the join · **SHRED** rhythmic cuts |
| **DIRT** · timing | **NATURAL** accelerates · **STEADY** constant rate · **EARLY** heaviest loss first · **LATE** holds on, then collapses |

Try **FERRIC / BLOOM / STEADY** with LIFE at 1 minute to hear the same holes widen each pass.
To compare patterns on a saved take, run:

    ./tests/build_host.sh
    python3 tests/visualize.py clip=out/song.oxt life=2 --compare pattern=scatter,mist,bloom,splice,shred -o out/patterns.png

### Clean sound

**HOME → Tape → Clean sound** gives both tapes the **CLEAN** stock. The loop repeats exactly as you
played it, with no hiss, crackle, dropouts or drift, and you can keep adding layers. Choose
**Worn tape sound** to go back. **SAVE** remembers it.

To keep one tape clean while the other falls apart, tap **GLO** to select it, hold **GLO** and turn **LIFE**
to **CLEAN**. DIRT, ROOM, WOW, FLUTTER and the tape personalities still work, so turn **DIRT** to zero for
the plainest sound. LIFE still decides when AUTO writes a new tape. A tape with nothing on it is always silent.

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
| GLO + PRESETS | Input level of the selected instrument, 0–100 |
| GLO + EDIT | Open or close [Studio](#studio). SELECT changes pages; KNOB1–4 edit the four values |
| GLO + LFO | Hold or release the shared reverb tail |
| GLO + REC twice | Dry bounce onto the selected tape, freeing the other |
| HOME + REC twice | Wet bounce through DIRT and ROOM, freeing the other tape |
| HOME + FX twice | Mirror the selected take onto the other deck in reverse, overwriting it |
| HOME + EDIT / SCL | Cycle [tape personalities](#tape-personalities) / return to PLAIN |
| HOME → Record / erase → Clear tape | Clear the selected deck after confirming with OCT+ |
| HOME + ARP | Stop both tapes, Journey, AUTO, pending SEQ, voices, room and background |
| HOME + ALGORITHM / KNOB1 | Choose a [Journey](#journey) scene / set stage duration |
| GLO + ARP | Twice to start Journey and replace both tapes; once to stop between prints |
| HOME + SELECT | Selected tape playback level, 0–100. The live instrument stays audible |
| HOME + PRESETS | Selected tape pan, left to right |
| SCL | Cycle through single notes, triads, sevenths and open triads |
| GLO (tap) | Switch between tapes A and B. GLO + PLAY also works |
| GLO (hold) | Show the shortcuts and tape settings |
| REC | Toggle recording of live notes. The lamp brightens when you play |
| PLAY | Stop or restart the tape. Live keys still work |
| SEQ | Queue a new tape at the next wrap. Press again while SEQ is lit to cancel |
| ARP | Switch between AUTO and MANUAL |
| LFO | Freeze or thaw the tape. During the first pass, freezing takes effect at the wrap |
| EDIT | Lock the AUTO phrase for future tapes, or unlock it |
| FX | Reverse both playback heads. Recording continues forward |
| ENV | Toggle sustain. MIDI CC 64 also works |
| HOME (hold) | Show deck and scene settings. See [performance shortcuts](#performance-shortcuts) for mute, solo, splice and erase |
| HOME (tap) | Open the [HOME menu](#home-menu) or exit to the tape view |
| OCT− / OCT+ | Shift the keyboard down or up an octave; in the menu, go back / choose |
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

[![Side-by-side emulator capture: original reels on the left and Motion's rotating spokes, moving tape and meters on the right](docs/media/oxide-motion-compare.gif)](https://toonvank.github.io/fm1-oxide/media/oxide-motion-compare.mp4)

[Watch the comparison with sound](https://toonvank.github.io/fm1-oxide/media/oxide-motion-compare.mp4) · The same panel gestures drive both builds.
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

### SMK-37 (experimental)

Andrew Rasta's port, built on M. Geisler's SMK-37 drivers, runs OXIDE on M-VAVE's 37-key SMK-37 Pro, SMK-37 Elite and MKE-P37, with key velocity and
MIDI OUT. Build the package for your exact model:

    BOARD=smk37-pro PIANO=out/piano_iowa_hq.bin ./build_chip.sh

`BOARD` is `smk37-pro`, `smk37-elite` or `mke-p37`; the package is `out/oxide-BOARD.fwsc`. This version has only
been run in the emulator. The installer refuses a package made for the other board.

## Install

**[Install OXIDE in the browser][installer]** using FM-1 Dock in desktop Chrome or Edge.
This replaces the current firmware. Back up your instrument and connect one charged FM-1
with a USB data cable. Click **Install OXIDE v1.4 on my FM-1**, allow MIDI with SysEx,
check the device and confirm. Keep the tab open and the FM-1 connected until it restarts.

**Command line:** download [oxide.fwsc from the latest release](https://github.com/toonvank/fm1-oxide/releases/latest/download/oxide.fwsc)
and save it as `out/oxide.fwsc`, or build it above. With `mido` and
`python-rtmidi` installed, connect the FM-1 by USB and run:

    python3 tools/fm1_install.py out/oxide.fwsc

The installer checks the package and asks before writing. After restart the USB device is
**FM-1 OXIDE**. Use Tape Studio for subsequent clips. The official firmware can be restored
with M-VAVE's FM1 Workbench.

For USB recovery, hold **OCT−** while powering on until **OXIDE USB RESCUE** appears.
Use the same installer. Rescue starts the updater without starting the audio engine.

## Tests

Run `./tests/run_all.sh` with GCC, Python 3 and NumPy. It checks the
transport, frozen samples, chords, key lights, settings, banks and stereo audio, then sweeps levels
across the scales. Set `PIANO=out/piano_soft.bin` to test another bank.

With Pillow installed and `fm1-live` built in `vendor/fm1-emu/target/release`, run
`python3 tests/emu_smoke.py out/oxide.fwsc` for a strict boot and playback check.
Use `--piano-only` on the smoke test for builds made with `ORGAN=none`.
`python3 tests/emu_stress.py out/oxide.fwsc` plays fast and sustained chords on both tapes with every effect
up, and fails if a single audio block is late.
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
