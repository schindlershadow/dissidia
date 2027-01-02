#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
c++ -std=c++17 -g -fsanitize=address,undefined -Wall test_motion_times.cpp -o "$out/t" && "$out/t"
