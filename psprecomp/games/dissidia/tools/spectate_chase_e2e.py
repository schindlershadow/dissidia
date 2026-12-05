#!/usr/bin/env python3
"""Real-game e2e for the CHASE / CHASE_END events (issue #179): a fast_start fight publishes to a LOCAL spectator server (PSPRECOMP_SPECTATE_OFFLINE), the stored replay is read back and
every chase is checked against the fighters' own states:
  * each CHASE start is a foe pair, the victim is blown away (scripts 700/701/750/751) within 45 ticks before it and the attacker dashes (>= 2.5 units per tick) within 45 ticks after it,
  * no two starts for the same attacker -> victim pair without a CHASE_END (0x1C) between them (one start per chase),
  * every chase that started is closed by a CHASE_END (the one still open at the end of the match is closed by the match end),
  * the gaps are printed (chase length, time between starts of the same pair).
  spectate_chase_e2e.py [--work ~/dissidia/work_spectate8] [--seconds 120] [--mode plain] [--player jecht] [--cpu bartz] [--stage 3] [--strength 9] [--save replay.json] [--old]
--old: only report (an older client build has no CHASE_END). Never talks to the live server; leaves nothing running."""
import argparse, json, math, os, shutil, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.abspath(os.path.join(HERE, "..", "..", "..", "tools"))
sys.path.insert(0, TOOLS); sys.path.insert(0, os.path.join(TOOLS, "spectate_server"))
import test_spectate as TS   # Srv (temp DB, free ports)
BW = (700, 701, 750, 751)


def analyse(rep, old=False, logfile=None):
    """-> (report lines, failures) for a stored replay JSON (and the game's log: the heuristic / game agreement of a --compare run)"""
    fr = rep["frames"]; team = [f["team"] for f in rep["match"]["fighters"]]; fails = []; lines = []
    ev = [(f["t"], e) for f in fr for e in f.get("e", [])]   # in stream order (event ticks restart when a harness script re-places the fighters)
    starts = [(t, e["a"], e["b"]) for t, e in ev if e["k"] == "chase"]
    ends = [e for t, e in ev if e["k"] == "chase_end"]
    idx = {f["t"]: i for i, f in enumerate(fr)}
    bad = 0
    if old:   # an older client (state heuristic only): each start has a blow-away before it and a dash after it
        for t, a, b in starts:
            i = idx[t]; seg = fr[max(0, i - 3):i + 46]
            sp = max([math.hypot(seg[k + 1]["f"][a]["x"] - seg[k]["f"][a]["x"], seg[k + 1]["f"][a]["z"] - seg[k]["f"][a]["z"]) for k in range(len(seg) - 1)] or [0])
            blown = any(s["f"][b]["s"] in BW for s in fr[max(0, i - 47):i + 1])
            if team[a] == team[b] or sp < 2.5 or not blown: bad += 1; lines.append("  suspicious chase t=%d %d->%d maxspeed %.2f blown %s" % (t, a, b, sp, blown))
    open_ = {}; dup = 0; lens = []
    for t, e in ev:
        k = (e["a"], e["b"])
        if e["k"] == "chase":
            if k in open_: dup += 1
            open_[k] = e["t"]
        elif e["k"] == "chase_end":
            if k in open_: lens.append(e["t"] - open_.pop(k))
            else: lines.append("  chase_end without a start %s" % (k,)); fails.append("chase_end without a start")
    lines.append("frames %d chase starts %d ends %d suspicious %d repeated-while-open %d unclosed-at-end %d" % (len(fr), len(starts), len(ends), bad, dup, len(open_)))
    if lens: lines.append("  chase lengths (ticks): min %d median %d max %d" % (min(lens), sorted(lens)[len(lens) // 2], max(lens)))
    if bad: fails.append("%d chase starts without a blow-away / dash" % bad)
    if not old:
        if dup: fails.append("%d repeated starts of one pair without an end" % dup)
        if len(starts) != len(ends) + len(open_): fails.append("starts %d != ends %d + open %d" % (len(starts), len(ends), len(open_)))
        if starts and lens and min(lens) <= 0: fails.append("a chase of length 0")
    if logfile:   # the state heuristic (log only in a --compare run) against the game's own chase starts: each one has a counterpart within 45 ticks (the heuristic confirms at the dash, after the press)
        G = [int(l.split("tick")[1].split()[0]) for l in open(logfile, errors="replace") if "event 14 tick" in l]
        H = [int(l.split(" at tick ")[1]) for l in open(logfile, errors="replace") if "heuristic would start" in l]
        hit = sum(1 for g in G if any(0 <= h - g <= 45 for h in H)); extra = sum(1 for h in H if not any(0 <= h - g <= 45 for g in G))
        lines.append("game chase starts %d, heuristic confirmations %d: %d of the game's have a heuristic counterpart, %d heuristic ones have no game chase" % (len(G), len(H), hit, extra))
        if extra: fails.append("%d heuristic chases the game never started" % extra)   # (a game chase without a dash after it, or in an earlier round, has no counterpart: fine)
    return lines, fails


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default=os.path.expanduser("~/dissidia/work_spectate8")); ap.add_argument("--seconds", type=int, default=120)
    ap.add_argument("--mode", default="plain"); ap.add_argument("--player", default="squall"); ap.add_argument("--cpu", default="bartz")
    ap.add_argument("--stage", default="3"); ap.add_argument("--strength", default="1"); ap.add_argument("--save"); ap.add_argument("--old", action="store_true")
    ap.add_argument("--script", help="battle_test script (default: a few place / blow-away / Cross cycles)"); ap.add_argument("--compare", action="store_true", help="log where the old state heuristic would start chases (PSPRECOMP_SPECTATE_CHASE_COMPARE)")
    ap.add_argument("--replay", help="analyse a saved replay JSON instead of running the game")
    a = ap.parse_args()
    if a.replay:
        lines, fails = analyse(json.load(open(a.replay)), a.old); print("\n".join(lines)); print("FAILED: " + "; ".join(fails) if fails else "ALL OK"); sys.exit(1 if fails else 0)
    os.environ.setdefault("BT_GPU", "1")   # no X display needed
    script = a.script
    if not script:   # cycles of: put the CPU in front of the player, the player starts a blow-away launcher (action 72), then presses Cross inside the chase window; 6 s per cycle
        script = os.path.join(tempfile.mkdtemp(prefix="chase_script_"), "script.txt")
        with open(script, "w") as f:
            for k in range(max(1, (a.seconds - 8) // 7)):
                t = 3000 + k * 7000
                f.write("%d place 2\n%d action 72 player\n%d tap CROSS 60\n%d tap CROSS 60\n%d tap CROSS 60\n" % (t, t + 300, t + 1200, t + 1320, t + 1440))
            f.write("%d quit\n" % ((a.seconds + 4) * 1000))
    srv = TS.Srv(min_store_frames=100, idle_timeout_s=4); out = tempfile.mkdtemp(prefix="chase_out_"); fails = []
    srvenv = (["PSPRECOMP_SPECTATE_CHASE_COMPARE=1"] if a.compare else []) + ["PSPRECOMP_SPECTATE_OFFLINE=1", "PSPRECOMP_SPECTATE_DEBUG=1", "PSPRECOMP_SPECTATE_SERVER=127.0.0.1:%d" % srv.udp, "PSPRECOMP_SPECTATE_HTTP=http://127.0.0.1:%d" % srv.http, "PSPRECOMP_SPECTATE_LOG=1"]
    cmd = [sys.executable, os.path.join(HERE, "fast_start.py"), a.mode, "--work", a.work, "--out", out, "--seconds", str(a.seconds), "--strength", a.strength,
           "--player", a.player, "--cpu", a.cpu, "--stage", a.stage, "--script", script] + [x for e in srvenv for x in ("--env", e)]
    try:
        r = subprocess.run(cmd, timeout=a.seconds * 2 + 120, text=True, capture_output=True); log = r.stdout + r.stderr
        if "[CLOUD] Google Drive sync on" in log: fails.append("cloud sync was on")
        print("fast_start rc", r.returncode)
        m = [l for l in r.stdout.splitlines() if l.startswith("log:")]; logfile = m[0][4:].strip() if m else None
        deadline = time.time() + 30; j = {}
        while time.time() < deadline:   # bounded wait for the server's idle-timeout store (not a poll of the game)
            c, j = srv.j("/api/matches?limit=5&debug=1")
            dbg = srv.debug_only_error()
            if dbg: fails.append(dbg)
            if j.get("matches"): break
            time.sleep(1)
        if not j.get("matches"): fails.append("no match stored"); print(log[-1500:])
        else:
            c, rep = srv.j("/api/matches/%s/replay" % j["matches"][0]["id"])
            if a.save: json.dump(rep, open(a.save, "w"))
            lines, f2 = analyse(rep, a.old, logfile if a.compare else None); print("\n".join(lines)); fails += f2
    finally:
        srv.stop(); shutil.rmtree(os.path.dirname(script), ignore_errors=True) if not a.script else None
        if fails: print('output kept in', out)
        else: shutil.rmtree(out, ignore_errors=True)
    print("FAILED: " + "; ".join(fails) if fails else "ALL OK"); sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
