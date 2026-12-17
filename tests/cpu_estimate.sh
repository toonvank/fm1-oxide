#!/bin/sh
# A rough CPU % for OXIDE on the FM-1, without the unit or the emulator: OXIDE and two modules measured on a real
# FM-1 (fm1-dock's README: PROPHET 53 % of a block at its worst, core 0; Niagara Drift 33 %) are built the same way
# for this computer, scalar like the chip (no vector instructions, no fused multiply-add), timed per block in a worst
# case, and OXIDE's time is scaled by each. Checked 2026-12-15: by PROPHET's scale Niagara comes out ~1.3x its real
# 33 %, so the two references bracket the answer.
# Only an estimate (this CPU is not a pi32v2: memory and the flash cache behave differently); the unit's own CPU %
# readout, or fm1-emu with FM1_STRICT=1, is the real number.
#   tests/cpu_estimate.sh [PIANO=out/piano_iowa_pp.bin]
set -e
cd "$(dirname "$0")/.."
D=vendor/fm1-dock
N=$D/modules/niagara
F="-O2 -std=c11 -D_POSIX_C_SOURCE=200809L -ffp-contract=off -fno-tree-vectorize -fno-tree-slp-vectorize -mno-avx -w -include stdlib.h -I$D/firmware/dock -I$D/modules/lib"
gcc $F -DBENCH_OXIDE -DOX_HOST_TEST -DHB_DESC='const hb_module_t hb_module' -Ioxide -o out/bench_oxide tests/bench_host.c oxide/oxide.c -lm
gcc $F -DHB_DESC='const hb_module_t hb_module' -I$D/modules/prophet -I$D/modules/prophet/melodee -o out/bench_prophet tests/bench_host.c $D/modules/prophet/prophet_module.c -lm
gcc $F -DHB_DESC='const hb_module_t hb_module' -I$N -I$N/niagara -I$N/niagara/app -I$N/niagara/dsp -o out/bench_niagara tests/bench_host.c $N/niagara_module.c $N/niagara/dsp/drone.c -lm
echo "this computer, 30 s each, 3 runs, best run counts (least disturbed):"
best() { for r in 1 2 3; do "$@"; done | sort -k5,5n | head -1; }     # field 5: the mean
P=$(best ./out/bench_prophet 30 8 0)
NI=$(BENCH_PLAY=1 best ./out/bench_niagara 30 8 100)
O1=$(best ./out/bench_oxide 30 0 0)
O2=$(best ./out/bench_oxide 30 8 0)
O3=$(best ./out/bench_oxide 30 8 100)
echo "  $P   (8 keys held)"
echo "  $NI   (PLAY, 8 keys, knobs up)"
echo "  $O1   (AUTO, default knobs)"
echo "  $O2   (AUTO + 8 keys held)"
echo "  $O3   (AUTO + 8 keys + LIFE min, WEAR/DIRT/ROOM max)"
python3 - "$P" "$NI" "$O1" "$O2" "$O3" <<'EOF'
import re, sys
def num(s, k): return float(re.search(k + r" ([0-9.]+) us", s)[1])
# PROPHET on the FM-1 splits its 8 voices over both cores; 53 % is core 0's share. Here core 1's jobs ran inline, so
# core 0's part is the block time less core 1's share.
c1 = float(re.search(r"core-1 jobs ([0-9.]+) %", sys.argv[1])[1]) / 100
core0 = num(sys.argv[1], "p99") * (1 - c1)
k_p = core0 / 53                                     # us here per 1 % of a block on the FM-1, by PROPHET
k_n = num(sys.argv[2], "p99") / 33                     # by Niagara Drift
print(f"\n1 % of an FM-1 block ~ {k_p:.2f} us here by PROPHET, ~ {k_n:.2f} us by Niagara Drift "
      f"(PROPHET's scale puts Niagara at {num(sys.argv[2], 'p99') / k_p:.0f} %, real 33 %)")
print("estimate for OXIDE on the FM-1 (one core), Niagara's scale .. PROPHET's:")
lo, hi = min(k_p, k_n), max(k_p, k_n)
for label, s in zip(("AUTO", "AUTO + 8 keys", "worst knobs"), sys.argv[3:]):
    m, q = num(s, "mean"), num(s, "p99")
    print(f"  {label:14s} typical {m / hi:3.0f}..{m / lo:3.0f} %   at its worst {q / hi:3.0f}..{q / lo:3.0f} %")
print("(the rules: under 50 % leaves room; a block over 100 % and the dock stops the module. Easily off by 1.5x\n"
      " either way: the unit's CPU % readout or fm1-emu with FM1_STRICT=1 is the real number.)")
EOF
