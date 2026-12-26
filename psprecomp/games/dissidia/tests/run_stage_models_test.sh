#!/bin/sh
# Host unit test for stage_models.cpp (the finer versions of a few stage models) under AddressSanitizer.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/stage_models_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I"$here/../../../runtime/include" -I"$here/../../../runtime/src" -o "$tmp/t" \
    "$here/test_stage_models.cpp" "$here/../runtime/stage_models.cpp"
"$tmp/t"
