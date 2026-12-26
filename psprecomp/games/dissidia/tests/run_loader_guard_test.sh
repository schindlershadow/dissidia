#!/bin/sh
# Host test for loader_guard.cpp: a start on another thread waits for the running callback and an idle loader; no game run.
# Needs the generated recomp.h (PSPRECOMP_OUTPUT_DIR, default work/output).
set -e
here=$(cd "$(dirname "$0")" && pwd)
gen=${PSPRECOMP_OUTPUT_DIR:-$here/../../../work/output}
out=${TMPDIR:-/tmp}/test_loader_guard
g++ -std=c++17 -O1 -Wall -Wextra -Wno-unused-parameter -pthread -I"$here/../../../runtime/include" -I"$gen/include" \
    -o "$out" "$here/test_loader_guard.cpp" "$here/../../../runtime/tests/stub_wmap.cpp" "$here/../runtime/loader_guard.cpp"
"$out"
