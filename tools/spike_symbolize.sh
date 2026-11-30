#!/bin/bash
# Symbolize [SPIKE] host PCs from last_run.log.
#   tools/spike_symbolize.sh <last_run.log> [gbuild dir, default ~/dissidia/deckperf/gbuild] [exe name, default psprecomp_runtime]
# Relinks the runtime unstripped (-o /tmp/dpf_sym) from the SAME objects as the deployed binary (do it right after the build you deployed;
# set SYM=<existing unstripped binary> to skip the relink), then resolves every "<exe>+0xOFF" with one batched addr2line -f -C -i.
set -e
LOG=${1:?usage: spike_symbolize.sh last_run.log [gbuild] [exe]}
GB=${2:-$HOME/dissidia/deckperf/gbuild}
EXE=${3:-psprecomp_runtime}
SYM=${SYM:-/tmp/dpf_sym}
export PATH=$HOME/dissidia/bundle/linux-x86_64/cmake/bin:$PATH
if [ ! -x "$SYM" ] || [ -n "$RELINK" ]; then
  cd "$GB"; cmd=$(ninja -t commands psprecomp_runtime | tail -1)
  cmd=${cmd// -s / }; cmd=$(echo "$cmd" | sed -E "s# -o [^ ]*psprecomp_runtime# -o $SYM#")
  eval "$cmd"; cd - >/dev/null
fi
OFFS=$(grep -h '^\[SPIKE\]' "$LOG" | grep -o "${EXE}+0x[0-9a-f]*" | sed "s/.*+//" | sort -u)
[ -z "$OFFS" ] && { echo "no ${EXE}+0x... entries in [SPIKE] lines"; exit 0; }
mapfile -t A <<<"$OFFS"
# -a prints each address (0x%016x) then (function, file:line) lines, several pairs per address when inlined
addr2line -a -f -C -i -e "$SYM" "${A[@]}" | awk -v exe="$EXE" '/^0x/{if(l)print l; sub(/^0x0*/,"0x"); l=exe"+"$0" =>"; next}{l=l" | "$0}END{if(l)print l}'
