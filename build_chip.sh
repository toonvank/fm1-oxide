#!/bin/sh
# Builds OXIDE for the FM-1 with fm1-dock's own build (Dinghy's platform underneath):
#   out/oxide.fwsc   a standalone firmware package that boots straight into OXIDE (installs like any other .fwsc)
# Another piano or name:  PIANO=out/piano_iowa_pp.bin OUT=out/oxide_iowa_pp.fwsc ./build_chip.sh
# Needs two things from JieLi, neither in this repo (see README):
#   ~/.jieli/toolchain       JieLi's clang          sh vendor/fm1-dock/tools/get_toolchain.sh
#   ~/fw-AC79_AIoT_SDK       three files of the SDK (cpu/wl82/tools: uboot.boot, cfg_tool.bin, cfg/eq_cfg_hw.bin)
set -e
cd "$(dirname "$0")"
DOCK=vendor/fm1-dock
SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
PIANO="${PIANO:-out/piano.bin}"; case "$PIANO" in /*) ;; *) PIANO="$(pwd)/$PIANO" ;; esac
OUT="${OUT:-out/oxide.fwsc}"
[ -x "$HOME/.jieli/toolchain/pi32v2/bin/clang" ] || { echo "no JieLi toolchain: run  sh $DOCK/tools/get_toolchain.sh"; exit 1; }
[ -f "$SDK/cpu/wl82/tools/uboot.boot" ] || { echo "no JieLi AC79 SDK files in $SDK (README, 'The SDK files')"; exit 1; }
mkdir -p "$DOCK/modules/oxide" out
[ -f out/piano.bin ] || python3 tools/make_piano.py
[ -f "$PIANO" ] || { echo "no piano pack at $PIANO"; exit 1; }
cp oxide/oxide.c oxide/oxide_dsp.h oxide/module.cfg "$DOCK/modules/oxide/"
# the piano and the organ go into one pack, each on its own 4 KiB page (ORGAN=none: piano only)
ORGAN="${ORGAN:-out/organ.bin}"; case "$ORGAN" in /*|none) ;; *) ORGAN="$(pwd)/$ORGAN" ;; esac
PACK="$PIANO"
if [ "$ORGAN" != none ] && [ -f "$ORGAN" ]; then
    python3 tools/join_packs.py "$PIANO" "$ORGAN" -o out/.packs.bin >/dev/null
    PACK="$(pwd)/out/.packs.bin"
fi
(cd "$DOCK" && AC79_SDK="$SDK" ./build.sh --name oxide --app-name OXIDE --identity FM-1_977 --modules oxide --only --pack "$PACK")
cp "$DOCK/build/oxide.fwsc" "$OUT"
ls -la "$OUT"
echo "built $OUT (piano: $PIANO, organ: $ORGAN). It replaces the firmware on the FM-1: back up first, use a unit that holds power unplugged."
echo "Go back with the official updater (M-VAVE FM1 Workbench)."
