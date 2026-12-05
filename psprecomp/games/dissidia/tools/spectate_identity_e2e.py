#!/usr/bin/env python3
"""Real-game e2e (issue #179): a fast_start fight publishes to a LOCAL spectator server (PSPRECOMP_SPECTATE_OFFLINE) with a MOCK Discord id and a sidecar dir.
Checks: (1) the server stored the identity fields (Discord id hashed, never in clear; sidecar uuid == the file the game wrote), (2) CHASE events are rare and each
one is followed by the attacker's dash (the old heuristic fired on every blow-away), (3) the match is stored.
  spectate_identity_e2e.py [--work ~/dissidia/work_spectate7] [--seconds 90] [--mode plain] [--strength 9]
Never talks to the live server. Leaves nothing running."""
import argparse, json, math, os, shutil, sqlite3, subprocess, sys, tempfile, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.abspath(os.path.join(HERE, "..", "..", "..", "tools"))
sys.path.insert(0, TOOLS); sys.path.insert(0, os.path.join(TOOLS, "spectate_server"))
import test_spectate as TS   # Srv (temp DB, free ports)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default=os.path.expanduser("~/dissidia/work_spectate7")); ap.add_argument("--seconds", type=int, default=90)
    ap.add_argument("--mode", default="plain"); ap.add_argument("--strength", default="9")
    a = ap.parse_args()
    srv = TS.Srv(min_store_frames=100, idle_timeout_s=4)
    side = tempfile.mkdtemp(prefix="sidecar_"); out = tempfile.mkdtemp(prefix="e2e_out_")
    did = "445566778899001122"
    env = dict(os.environ, PSPRECOMP_SPECTATE_OFFLINE="1", PSPRECOMP_SPECTATE_DEBUG="1", PSPRECOMP_SPECTATE_SERVER="127.0.0.1:%d" % srv.udp, PSPRECOMP_SPECTATE_HTTP="http://127.0.0.1:%d" % srv.http,
               PSPRECOMP_SPECTATE_DISCORD_ID=did, PSPRECOMP_SPECTATE_SIDECAR_DIR=side, PSPRECOMP_SPECTATE_LOG="1")
    cmd = [sys.executable, os.path.join(HERE, "fast_start.py"), a.mode, "--work", a.work, "--out", out, "--seconds", str(a.seconds), "--strength", a.strength,
           "--env", "PSPRECOMP_SPECTATE_OFFLINE=1", "--env", "PSPRECOMP_SPECTATE_DEBUG=1", "--env", "PSPRECOMP_SPECTATE_SERVER=127.0.0.1:%d" % srv.udp, "--env", "PSPRECOMP_SPECTATE_HTTP=http://127.0.0.1:%d" % srv.http,
           "--env", "PSPRECOMP_SPECTATE_DISCORD_ID=" + did, "--env", "PSPRECOMP_SPECTATE_SIDECAR_DIR=" + side, "--env", "PSPRECOMP_SPECTATE_LOG=1"]
    fails = []
    try:
        r = subprocess.run(cmd, env=env, timeout=a.seconds + 240, text=True, capture_output=True)
        log = r.stdout + r.stderr
        if "[CLOUD] Google Drive sync on" in log: fails.append("cloud sync was on"); 
        print("fast_start rc", r.returncode, "identity lines:", [l for l in log.splitlines() if "identity" in l][:4])
        uid = open(os.path.join(side, "DSPLAYER.UID")).read().strip() if os.path.exists(os.path.join(side, "DSPLAYER.UID")) else ""
        if len(uid) != 36: fails.append("no sidecar uuid written")
        deadline = time.time() + 30
        while time.time() < deadline:   # the match is stored a few seconds after the game ends
            c, j = srv.j("/api/matches?limit=5&debug=1")
            if j.get("matches"): break
            time.sleep(1)    # (bounded wait for the server's idle-timeout store, not a poll of the game)
        db = sqlite3.connect(srv.tmp + "/t.db"); db.row_factory = sqlite3.Row
        ident = [dict(x) for x in db.execute("SELECT * FROM pub_ident")]
        if not ident: fails.append("server has no identity row")
        else:
            row = ident[0]
            if row["uuid"] != uid: fails.append("server uuid %r != sidecar %r" % (row["uuid"], uid))
            if not row["discord"] or did in row["discord"]: fails.append("discord not stored hashed")
        raw = open(srv.tmp + "/t.db", "rb").read()
        if did.encode() in raw: fails.append("the Discord id is in the DB in clear")
        c, j = srv.j("/api/matches?limit=5&debug=1")
        dbg = srv.debug_only_error()
        if dbg: fails.append(dbg)
        if not j.get("matches"): fails.append("no match stored"); print(log[-1500:])
        else:
            mid = j["matches"][0]["id"]
            c, rep = srv.j("/api/matches/%s/replay" % mid)
            fr = rep["frames"]; team = [f["team"] for f in rep["match"]["fighters"]]
            chase = [(i, e) for i, f in enumerate(fr) for e in f.get("e", []) if e["k"] == "chase"]
            bw = 0; prev = [0] * len(team)
            for f in fr:
                for k, s in enumerate(f["f"]):
                    if s["s"] in (700, 701, 750, 751) and prev[k] not in (700, 701, 750, 751): bw += 1
                    prev[k] = s["s"]
            bad = 0
            for i, e in chase:
                a_, b_ = e["a"], e["b"]; seg = fr[max(0, i - 3):i + 45]
                sp = [math.hypot(seg[k + 1]["f"][a_]["x"] - seg[k]["f"][a_]["x"], seg[k + 1]["f"][a_]["z"] - seg[k]["f"][a_]["z"]) for k in range(len(seg) - 1)]
                print("chase", i, a_, b_, "maxsp %.2f" % max(sp), "teams", team[a_], team[b_]); bad += 1 if (max(sp) < 2.5 or team[a_] == team[b_]) else 0
            print("frames", len(fr), "blow-away starts", bw, "chase events", len(chase), "without a dash", bad)
            if bad: fails.append("%d chase events without an attacker dash" % bad)
            if chase and len(chase) > max(1, bw // 2): fails.append("too many chase events vs blow-aways")
    finally:
        srv.stop(); shutil.rmtree(side, ignore_errors=True)
    print("FAILED: " + "; ".join(fails) if fails else "ALL OK"); sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
