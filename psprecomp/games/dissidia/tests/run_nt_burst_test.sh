#!/bin/sh
# Host test for nt_burst.cpp, the judge of an EX Burst on the weapon wheel (roster.txt ringburst=): fake guest RAM, fake
# originals. No runtime build, no game run. Needs the generated recomp.h (PSPRECOMP_OUTPUT_DIR, default work/output).
set -e
here=$(cd "$(dirname "$0")" && pwd)
gen=${PSPRECOMP_OUTPUT_DIR:-$here/../../../work/output}
out=${TMPDIR:-/tmp}/test_nt_burst
g++ -std=c++17 -O1 -Wall -Wextra -Wno-unused-parameter -I"$here/../../../runtime/include" -I"$gen/include" -I"$here/../runtime" \
    -o "$out" "$here/test_nt_burst.cpp" "$here/roster_stubs.cpp"
"$out"
