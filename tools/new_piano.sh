#!/bin/sh
# One step from a folder of piano recordings to a firmware to flash:
#   samples/NAME/*.wav  ->  out/piano_NAME.bin  ->  15 behaviour checks with it  ->  out/oxide_NAME.fwsc
#   + out/demo_NAME_auto.mp3 to hear it before flashing.
# The firmware on the unit and out/oxide.fwsc are not touched.
#
#   tools/new_piano.sh FOLDER NAME [prep_samples.py options, e.g. --match mf --exclude rel]
#   tools/new_piano.sh "/run/media/$USER/XXXX/ProgramData/Ableton/.../Grand Piano" ableton --match mf
set -e
SRC="${1:?usage: new_piano.sh FOLDER NAME [--match X] [--exclude Y]}"
NAME="${2:?usage: new_piano.sh FOLDER NAME [--match X] [--exclude Y]}"
shift 2
cd "$(dirname "$0")/.."
case "$NAME" in *[!A-Za-z0-9_-]*) echo "NAME: letters, digits, _ and - only"; exit 1 ;; esac

python3 tools/prep_samples.py "$SRC" -o "samples/$NAME" "$@"
python3 tools/make_piano.py --wav-dir "samples/$NAME" -o "out/piano_$NAME.bin"

# the checks read out/piano.bin: swap this piano in for them, and always put the original back
[ -f out/piano.bin ] && cp out/piano.bin out/.piano_keep.bin
trap '[ -f out/.piano_keep.bin ] && mv out/.piano_keep.bin out/piano.bin' EXIT
cp "out/piano_$NAME.bin" out/piano.bin
sh tests/run_all.sh > "out/checks_$NAME.txt" 2>&1 || { tail -20 "out/checks_$NAME.txt"; echo "checks FAILED, nothing built"; exit 1; }
if grep -q FAIL "out/checks_$NAME.txt"; then grep FAIL "out/checks_$NAME.txt"; echo "checks FAILED, nothing built"; exit 1; fi
echo "checks: $(grep -c PASS "out/checks_$NAME.txt") passed, 0 failed (out/checks_$NAME.txt)"

PIANO="out/piano_$NAME.bin" OUT="out/oxide_$NAME.fwsc" ./build_chip.sh | grep -E 'package|built'

./out/render "out/.demo_$NAME.wav" 60 life=3 wear=60 grit=35 space=55 seed=8 piano="out/piano_$NAME.bin" 2>/dev/null
ffmpeg -y -loglevel error -i "out/.demo_$NAME.wav" -codec:a libmp3lame -b:a 192k "out/demo_${NAME}_auto.mp3"
rm -f "out/.demo_$NAME.wav"
echo "listen: out/demo_${NAME}_auto.mp3   flash: out/oxide_$NAME.fwsc (installer: see README)"
