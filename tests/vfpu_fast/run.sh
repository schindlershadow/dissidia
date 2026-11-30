#!/bin/sh
# Build + run the VFPU fast-path differential test. Usage: tests/vfpu_fast/run.sh [iters] [seed] [--bench]
set -e
here="$(cd "$(dirname "$0")" && pwd)"
rt="$here/../../psprecomp/runtime"
inc="${PSPRECOMP_OUTPUT_DIR:-$HOME/dissidia/deckperf/game/output}/include"
out="${TMPDIR:-/tmp}/vfpu_fast_build"; mkdir -p "$out"
pp="$rt/src/vfpu_ppsspp"
g++ -std=c++17 -O2 ${X86_FLAGS:-} -ffp-contract=off -fno-strict-aliasing -w -I"$rt/include" -I"$inc" -I"$rt/src" -I"$pp" \
  "$here/test_vfpu_fast.cpp" "$rt/src/psp_vfpu_core.cpp" "$rt/src/psp_vfpu_ops.cpp" "$pp/psp_vfpu_support.cpp" \
  "$pp/Core/MIPS/InterpreterVFPU.cpp" "$pp/Core/MIPS/MIPSVFPUUtils.cpp" -o "$out/test_vfpu_fast"
"$out/test_vfpu_fast" "$@"
