#!/bin/sh
# Host unit test for stage_meshes.cpp (which mesh a stage draw gets, and when) under AddressSanitizer.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/stage_meshes_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -pthread -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I"$here/../../../runtime/include" -I"$here/../../../runtime/src" -o "$tmp/t" \
    "$here/test_stage_meshes.cpp" "$here/../runtime/stage_meshes.cpp" "$here/../runtime/stage_grass.cpp" "$here/../runtime/stage_models.cpp" "$here/../runtime/gear_teeth.cpp" "$here/../runtime/stone_corners.cpp" "$here/../runtime/relief_materials.cpp" "$here/../../../runtime/src/psp_relief_height.cpp"
"$tmp/t"
