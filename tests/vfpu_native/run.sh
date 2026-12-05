#!/bin/sh
# Build + run the native VFPU differential test (emitted vn::* statements vs PPSSPP's interpreter).
# Usage: tests/vfpu_native/run.sh [iters] [seed] [--exhaustive] [--const] [--bench]
# PSPRECOMP_OUTPUT_DIR = an output/ made by this tree's recompiler (its include/recomp.h carries vn::*).
# X86_FLAGS="-march=x86-64-v3 -mtune=znver2 -mno-sse4a" for the v3 build's flags; CXX=clang++ / an aarch64 compiler for others.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
rt="$here/../../psprecomp/runtime"
inc="${PSPRECOMP_OUTPUT_DIR:-$HOME/dissidia/work_vfpunative/output}/include"
grep -q "namespace vn" "$inc/recomp.h" || { echo "$inc/recomp.h has no vn:: (regenerate output with this tree's recompiler)"; exit 2; }
out="${TMPDIR:-/tmp}/vfpu_native_build"; mkdir -p "$out"
pp="$rt/src/vfpu_ppsspp"
${CXX:-g++} -std=c++17 -O2 ${X86_FLAGS:-} -ffp-contract=off -fno-strict-aliasing -w -I"$rt/include" -I"$inc" -I"$rt/src" -I"$pp" \
  "$here/test_vfpu_native.cpp" "$rt/src/psp_vfpu_core.cpp" "$rt/src/psp_vfpu_ops.cpp" "$pp/psp_vfpu_support.cpp" \
  "$pp/Core/MIPS/InterpreterVFPU.cpp" "$pp/Core/MIPS/MIPSVFPUUtils.cpp" -o "$out/test_vfpu_native${X86_FLAGS:+_v3}"
"$out/test_vfpu_native${X86_FLAGS:+_v3}" "$@"
