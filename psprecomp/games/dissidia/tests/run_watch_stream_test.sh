#!/bin/bash
# Host test of Watch mode's stream and JSON decoders. Optional argument: a replay.bin from the spectator server.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
c++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -o "$out/test_watch_stream" test_watch_stream.cpp
"$out/test_watch_stream" "$@"
