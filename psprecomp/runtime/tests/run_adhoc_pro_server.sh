#!/bin/sh
# Host test of the built-in PRO ad-hoc server (loopback only).
set -e
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
g++ -std=c++17 -O1 -Iinclude -Isrc/hle -o "$t/t" tests/test_adhoc_pro_server.cpp src/hle/psp_adhoc_pro_server.cpp -lpthread
timeout 60 "$t/t"
