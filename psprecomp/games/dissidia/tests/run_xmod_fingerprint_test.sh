#!/bin/bash
# Host test of the online game-data check (runtime/xmod_fingerprint.cpp).
set -e
cd "$(dirname "$0")"
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
c++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -I../../../runtime/include -o "$out/t" test_xmod_fingerprint.cpp -lpthread
"$out/t" "$out/mod"
