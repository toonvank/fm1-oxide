#!/bin/sh
# Build and audition one bank without changing the source recordings,
# out/piano.bin, out/oxide.fwsc or the firmware on the unit.
#   HQ=1 tools/new_piano.sh FOLDER NAME [--match mf --exclude rel]
set -eu
SRC="${1:?usage: new_piano.sh FOLDER NAME [--match X] [--exclude Y]}"
NAME="${2:?usage: new_piano.sh FOLDER NAME [--match X] [--exclude Y]}"
shift 2
case "$SRC" in /*) ;; *) SRC="$PWD/$SRC" ;; esac
cd "$(dirname "$0")/.."
case "$NAME" in *[!A-Za-z0-9_-]*) echo "NAME: letters, digits, _ and - only"; exit 1 ;; esac

# Always prepare in a new directory, including when SRC is samples/NAME.
mkdir -p out
work=$(mktemp -d "out/prep_${NAME}.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
python3 tools/prep_samples.py "$SRC" -o "$work" "$@"
bank="out/piano_$NAME.bin"
if [ "${HQ:-0}" = 1 ]; then
    python3 tools/make_hq_piano.py "$work" -o "$bank"
else
    python3 tools/make_piano.py --wav-dir "$work" -o "$bank"
fi

log="out/checks_$NAME.txt"
PIANO="$bank" ./tests/run_all.sh > "$log" 2>&1 || { tail -20 "$log"; echo "checks failed, nothing built"; exit 1; }
echo "checks: $(grep -c PASS "$log") passed ($log)"
PIANO="$bank" OUT="out/oxide_$NAME.fwsc" ./build_chip.sh

./out/render "$work/demo.wav" 60 life=3 wear=60 grit=12 space=58 seed=8 piano="$bank"
ffmpeg -y -loglevel error -i "$work/demo.wav" -codec:a libmp3lame -b:a 192k "out/demo_${NAME}_auto.mp3"
echo "listen: out/demo_${NAME}_auto.mp3   flash: out/oxide_$NAME.fwsc (installer: see README)"
