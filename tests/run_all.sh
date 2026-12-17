#!/bin/sh
# Use PIANO=... to run against another bank without replacing the default.
set -eu
cd "$(dirname "$0")/.."
mkdir -p out
if [ -z "${PIANO:-}" ] && [ ! -f out/piano.bin ]; then python3 tools/make_piano.py; fi
[ -f out/organ.bin ] || python3 tools/make_organ.py
./tests/build_host.sh
set -- -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -ffp-contract=off -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion \
    -Wno-unused-function -Wno-missing-field-initializers -Ioxide -Ivendor/fm1-dock/firmware/dock
gcc "$@" -o out/test_transport tests/test_transport.c
./out/test_transport
gcc "$@" -DOX_HOST_TEST -DHB_DESC='const hb_module_t hb_module' -o out/mock tests/mock_host.c oxide/oxide.c
./out/mock /dev/null 40
python3 tests/test_v2.py
python3 tests/sweep.py
