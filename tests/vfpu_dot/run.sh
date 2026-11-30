#!/bin/sh
# Build + run the vfpu_dot differential test/bench. Usage: tests/vfpu_dot/run.sh [millions] [seed] [--bench]
set -e
here="$(cd "$(dirname "$0")" && pwd)"
rt="$here/../../psprecomp/runtime"
inc="${PSPRECOMP_OUTPUT_DIR:-$HOME/dissidia/deckperf/game/output}/include"
out="${TMPDIR:-/tmp}/vfpu_dot_build"; mkdir -p "$out"
pp="$rt/src/vfpu_ppsspp"
g++ -std=c++17 -O2 ${X86_FLAGS:-} -ffp-contract=off -fno-strict-aliasing -w -DVFPU_DOT_TEST -I"$rt/include" -I"$inc" -I"$rt/src" -I"$pp" \
  "$here/test_vfpu_dot.cpp" "$pp/psp_vfpu_support.cpp" "$pp/Core/MIPS/MIPSVFPUUtils.cpp" -o "$out/test_vfpu_dot"
"$out/test_vfpu_dot" "$@"
