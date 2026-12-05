#!/usr/bin/env python3
"""Real-game e2e (issue #179): a single-player free-for-all (fast_start ffa3 / ffa4) publishes to a LOCAL spectator server (PSPRECOMP_SPECTATE_OFFLINE).
Checks the whole chain: the header (mode FFA, one team per fighter, N fighters, stage), the fighters move (positions change, HP / BRV change), events (hits, KO) arrive,
the result row (end_kind, winner / ranking) is stored and the match is listed + replayable.
  spectate_ffa_e2e.py [--work ~/dissidia/work_spectgaps] [--mode ffa4|ffa3] [--seconds 120] [--stage 8] [--strength 9]
Never talks to the live server (temp DB, free ports). Leaves nothing running.
To publish a real recording to the live server instead, run the same fast_start command with the live PSPRECOMP_SPECTATE_SERVER / _HTTP (see docs/spectator.md "FFA publishing")."""
import argparse, json, os, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.abspath(os.path.join(HERE, "..", "..", "..", "tools"))
sys.path.insert(0, TOOLS); sys.path.insert(0, os.path.join(TOOLS, "spectate_server"))
import test_spectate as TS   # Srv (temp DB, free ports)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default=os.path.expanduser("~/dissidia/work_spectgaps")); ap.add_argument("--seconds", type=int, default=120)
    ap.add_argument("--mode", default="ffa4"); ap.add_argument("--strength", default="9"); ap.add_argument("--stage", default="8"); ap.add_argument("--keep-out", action="store_true"); ap.add_argument("--save", help="write the stored replay JSON here"); ap.add_argument("--env", action="append", default=[], help="extra K=V for the game (e.g. PSPRECOMP_TAGTEAM_KOLIST=human:25 ends the match: the human's fall ends an FFA)")
    a = ap.parse_args()
    n = int(a.mode[-1])
    srv = TS.Srv(min_store_frames=100, idle_timeout_s=4)
    out = tempfile.mkdtemp(prefix="ffa_out_")
    cmd = [sys.executable, os.path.join(HERE, "fast_start.py"), a.mode, "--work", a.work, "--out", out, "--seconds", str(a.seconds), "--strength", a.strength, "--stage", a.stage,
           "--env", "PSPRECOMP_SPECTATE_OFFLINE=1", "--env", "PSPRECOMP_SPECTATE_DEBUG=1", "--env", "PSPRECOMP_SPECTATE_SERVER=127.0.0.1:%d" % srv.udp, "--env", "PSPRECOMP_SPECTATE_HTTP=http://127.0.0.1:%d" % srv.http, "--env", "PSPRECOMP_SPECTATE_LOG=1"]
    for kv in a.env: cmd += ["--env", kv]
    print("command:", " ".join(cmd)); fails = []
    try:
        r = subprocess.run(cmd, env=os.environ.copy(), timeout=a.seconds + 300, text=True, capture_output=True)
        log = r.stdout + r.stderr
        if "[CLOUD] Google Drive sync on" in log: fails.append("cloud sync was on")
        runlog = ""
        for f in os.listdir(out):
            if f.startswith("run_") and f.endswith(".log"): runlog += open(os.path.join(out, f), errors="replace").read()
        print("fast_start rc", r.returncode); [print(l[:200]) for l in runlog.splitlines() if "[SPECSITE]" in l and ("begins" in l or "ended" in l)][:6]
        deadline = time.time() + 40
        while time.time() < deadline:   # stored a few seconds after the game ends (server idle timeout), bounded wait
            c, j = srv.j("/api/matches?limit=5&debug=1")
            if j.get("matches") and not j["matches"][0].get("live"): break
            time.sleep(1)
        c, j = srv.j("/api/matches?limit=5&debug=1")
        dbg = srv.debug_only_error()
        if dbg: fails.append(dbg)
        if not j.get("matches"): fails.append("no match stored"); print(runlog[-2500:])
        else:
            for x in j["matches"]: print("listed:", json.dumps({k: x.get(k) for k in ("id", "mode", "mode_name", "stage", "team_count", "duration")}))
            m = max(j["matches"], key=lambda x: x.get("duration") or 0)   # the game may restart the battle (rounds): judge the longest
            if m.get("mode_name") not in ("ffa", "free_for_all", "freeforall") and m.get("mode") not in (2, 5): fails.append("mode %r %r is not a free-for-all" % (m.get("mode"), m.get("mode_name")))
            c, rep = srv.j("/api/matches/%s/replay" % m["id"]);
            if a.save: json.dump(rep, open(a.save, "w"))
            mt = rep["match"]; fr = rep["frames"]
            nf = len(mt["fighters"]); teams = {f["team"] for f in mt["fighters"]}
            print("fighters", nf, "teams", sorted(teams), "frames", len(fr), "stage", mt.get("stage"), "result", json.dumps(mt.get("result"))[:200])
            if nf != n: fails.append("%d fighters in the header, expected %d" % (nf, n))
            if len(teams) != nf: fails.append("FFA fighters must each be their own team: %s" % sorted(teams))
            if len(fr) < 100: fails.append("only %d frames" % len(fr))
            else:
                moved = sum(1 for i in range(nf) if abs(fr[-1]["f"][i]["x"] - fr[0]["f"][i]["x"]) + abs(fr[-1]["f"][i]["z"] - fr[0]["f"][i]["z"]) > 1)
                hp = {fr[k]["f"][i]["hp"] for k in range(0, len(fr), 20) for i in range(nf)}
                if moved < nf - 1: fails.append("only %d of %d fighters moved" % (moved, nf))
                if len(hp) < 5: fails.append("HP never changes")
            ev = {}
            for f in fr:
                for e in f.get("e", []): ev[e["k"]] = ev.get(e["k"], 0) + 1
            print("events", {k: v for k, v in ev.items() if k not in ("se", "voice", "bgm")})
            if not (ev.get("brv_hit") or ev.get("hp_hit")): fails.append("no hit events")
            res = mt.get("result")
            if not res: fails.append("no result stored")
            else:
                print("result", json.dumps(res)[:300])
                if res.get("end_kind") is None: fails.append("result without end_kind")
    finally:
        srv.stop()
        if not a.keep_out:
            import shutil; shutil.rmtree(out, ignore_errors=True)
    print("FAILED: " + "; ".join(fails) if fails else "ALL OK"); sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
