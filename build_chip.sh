#!/bin/sh
# Builds OXIDE for the FM-1 with fm1-dock's own build (Dinghy's platform underneath):
#   out/oxide.fwsc   a standalone firmware package that boots straight into OXIDE (installs like any other .fwsc)
# Another piano or name:  PIANO=out/piano_iowa_pp.bin OUT=out/oxide_iowa_pp.fwsc ./build_chip.sh
# Needs two things from JieLi, neither in this repo (see README):
#   ~/.jieli/toolchain       JieLi's clang          sh vendor/fm1-dock/tools/get_toolchain.sh
#   ~/fw-AC79_AIoT_SDK       three files of the SDK (cpu/wl82/tools: uboot.boot, cfg_tool.bin, cfg/eq_cfg_hw.bin)
set -eu
cd "$(dirname "$0")"
DOCK=vendor/fm1-dock
SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
OUT="${OUT:-out/oxide.fwsc}"
[ -x "${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}/pi32v2/bin/clang" ] || { echo "no JieLi toolchain: run  sh $DOCK/tools/get_toolchain.sh"; exit 1; }
[ -f "$SDK/cpu/wl82/tools/uboot.boot" ] || { echo "no JieLi AC79 SDK files in $SDK (README, 'The SDK files')"; exit 1; }
[ -x "$DOCK/build.sh" ] || { echo "missing $DOCK (see README)"; exit 1; }
mkdir -p "$DOCK/modules/oxide" out
if [ -z "${PIANO:-}" ]; then
    PIANO=out/piano.bin
    [ -f "$PIANO" ] || python3 tools/make_piano.py
fi
if [ -z "${ORGAN:-}" ]; then
    ORGAN=out/organ.bin
    [ -f "$ORGAN" ] || python3 tools/make_organ.py
fi
set -- "$PIANO"
if [ "$ORGAN" != none ]; then set -- "$@" "$ORGAN"; fi
PACK="$(pwd)/out/.packs.bin"
python3 tools/join_packs.py "$@" --header "$DOCK/modules/oxide/pack_layout.h" -o "$PACK"
cp oxide/oxide.c oxide/oxide_dsp.h oxide/module.cfg "$DOCK/modules/oxide/"
(cd "$DOCK" && AC79_SDK="$SDK" ./build.sh --name oxide --app-name OXIDE --identity FM-1_977 --modules oxide --only --pack "$PACK")
cp "$DOCK/build/oxide.fwsc" "$OUT"
ls -la "$OUT"
echo "built $OUT (piano: $PIANO, organ: $ORGAN). It replaces the firmware on the FM-1: back up first, use a unit that holds power unplugged."
