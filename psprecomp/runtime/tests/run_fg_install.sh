#!/usr/bin/env bash
# Runs test_fg_install (built by CMake, its path is $1) against a local HTTP server. Needs python3.
set -euo pipefail
BIN=$(realpath "$1")
cd "$(dirname "$0")"
SRV=""; T=$(mktemp -d); trap 'kill $SRV 2>/dev/null || true; rm -rf "$T"' EXIT
mkfifo "$T/hold"
python3 -I http_test_server.py < "$T/hold" > "$T/srv.out" 2> "$T/srv.err" &
SRV=$!
exec 9>"$T/hold"
for i in $(seq 300); do grep -q READY "$T/srv.out" 2>/dev/null && break; sleep 0.1; done
if ! grep -q READY "$T/srv.out" 2>/dev/null; then echo "server did not start; its stderr:"; cat "$T/srv.err"; exit 1; fi
read -r _ HP _ < "$T/srv.out"
PSPRECOMP_TEST_FG_URL="http://127.0.0.1:$HP" PSPRECOMP_MAKO_FG_DIR="$T/mako-fg" "$BIN"
