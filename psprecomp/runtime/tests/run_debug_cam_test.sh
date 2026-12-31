#!/bin/sh
set -e; cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -r "$T"' EXIT
${CXX:-c++} -std=c++20 -O1 -I../include -I../src test_debug_cam.cpp $(pkg-config --cflags --libs sdl2) -o "$T/t"; "$T/t"
