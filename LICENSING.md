# OXIDE credits and licenses

OXIDE is licensed under [GNU GPL version 3 only](LICENSE). The following credits cover
the hardware support and tools adapted for the standalone FM-1 build on 2026-12-18.
The source snapshot was [fm1-dock at a974eb9](https://github.com/joakimeriksson/fm1-dock/tree/a974eb90c70e61f4ef827a57219da0c4282c984d).

- `firmware/hal/`, `firmware/loader/`, startup, linker script, USB, recovery, graphics,
  C runtime and the toolchain, packaging and installation utilities: Copyright (C) 2026
  Leo Kuroshita (@kurogedelic), Hügelton Instruments ([Felucca](https://github.com/hugelton/Felucca)),
  with changes from [SLOOP](https://github.com/isod89/sloop-fm1) (isod89).
- `firmware/src/platform.c`: [Dinghy](https://github.com/zvenson/dinghy) by zvenson,
  integrating Felucca, SLOOP and sloopDX. OXIDE uses its own startup, audio and panel
  integration, USB clip dispatch, memory layout and single-instrument build.
- FM-1 platform changes, panel and MIDI handling, compatible settings layout and update
  protections: Joakim Eriksson. The LCD initialization table comes from M-VAVE's `fm1_open`.
- Velocity sensing and tables: [Velo](https://github.com/charlesvestal/fm1-velocity)
  by Charles Vestal, via [CS-1](https://github.com/twochannels/CS-1) by twochannels.
- SMK-37 port: panel, velocity, LCD, MIDI OUT, flash layout and packaging in `firmware/hal/smk_*.h`,
  `firmware/src/smk_midi_out.h` and the `BOARD_SMK37` sections. Copyright (C) 2026 M. Geisler
  (genkigenki/makkuro) and Leo Kuroshita, pad event queue by zvenson; brought to OXIDE by Andrew Rasta
  ([andrewrasta/fm1-oxide](https://github.com/andrewrasta/fm1-oxide/tree/smk37)). GPL-3.0-only.
- Power supply startup, core hold and debug support: Kerem Kilic (Ellic Studio,
  [Melodee](https://github.com/keremimo/melodee)), with portions by Leo Kuroshita
  and supply code via w0ts ([Optimist](https://github.com/w0ts/optimist)).
- Browser installer: `web/build.py` downloads `dock.js`, `install/ports.js`,
  `install/fm1ota.js` and `install/fm1install.js` unchanged from Joakim Eriksson's
  [fm1-dock at 2358f4f](https://github.com/joakimeriksson/fm1-dock/tree/2358f4f54eb515f7dc9096b0ee8c732c1b96ac8e/docs),
  GPL-3.0-only. The Web MIDI updater is based on Felucca, Copyright (C) 2026
  Leo Kuroshita (@kurogedelic), Hügelton Instruments.

## Other material

- Terminus 8×16 (`ter-u16n`) in `firmware/gen/felucca_font.h`: Copyright (C) 2020
  Dimitar Toshkov Zhekov, [SIL Open Font License 1.1](assets/fonts/Terminus-LICENSE.txt).
- The build reads `uboot.boot`, `cfg_tool.bin` and `eq_cfg_hw.bin` from the external
  [JieLi AC79 SDK](https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK) and includes them in
  the firmware package. Copyright (c) 2024–2026 Zhuhai Jieli Technology Co., Ltd.,
  [Apache License 2.0](LICENSES/Apache-2.0.txt).
- The 18 Steinway recordings in `samples/iowa_pp/` and `samples/iowa_mf/` come from
  Lawrence Fritts' [University of Iowa Musical Instrument Samples](https://theremin.music.uiowa.edu/MIS.html).
  The university permits downloading and using them “for any projects, without restrictions.”
  The release piano uses the nine `pp` recordings. `tools/make_organ.py` synthesizes the
  organ bank from harmonics and noise.
