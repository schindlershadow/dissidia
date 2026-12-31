#!/bin/sh
# Host unit test for runtime/nt_poses.cpp (NT motions that are only drawn). Needs no game data.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nt_poses.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -g -fsanitize=address,undefined -Wall -Wextra -o "$tmp/t" "$here/test_nt_poses.cpp" "$here/../runtime/nt_poses.cpp"
cd "$tmp" && ./t
