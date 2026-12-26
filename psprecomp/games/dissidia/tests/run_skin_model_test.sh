#!/bin/sh
# Host unit test for skin_model.cpp under AddressSanitizer. With arguments they go to the test program (see its head comment).
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/skin_model_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -o "$tmp/t" \
    "$here/test_skin_model.cpp" "$here/../runtime/skin_model.cpp" "$here/../runtime/gim_decode.cpp"
"$tmp/t" "$@"
