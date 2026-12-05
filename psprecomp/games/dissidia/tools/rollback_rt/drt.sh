#!/bin/bash
H=$(cd "$(dirname "$0")" && pwd)   # (this directory: rt.py, claim.sh, fight_drive.py)
# drt.sh TAG "EXTRA ENV" [secs]: Deck (A) vs RP6 (B) online fight (relay on the host), claims both devices, then the numbers per copy.
T=$1; E=$2; S=${3:-120}; O=${RT_OUT:-$HOME/dissidia/rollback_rt}/$T
$H/claim.sh rp6 "rollback-rt $T deck vs rp6, ~$((S/60+5)) min" || exit 1
$H/claim.sh deck "rollback-rt $T deck vs rp6, ~$((S/60+5)) min" || { $H/claim.sh rp6 "rollback-rt $T" done; exit 1; }
for try in 1 2 3; do   # (the lobby step sometimes misses the battle group: retry the whole start)
  cd "$H" && timeout $((S+800)) python3 rt.py --a deck --b rp6 --out $O --relay local --simlag ${DRT_LAG:-0,0,0} --secs $S --scale 1.6 --extra "PSPRECOMP_AUDIO=1 MP_FPS=60 $E" > $O.out 2>&1
  grep -q 'in_battle=True' $O.out && break
  echo "drt: try $try did not reach the battle, retrying" >&2
done
$H/claim.sh rp6 "rollback-rt $T" done; $H/claim.sh deck "rollback-rt $T" done
tail -1 $O.out
for s in A B; do f=$O/run_$s.log; [ -f $f ] || continue
  echo "$s build=$(grep -m1 -o 'runs build [0-9a-f]*' $f | cut -c12-19) ok=$(grep -c 'check at frame [0-9]* agrees' $f) differ=$(grep -c 'check at frame [0-9]* differs' $f) resyncs=$(grep -c 'resync from the state' $f) atrac_err=$(awk '/prediction and rollback start/{t=1} t&&/atrac3plus @/{n++} END{print n+0}' $f) held=$(grep -c "held frame lacks" $f) music_lines=$(grep -c "ATRAC\] music:" $f) music_silent=$(grep -h "ATRAC\] music:" $f | awk "{s+=\$8} END{print s+0}") rb=$(grep -h 'depth histogram' $f | tail -1 | cut -d: -f2 | tr -s ' ')"
done
R6=$(adb devices -l | awk '/Retroid/{print $1; exit}'); if [ -n "$R6" ] && adb -s "$R6" shell ls /sdcard/Android/media/org.psprecomp.game/game/env.txt >/dev/null 2>&1; then echo "WARNING: a test env.txt is LEFT on the RP6 (Android/media/.../game/env.txt): the user's game will boot the test setup; restore it now" >&2; else echo "RP6: no env.txt left (ok)"; fi
