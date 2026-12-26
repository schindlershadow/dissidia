#!/bin/sh
# Host unit test for runtime/model_anims.cpp (an NT model with a moves mod's animations). Needs no game data.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/model_anims.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -g -fsanitize=address,undefined -Wall -Wextra -o "$tmp/t" "$here/test_model_anims.cpp" "$here/../runtime/model_anims.cpp"
"$tmp/t" "$@"
