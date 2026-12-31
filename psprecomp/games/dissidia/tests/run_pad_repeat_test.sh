#!/bin/sh
set -e
cd "$(dirname "$0")"
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
g++ -std=c++17 -O1 -I../runtime -o "$t/t" test_pad_repeat.cpp && "$t/t"
