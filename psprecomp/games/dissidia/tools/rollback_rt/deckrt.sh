#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd)   # (this directory: rt.py, claim.sh, fight_drive.py)
# deckrt.sh TAG [simlag]: one host (A) vs Deck (B) online fight with the shipped build, audio on, then the Deck copy's numbers.
T=$1; L=${2:-40,10,1}; O=${RT_OUT:-$HOME/dissidia/rollback_rt}/dk_$T
$H/claim.sh deck "rollback-deckrt $T, ~6 min" || exit 1
cd "$H" && timeout 700 python3 rt.py --a host --b deck --out $O --relay local --simlag $L --secs 90 --scale ${3:-1.6} --extra "PSPRECOMP_AUDIO=1 MP_FPS=60 $DK_EXTRA" > $O.out 2>&1
$H/claim.sh deck "rollback-deckrt $T" done
for s in A B; do f=$O/run_$s.log; [ -f $f ] || continue
  printf "%s: build=%s held=%s atrac_after_rb=%s checks_ok=%s differ=%s rollbacks=%s fps=%s\n" $s "$(grep -m1 -o 'runs build [0-9a-f]*' $f | cut -c12-19)" "$(grep -c 'held frame lacks' $f)" \
    "$(awk '/prediction and rollback start/{t=1} t&&/atrac3plus @/{n++} END{print n+0}' $f)" "$(grep -c 'check at frame [0-9]* agrees' $f)" "$(grep -c 'check at frame [0-9]* differs' $f)" \
    "$(grep -h 'depth histogram' $f | tail -1 | cut -d: -f2)" "$(grep -E '^\[FPS\] [0-9]' $f | tail -4 | awk '{print $2}' | tr '\n' ' ')"; done
grep -h 'in battle' $O.out | tail -1
