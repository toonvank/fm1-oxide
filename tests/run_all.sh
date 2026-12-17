#!/bin/sh
# Host regression: strict float32 build, then the wear curve and the worst-case levels.
set -e
cd "$(dirname "$0")/.."
./tests/build_host.sh
gcc -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -ffp-contract=off -Wall -Wextra -Wdouble-promotion -Wno-unused-function -Wno-missing-field-initializers \
    -DOX_HOST_TEST -DHB_DESC='const hb_module_t hb_module' -Ioxide -Ivendor/fm1-dock/firmware/dock -include stdlib.h -o out/mock tests/mock_host.c oxide/oxide.c
echo "module wrapper builds against the mock host"
python3 tests/test_v2.py
python3 tests/sweep.py
