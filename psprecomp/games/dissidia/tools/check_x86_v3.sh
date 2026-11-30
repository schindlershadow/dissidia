#!/bin/sh
# Fail if an x86-64-v3 runtime binary contains an instruction outside the v3 level that only some CPUs have (AMD-only SSE4a, CLZERO, MWAITX, ...).
# -mtune=znver2 once leaked SSE4a (insertq/extrq) into the build, which faults on Intel. Usage: check_x86_v3.sh psprecomp_runtime.v3
bad=$(objdump -d --no-show-raw-insn "$1" | awk -F'\t' '{split($2,a," "); print a[1]}' | grep -E '^(insertq|extrq|movntss|movntsd|clzero|mwaitx|monitorx|rdpru|wbnoinvd|xop|vp?comb|vfrcz|vpperm|vpmacs)' | sort | uniq -c)
[ -z "$bad" ] && { echo "check_x86_v3: OK, no AMD-only instructions"; exit 0; }
echo "check_x86_v3: FAIL"; echo "$bad"; exit 1
