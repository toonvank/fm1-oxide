#!/bin/sh
# Compare local render times. For FM-1 timing use tests/emu_smoke.py.
set -eu
cd "$(dirname "$0")/.."
mkdir -p out
PIANO=${PIANO:-out/piano.bin}
gcc -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -DOX_HOST_TEST -ffp-contract=off \
    -fno-tree-vectorize -fno-tree-slp-vectorize -Ioxide -o out/bench_oxide tests/bench_host.c oxide/oxide.c
echo "OXIDE on this computer: 30 s per case, 256 frames per block"
printf 'AUTO: '
out/bench_oxide "$PIANO" 0 0
printf 'AUTO + 8 notes: '
out/bench_oxide "$PIANO" 1 0
printf 'AUTO + 8 notes, LIFE min, WEAR/DIRT/ROOM max: '
out/bench_oxide "$PIANO" 1 1
