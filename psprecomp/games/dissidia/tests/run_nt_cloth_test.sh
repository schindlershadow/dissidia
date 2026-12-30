#!/bin/sh
# Host unit test for runtime/nt_cloth.cpp (capes as cloth, only drawn). Needs no game data.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nt_cloth.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -g -fsanitize=address,undefined -Wall -Wextra -o "$tmp/t" "$here/test_nt_cloth.cpp" "$here/../runtime/nt_cloth.cpp"
cd "$tmp" && ./t "$@"
