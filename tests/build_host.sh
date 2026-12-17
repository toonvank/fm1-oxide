#!/bin/sh
# Builds the host harness with the chip's rules enforced as errors: no double, no libm (no -lm).
set -e
cd "$(dirname "$0")/.."
mkdir -p out
gcc -O2 -std=c11 -ffp-contract=off -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion \
    -Wno-unused-function -Ioxide -o out/render tests/render.c
echo built out/render
