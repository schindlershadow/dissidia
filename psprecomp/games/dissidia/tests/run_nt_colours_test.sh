#!/bin/sh
# Host unit test for runtime/nt_colours.h (the colours of an NT outfit). Needs no game data.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nt_colours.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -g -fsanitize=address,undefined -Wall -Wextra -o "$tmp/t" "$here/test_nt_colours.cpp"
cd "$tmp" && ./t
