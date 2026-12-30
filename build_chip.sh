#!/bin/sh
# Build the standalone FM-1 instrument with the drivers in firmware/.
#   out/oxide.fwsc   a standalone firmware package that boots straight into OXIDE (installs like any other .fwsc)
# Another piano or name:  PIANO=out/piano_iowa_pp.bin OUT=out/oxide_iowa_pp.fwsc ./build_chip.sh
# Needs two things from JieLi, neither in this repo (see README):
#   ~/.jieli/toolchain       JieLi's clang          sh tools/get_toolchain.sh
#   ~/fw-AC79_AIoT_SDK       three files of the SDK (cpu/wl82/tools: uboot.boot, cfg_tool.bin, cfg/eq_cfg_hw.bin)
set -eu
cd "$(dirname "$0")"
SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
BOARD="${BOARD:-fm1}"
case "$BOARD" in
    fm1) OUT="${OUT:-out/oxide.fwsc}" ;;
    smk37-pro|smk37-elite|mke-p37)
        OUT="${OUT:-out/oxide-$BOARD.fwsc}"
        case "$OUT" in
            *"$BOARD"*.fwsc) ;;
            *) echo "Use a .fwsc output name containing $BOARD" >&2; exit 1 ;;
        esac ;;
    *) echo "Unknown BOARD: $BOARD" >&2; exit 1 ;;
esac
[ -x "$JIELI_TOOLCHAIN/pi32v2/bin/clang" ] || { echo "no JieLi toolchain: run  sh tools/get_toolchain.sh"; exit 1; }
[ -f "$SDK/cpu/wl82/tools/uboot.boot" ] || { echo "no JieLi AC79 SDK files in $SDK (README, 'The SDK files')"; exit 1; }
mkdir -p out/chip "$(dirname "$OUT")"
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
python3 tools/join_packs.py "$@" --header out/chip/pack_layout.h -o out/chip/packs.bin
AC79_SDK="$SDK" python3 tools/build.py --board "$BOARD" "$OUT"
ls -la "$OUT"
echo "built $OUT for $BOARD only (piano: $PIANO, organ: $ORGAN). Back up first and ensure stable power."
