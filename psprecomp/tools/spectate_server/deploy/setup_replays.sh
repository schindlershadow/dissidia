#!/usr/bin/env bash
# Battle Replay uploads for the spectator site, start to finish:   sudo ./setup_replays.sh      (idempotent: run it again to update)
#                                                       undo it:   sudo ./setup_replays.sh remove
# The converter plays saves from strangers, so it runs under an account of its own, dissidia-replays (no login, no home, no sudo).
#   1. the account   2. its own copy of the game and the converter in /opt/dissidia-replays (root's, read only to it)   3. the queue in /var/lib/dissidia-replays/jobs
#   4. a test: a real replay goes through a queue of its own under the real service settings; nothing is changed on the site unless it passes
#   5. the service dissidia-replays   6. backup, then install.sh user (as the site's user); the old site comes back if the new one does not start
# Env: SITE_USER (who runs the site; default: who called sudo), REPLAY_WORK (that user's ~/dissidia/work_replayconv; README.md, "Uploaded replays"),
#      TEST_REPLAY (REPLAY_WORK/test/kuja), HTTP_PORT (8800), and what install.sh takes
set -Eeuo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; SRV="$(dirname "$HERE")"; CONV="$SRV/../../games/dissidia/tools/replay_convert.py"
ACC=dissidia-replays; OPT=/opt/$ACC; VAR=/var/lib/$ACC; UNIT=/etc/systemd/system/$ACC.service; TUNIT=/run/systemd/system/$ACC-test.service
say() { printf '\n== %s\n' "$*"; }
die() { printf '\nSTOPPED: %s\n' "$*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || die "run it with sudo:  sudo $0"
U="${SITE_USER:-${SUDO_USER:-}}"; [ -n "$U" ] && [ "$U" != root ] || die "call it with sudo from the account that runs the site (or set SITE_USER)"
UIDN="$(id -u "$U")"; GRP="$(id -gn "$U")"; UHOME="$(getent passwd "$U" | cut -d: -f6)"
PORT="${HTTP_PORT:-8800}"; WORK="${REPLAY_WORK:-$UHOME/dissidia/work_replayconv}"; TEST="${TEST_REPLAY:-$WORK/test/kuja}"
LIB="$UHOME/.local/lib/dissidia_spectate"; DATA="$UHOME/.local/share/dissidia_spectate"; WUNIT="$UHOME/.config/systemd/user/dissidia-spectate.service"
as_user() { runuser -u "$U" -- env HOME="$UHOME" USER="$U" XDG_RUNTIME_DIR="/run/user/$UIDN" "$@"; }
# the way the web server sees the disk (its unit)
as_web() { as_user systemd-run --user --quiet --wait --pipe --collect -p NoNewPrivileges=yes -p PrivateTmp=yes -p ProtectSystem=strict -p ProtectHome=read-only -p "ReadWritePaths=$VAR" "$@"; }
up() { local i; for ((i = 0; i < 30; i++)); do ! curl -fsS -o /dev/null "http://127.0.0.1:$PORT/healthz" 2>/dev/null || return 0; sleep 1; done; return 1; }

remove() {
  say "remove the converter, its account and its queue; the site and its matches stay"
  systemctl disable --now $ACC 2>/dev/null || true
  rm -f "$UNIT" "$TUNIT"; systemctl daemon-reload
  as_user python3 -I - "$DATA/config.json" <<'PY'
import json, os, sys
p = sys.argv[1]; c = json.load(open(p))
if c.pop("replay_jobs_dir", None) is not None:
    t = p + ".new"
    with open(os.open(t, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f: json.dump(c, f, indent=1)
    os.replace(t, p)
PY
  as_user systemctl --user restart dissidia-spectate; up || echo "WARNING: the site does not answer: journalctl --user -u dissidia-spectate"
  rm -rf "$OPT" "$VAR"; ! id $ACC >/dev/null 2>&1 || userdel $ACC
  echo "done"; exit 0
}
case "${1:-}" in "") ;; remove) remove ;; *) die "usage: sudo $0 [remove]" ;; esac

queue() {   # queue DIR: who may do what in it (replay_jobs.py). Neither account can swap a folder for a link: the top one is root's
  install -d -o root -g root -m 711 "$1"
  install -d -o "$U" -g "$GRP" -m 700 "$1/meta" "$1/tmp"
  install -d -o "$U" -g $ACC -m 750 "$1/in"
  install -d -o $ACC -g "$GRP" -m 2770 "$1/run" "$1/work" "$1/out"
}
unit() {    # unit JOBS strict|plain
  local files=""
  [ "$2" = plain ] || files="ProtectHome=yes\nProtectSystem=strict\nPrivateTmp=yes\nReadWritePaths=$1"
  sed -e "s|@ACC@|$ACC|g" -e "s|@OPT@|$OPT|g" -e "s|@JOBS@|$1|g" -e "s|^@FILES@$|$files|" "$HERE/dissidia-replays.service.in"
}
endtest() { systemctl stop $ACC-test 2>/dev/null || true; rm -f "$TUNIT"; systemctl daemon-reload; rm -rf "$VAR/test"; }
try() {     # try strict|plain: one real replay, put in and taken out by the site's user, converted by the new account
  local q="$VAR/test" id i; id="$(head -c 16 /dev/urandom | od -An -tx1 | tr -d ' \n')"
  endtest; queue "$q"; mkdir -p "${TUNIT%/*}"; unit "$q" "$1" > "$TUNIT"; systemctl daemon-reload
  install -d -o "$U" -g "$GRP" -m 755 "$q/tmp/$id"; for i in REPLAY.BIN PARAM.SFO WALK.BIN; do [ ! -f "$TEST/$i" ] || install -o "$U" -g "$GRP" -m 644 "$TEST/$i" "$q/tmp/$id/$i"; done
  as_web /usr/bin/mv "$q/tmp/$id" "$q/in/$id" || { echo "the web server cannot put uploads into $q"; return 1; }
  systemctl start $ACC-test || return 1
  for ((i = 0; i < 300; i++)); do
    [ ! -e "$q/out/$id/result.json" ] || break
    systemctl is-active -q $ACC-test || break
    sleep 1
  done
  journalctl -u $ACC-test -n 4 -o cat --no-pager 2>/dev/null | sed 's/^/   /' || true
  as_web /usr/bin/grep -q '"ok": true' "$q/out/$id/result.json" || return 1
  as_web /usr/bin/head -c 1 "$q/out/$id/replay.dspcrec" >/dev/null || { echo "the web server cannot read the result"; return 1; }
  as_web /usr/bin/rm -r "$q/out/$id" "$q/run/$id" "$q/in/$id" || { echo "the web server cannot clear the queue"; return 1; }
}

say "check"
for f in "$CONV" "$SRV/replay_worker.py" "$SRV/replay_jobs.py" "$HERE/dissidia-replays.service.in" "$SRV/../../../spectator/web/dist/index.html" "$DATA/config.json" "$LIB/spectate_server.py" \
         "$WORK/build/psprecomp_runtime" "$WORK/build/shaders.pack" "$WORK/disc0" "$WORK/ms0" "$TEST/REPLAY.BIN" "$TEST/PARAM.SFO"; do [ -e "$f" ] || die "missing: $f"; done
for c in bwrap prlimit runuser systemd-run python3 curl; do command -v $c >/dev/null || die "missing program: $c"; done
as_user systemctl --user is-active -q dissidia-spectate || die "the site's service (dissidia-spectate of $U) is not running"
need=$(( $(du -sLk "$WORK/disc0" | cut -f1) + $(du -sk "$DATA" | cut -f1) + 1048576 )); [ "$(df --output=avail -k /opt | tail -1)" -gt "$need" ] || die "not enough free space in /opt (need $((need / 1048576)) GB)"
echo "ok: site of $U, port $PORT"

say "1. account $ACC"
if id $ACC >/dev/null 2>&1; then echo "exists"; else useradd --system --user-group --no-create-home --home-dir /nonexistent --shell /usr/sbin/nologin $ACC; echo "created"; fi

say "2. game and converter in $OPT (the disc is copied: 1.7 GB, once)"
umask 027
install -d -o root -g $ACC -m 750 "$OPT"
rm -rf "$OPT/new"; mkdir -p "$OPT/new/lib" "$OPT/new/work/build"
cp "$CONV" "$SRV/replay_worker.py" "$SRV/replay_jobs.py" "$OPT/new/lib/"
cp "$WORK/build/psprecomp_runtime" "$WORK/build/shaders.pack" "$OPT/new/work/build/"; cp "$WORK"/eboot_image.bin "$WORK"/EBOOT.dec.elf "$WORK"/OVL_*.bin "$OPT/new/work/"; cp -rL "$WORK/ms0" "$OPT/new/work/ms0"
size() { (cd "$1" && find -L . -type f -printf '%P %s\n' | sort | sha256sum); }
if [ ! -d "$OPT/disc0" ] || [ "$(size "$OPT/disc0")" != "$(size "$WORK/disc0")" ]; then rm -rf "$OPT/disc0" "$OPT/disc0.new"; cp -rL "$WORK/disc0" "$OPT/disc0.new"; mv "$OPT/disc0.new" "$OPT/disc0"; fi
ln -s "$OPT/disc0" "$OPT/new/work/disc0"
chown -R root:$ACC "$OPT/new" "$OPT/disc0"; chmod -R u=rwX,g=rX,o= "$OPT/new" "$OPT/disc0"; chmod 750 "$OPT/new/work/build/psprecomp_runtime"
if systemctl is-active -q $ACC; then systemctl stop $ACC; fi
for d in lib work; do rm -rf "${OPT:?}/$d"; mv "$OPT/new/$d" "$OPT/$d"; done; rmdir "$OPT/new"
echo "ok"

say "3. queue in $VAR/jobs"
install -d -o root -g root -m 711 "$VAR"; queue "$VAR/jobs"; chmod o-rwx "$DATA"
echo "ok"

say "4. test: a real replay through the new account (up to a few minutes)"
trap 'endtest' EXIT
MODE=strict
if ! try strict; then
  echo "not with the home folders hidden from the service (Ubuntu's AppArmor can keep the game's sandbox from starting that way); once more without"
  MODE=plain; try plain || die "the converter does not work under $ACC. The site was not touched. Look at: journalctl -u $ACC-test"
fi
trap - EXIT; endtest
for f in "$DATA/config.json" "$DATA/spectate.db"; do ! runuser -u $ACC -- head -c 1 "$f" >/dev/null 2>&1 || die "$ACC can read $f. The site was not touched."; done
echo "ok: converted, and $ACC cannot read the site's config or database"

umask 022
say "5. service $ACC"
unit "$VAR/jobs" $MODE > "$UNIT"; chmod 644 "$UNIT"; systemctl daemon-reload; systemctl enable $ACC; systemctl restart $ACC; sleep 2
systemctl is-active -q $ACC || die "it does not stay up: journalctl -u $ACC. The site was not touched."

BAK="$DATA/backup_$(date +%Y%m%d_%H%M%S)"
say "6. the site: backup in $BAK, then the update"
as_user python3 -I - "$DATA" "$BAK" "$LIB" "$WUNIT" <<'PY'
import os, shutil, sqlite3, sys
data, bak, lib, unit = sys.argv[1:]; os.umask(0o077); os.mkdir(bak)
a = sqlite3.connect(data + "/spectate.db"); b = sqlite3.connect(bak + "/spectate.db"); a.backup(b); b.close(); a.close()
if os.path.exists(data + "/analytics.db"): a = sqlite3.connect(data + "/analytics.db"); b = sqlite3.connect(bak + "/analytics.db"); a.backup(b); b.close(); a.close()
shutil.copy2(data + "/config.json", bak); shutil.copytree(lib, bak + "/lib"); shutil.copy2(unit, bak)
PY
back() {
  trap - ERR; echo; echo "the new site does not work: putting the old one back"
  as_user bash -c 'rm -rf "$2" && cp -r "$1/lib" "$2" && cp -p "$1/config.json" "$3/config.json" && cp -p "$1/dissidia-spectate.service" "$4" && systemctl --user daemon-reload && systemctl --user restart dissidia-spectate' _ "$BAK" "$LIB" "$DATA" "$WUNIT" \
    || die "that failed too. Everything of the old site is in $BAK"
  up || die "the old site was put back but does not answer: journalctl --user -u dissidia-spectate. Everything of it is in $BAK"
  die "the old site is back and answers (its database was not changed back; a copy is in $BAK)"
}
trap back ERR
since="$(as_user systemctl --user show -p ActiveEnterTimestampMonotonic --value dissidia-spectate)"
as_user SKIP_BUILD=1 HTTP_PORT="$PORT" REPLAY_JOBS="$VAR/jobs" bash "$HERE/install.sh" user
if [ "$since" = "$(as_user systemctl --user show -p ActiveEnterTimestampMonotonic --value dissidia-spectate)" ]; then
  trap - ERR; say "ALMOST DONE: you chose not to restart the site. Uploads start with:  systemctl --user restart dissidia-spectate"; exit 0; fi
code="$(curl -s -o /dev/null -w '%{http_code}' "http://127.0.0.1:$PORT/watch/api/me/replays")"
[ "$code" = 401 ] || { echo "/api/me/replays answers $code, not 401"; false; }
trap - ERR
systemctl is-active -q $ACC || die "the site is up, but $ACC stopped: journalctl -u $ACC"
say "DONE. Players can upload replays: My matches > Upload a replay"
echo "Service: systemctl status $ACC     log: journalctl -u $ACC -f     undo: sudo $0 remove     backup: $BAK"
[ $MODE = strict ] || echo "(The service could not be given a view of the disk without the home folders. The game itself still never sees them.)"
