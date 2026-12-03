#!/bin/sh
# Build + run the SIMD differential test. Usage: tests/simd_fast/run.sh [iters] [seed]
# Env: CXX (default g++), SIMD_FLAGS (e.g. -march=x86-64-v3 for the v3 build), SIMD_OUT_NAME, RUNNER (e.g. qemu-aarch64 -L sysroot)
set -e
here="$(cd "$(dirname "$0")" && pwd)"
rt="$here/../../psprecomp/runtime"
inc="${PSPRECOMP_OUTPUT_DIR:-$HOME/dissidia/work_tsgen4/output}/include"
out="${TMPDIR:-/tmp}/simd_fast_build"; mkdir -p "$out"
exe="$out/test_simd_fast${SIMD_OUT_NAME:-}"
${CXX:-g++} -std=c++17 -O2 ${SIMD_FLAGS:-} -ffp-contract=off -w -I"$rt/include" -I"$inc" -I"$rt/src" \
  "$here/test_simd_fast.cpp" "$rt/src/psp_simd.cpp" "$rt/src/psp_ge_vertex.cpp" -o "$exe" ${SIMD_LINK:-}
${RUNNER:-} "$exe" "$@"
