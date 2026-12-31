#!/bin/bash
# Host test of the spectator publisher's datagram payloads (runtime/spectate_enc.h).
set -e
cd "$(dirname "$0")"
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
c++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -o "$out/t" test_spectate_enc.cpp
"$out/t"
