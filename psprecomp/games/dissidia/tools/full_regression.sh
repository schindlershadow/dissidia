#!/bin/bash
# full_regression.sh: the full pre-release regression in one command (build, unit tests, tag-team regression, rollback suite, GPU battle smoke, PPSSPP compat).
#
#   full_regression.sh --work DIR [--out DIR] [--shaders] [--skip step[,step]] [--rollback-set SET] [--jobs N]
#
#   --work DIR          a work dir prepared like ~/dissidia/work_rel (symlinks to the shared work files, own build/); NO cloud.ini in it
#   --out DIR           results (default ~/dissidia/fullreg_<stamp>): driver.log, <step>.log, summary.txt, per-suite run dirs
#   --shaders           run collect_shaders.sh first (part of every release, docs: release notes how-to); commit android/shaders/ if it changed
#   --skip LIST         steps to leave out: pipeline, build_all, ctest, tagteam, rollback, battle, ppsspp
#   --rollback-set SET  rollback_suite.py set (default "all" = everything but the 10 min soak; "smoke" ~6 min)
#   --jobs N            parallel jobs for the tag-team and rollback suites (default 3)
#   --release           release run: the tag-team step also runs the extended (release-only) checks (tagteam_test.py --extended: the niche single-player regressions, docs/tag-team.md)
#
# Steps (each logs to <out>/<step>.log; a failing step does not stop the later ones, except the pipeline build):
#   pipeline   tools/pipeline.sh <work> --skip-analyze (recompile when inputs changed + runtime build)
#   build_all  cmake --build <work>/build (every target, keep going)          ctest      ctest in <work>/build
#   rb_hoststate tools/rb_hoststate_check.py (no game: every battle-hook global / static has a rollback class, docs/rb_hoststate.tsv)
#   tagteam    tools/tagteam_test.py --baseline --no-xdev [--extended with --release] (single player + 11 online two-copy checks, docs/tag-team.md)
#   rollback   tools/rollback_suite.py run --set all (1v1 + tag rollback scenarios, docs/rollback-qa.md; compare FAILs with its "Known failures")
#   battle     BT_GPU=1 tools/battle_test.py run --shots 5,20 (one fight to the HUD on the GPU path)
#   ppsspp     tools/ppsspp_compat_test.py: a Group Battle against a real PPSSPP stays in sync (~6 min; skipped on a machine without PPSSPP / the US ISO)
#
# EGL: when the NVIDIA driver does not answer (nvidia-smi fails, e.g. a driver/library mismatch after an update), the headless runs use Mesa's EGL
# vendor file (MP_EGL_VENDOR / BT_EGL_VENDOR); set them yourself to override. PSPRECOMP_CLOUD=0 is always set.
# FULLREG_NOTIFY_CMD: a command run at the end with the summary as its argument (e.g. a push notification).
# Exit status: 0 = every step passed, 1 = a step failed. ~1-1.5 h on an idle 20-thread host with --rollback-set all.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)   # psprecomp/
WORK= OUT= SHADERS= SKIP= RBSET=all JOBS=3 EXT=
while [ $# -gt 0 ]; do
  case "$1" in
    --work) WORK=$2; shift 2;; --out) OUT=$2; shift 2;; --shaders) SHADERS=1; shift;;
    --skip) SKIP=",$2,"; shift 2;; --rollback-set) RBSET=$2; shift 2;; --jobs) JOBS=$2; shift 2;; --release) EXT=--extended; shift;;
    -h|--help) sed -n '2,27p' "$0"; exit 0;;
    *) echo "unknown option $1" >&2; exit 2;;
  esac
done
[ -n "$WORK" ] || { echo "--work DIR is required" >&2; exit 2; }
WORK=$(cd "$WORK" && pwd) || exit 2
[ -e "$WORK/cloud.ini" ] && { echo "refusing: $WORK/cloud.ini exists (tests must never sync to a real cloud)" >&2; exit 2; }
OUT=${OUT:-$HOME/dissidia/fullreg_$(date +%m%d_%H%M%S)}
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
exec > >(tee -a "$OUT/driver.log") 2>&1

export PATH=$HOME/.cargo/bin:$PATH PSPRECOMP_CLOUD=0 PSPRECOMP_SPECTATE_DEBUG=1
if ! nvidia-smi -L >/dev/null 2>&1; then
  MESA=/usr/share/glvnd/egl_vendor.d/50_mesa.json
  export MP_EGL_VENDOR=${MP_EGL_VENDOR:-$MESA} BT_EGL_VENDOR=${BT_EGL_VENDOR:-$MESA}
  echo "NVIDIA driver not answering: EGL vendor $MP_EGL_VENDOR"
fi

declare -A RES
ORDER=()
step() { echo; echo "=== $(date +%T) $1"; ORDER+=("$1"); }
skip() { [[ "$SKIP" == *",$1,"* ]]; }
run() {   # run NAME CMD...: logs to OUT/NAME.log, records the exit status
  local name=$1; shift
  if skip "$name"; then echo "(skipped)"; RES[$name]=skip; return 0; fi
  "$@" > "$OUT/$name.log" 2>&1; RES[$name]=$?
  echo "$name: exit ${RES[$name]}"
}

if [ -n "$SHADERS" ]; then
  step shaders
  run shaders timeout 900 bash "$HERE/collect_shaders.sh"
  echo "android/shaders changes: $(git -C "$REPO" status --short android/shaders | wc -l) (commit them before tagging)"
fi

step pipeline
run pipeline bash "$HERE/pipeline.sh" "$WORK" --skip-analyze
if [ "${RES[pipeline]}" != 0 ] && [ "${RES[pipeline]}" != skip ]; then
  tail -30 "$OUT/pipeline.log"
  S="pipeline=FAIL (build broken, later steps not run)"; echo "$S" | tee "$OUT/summary.txt"
  [ -n "${FULLREG_NOTIFY_CMD:-}" ] && $FULLREG_NOTIFY_CMD "$S"
  exit 1
fi

step build_all
run build_all cmake --build "$WORK/build" -j"$(( $(nproc) / 2 ))" -- -k
step ctest
run ctest bash -c "cd '$WORK/build' && ctest --output-on-failure -j6 --timeout 600"
grep -E "tests passed|\(Failed\)|\*\*\*" "$OUT/ctest.log" 2>/dev/null | tail -20

step rb_hoststate
run rb_hoststate python3 "$HERE/rb_hoststate_check.py"   # every battle-hook global / static has a rollback class (docs/rb_hoststate.tsv)
tail -3 "$OUT/rb_hoststate.log" 2>/dev/null

step tagteam
run tagteam python3 "$HERE/tagteam_test.py" --work "$WORK" --out "$OUT/tagteam" --baseline --no-xdev $EXT --jobs "$JOBS"
grep -E "^\s*(PASS|FAIL)" "$OUT/tagteam.log" 2>/dev/null | tail -20
grep -E "^\s*(KNOWN-FAIL|SKIPPED)" "$OUT/tagteam.log" 2>/dev/null

step rollback
RBQA_WORK="$WORK" RBQA_RIG="$OUT/rollback_rig" run rollback python3 "$HERE/rollback_suite.py" run --set "$RBSET" --jobs "$JOBS" --out "$OUT/rollback"
tail -45 "$OUT/rollback.log" 2>/dev/null

step battle
BT_GPU=1 run battle python3 "$HERE/battle_test.py" run --work "$WORK" --out "$OUT/battle" --shots 5,20
tail -3 "$OUT/battle.log" 2>/dev/null

step ppsspp
run ppsspp python3 "$HERE/ppsspp_compat_test.py" --work "$WORK" --out "$OUT/ppsspp"
[ "${RES[ppsspp]}" = 77 ] && RES[ppsspp]=skip
tail -6 "$OUT/ppsspp.log" 2>/dev/null

echo; echo "=== summary"
S=""; FAIL=0
for k in "${ORDER[@]}"; do
  v=${RES[$k]:-?}
  case "$v" in 0) S+="$k=PASS ";; skip) S+="$k=skip ";; *) S+="$k=FAIL($v) "; FAIL=1;; esac
done
echo "$S" | tee "$OUT/summary.txt"
echo "logs: $OUT"
[ -n "${FULLREG_NOTIFY_CMD:-}" ] && $FULLREG_NOTIFY_CMD "$S"
exit $FAIL
