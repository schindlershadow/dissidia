#!/usr/bin/env bash
# A test runner killed with SIGKILL must not leave its Xvfb display behind (tools/battle_test.py start_xvfb). Needs Xvfb.
set -euo pipefail
TOOLS="${1:-$(cd "$(dirname "$0")/../tools" && pwd)}"
export BT_GPU=0; unset BT_DISPLAY
exec 3< <(cd "$TOOLS" && exec python3 -c 'import os, time, battle_test as b
p, d = b.start_xvfb(); print(os.getpid(), p.pid, d, p.poll() is None and os.path.exists("/tmp/.X11-unix/X" + d[1:]), flush=True); time.sleep(60)')
read -r runner display num up <&3
trap 'kill "$runner" "$display" 2>/dev/null || true' EXIT
[ "$up" = True ] || { echo "FAIL: display $num did not start"; exit 1; }
kill -KILL "$runner"
for _ in $(seq 50); do kill -0 "$display" 2>/dev/null || { echo "PASS: display $num stopped with its runner"; exit 0; }; sleep 0.1; done
echo "FAIL: display $num (pid $display) outlived its killed runner"; exit 1
