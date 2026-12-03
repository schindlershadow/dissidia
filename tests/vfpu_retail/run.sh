#!/bin/sh
# Retail-mode VFPU arithmetic, x86-64 vs aarch64. Usage: tests/vfpu_retail/run.sh [iters] [seed]
#   x86 host build + run (with the SSE4.1 model check), then (if ARM=1 and an adb device in $ADB_SERIAL) the aarch64 NDK build run on the device in /data/local/tmp,
#   and a diff of the per-op hashes.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
rt="$here/../../psprecomp/runtime"
inc="${PSPRECOMP_OUTPUT_DIR:-$HOME/dissidia/deckperf/game/output}/include"
out="${TMPDIR:-/tmp}/vfpu_retail_build"; mkdir -p "$out"
pp="$rt/src/vfpu_ppsspp"
src="$here/test_vfpu_retail.cpp $rt/src/psp_vfpu_core.cpp $rt/src/psp_vfpu_ops.cpp $pp/psp_vfpu_support.cpp $pp/Core/MIPS/InterpreterVFPU.cpp $pp/Core/MIPS/MIPSVFPUUtils.cpp"
flags="-std=c++17 -O2 -ffp-contract=off -fno-strict-aliasing -w -I$rt/include -I$inc -I$rt/src -I$pp"
g++ $flags -msse4.1 $src -o "$out/t_x86"
"$out/t_x86" "$@" > "$out/x86.txt"
cat "$out/x86.txt" | tail -3
if [ -n "$ARM" ]; then
  ndk="${NDK:-$HOME/dissidia/android_local/ndk_unz/android-ndk-r27c}"
  cxx="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang++"
  $cxx $flags -static-libstdc++ $src -o "$out/t_arm"
  adb -s "$ADB_SERIAL" push "$out/t_arm" /data/local/tmp/t_vfpu_retail >/dev/null
  adb -s "$ADB_SERIAL" shell "/data/local/tmp/t_vfpu_retail $*" > "$out/arm.txt"
  adb -s "$ADB_SERIAL" shell rm -f /data/local/tmp/t_vfpu_retail
  grep '^HASH' "$out/x86.txt" > "$out/x86.h"; grep '^HASH' "$out/arm.txt" > "$out/arm.h"
  if diff "$out/x86.h" "$out/arm.h"; then echo "x86 == aarch64: all $(wc -l < "$out/x86.h") hashes identical"; else echo "DIFFERENT (see above)"; exit 1; fi
fi
