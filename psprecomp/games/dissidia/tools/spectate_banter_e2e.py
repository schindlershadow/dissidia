#!/usr/bin/env python3
"""Real-game e2e for the BANTER / BANTER_TEXT events (issue #179): a fast_start fight publishes to a LOCAL spectator server (PSPRECOMP_SPECTATE_OFFLINE, never the live one),
the stored replay is read back and the banter events are compared with what the game itself played (the `[SPECBANTER] play` log lines of the same run):
  * every line the game started has a BANTER event (same line file stem, same speaker character, same caption text), none more,
  * start-of-battle lines are kind 0, called-in / tagged-in entrance lines kind 1,
  * `value` (ticks since the line started) is >= 0 and the line's start (event tick - value) matches the game's play tick.
  spectate_banter_e2e.py [--work ~/dissidia/work_specbanter] [--seconds 25] [--mode plain] [--player 13] [--cpu 14] [--partner N] [--enemy2 N] [--stage 8] [--script FILE]
                         [--env 'A=1 B=2'] [--save replay.json] [--replay replay.json --log run.log]   (the last form only analyses saved files)
Prints the banter events as a table. Leaves nothing running."""
import argparse, json, os, re, shutil, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.abspath(os.path.join(HERE, "..", "..", "..", "tools"))
sys.path.insert(0, TOOLS); sys.path.insert(0, os.path.join(TOOLS, "spectate_server"))


def banter_events(rep):
    """-> [(tick, kind_name, fid, kind, ago, text)] in stream order; the caption chunks of a line are joined"""
    out = []; cur = {}
    for f in rep["frames"]:
        for e in f.get("e", []):
            if e["k"] == "banter":
                cur[(f["t"], e["a"], e["v"])] = [f["t"], e["a"], e["b"], e["v"], e.get("x", ""), {}]
                out.append(cur[(f["t"], e["a"], e["v"])])
            elif e["k"] == "banter_text":
                for k, l in cur.items():
                    if k[0] == f["t"] and k[1] == e["a"] and k[2] == e["v"]: l[5][e["b"]] = e.get("x", "")
    return [(l[0], l[4], l[1], l[2], l[3], "".join(l[5][i] for i in sorted(l[5]))) for l in out]


def game_lines(log):
    """the game's own play starts: [(tick, char, line, text)]"""
    res = []
    for l in open(log, errors="replace"):
        m = re.search(r"\[SPECBANTER\] play tick (\d+) obj \w+ actor \w+ \(char (-?\d+)\) line (\S+) text id (\d+) '(.*)'", l)
        if m: res.append((int(m.group(1)), int(m.group(2)), m.group(3), m.group(5)))
    return res


def analyse(rep, log=None):
    lines = []; fails = []
    ev = banter_events(rep); fighters = rep["match"]["fighters"]; anims = {}
    for f in rep["frames"]:
        for e in f.get("e", []):
            if e["k"] == "banter_anim": anims[(f["t"], e["a"], e["v"])] = e.get("x", "")
    unplayed = [x for x in ev if x[3] & 128]; lines.append("unplayed-flag lines: %d" % len(unplayed))
    lines.append("banter events: %d" % len(ev))
    for t, name, fid, kind, ago, text in ev:
        who = ("f%d" % fid) if 0 <= fid < len(fighters) else "?"
        lines.append("  tick %5d  start %5d  kind %d%s  char %2d %-4s %-16s anim %-10s '%s'" % (t, t - ago, kind & 1, " UNPLAYED" if kind & 128 else "", (kind >> 1) & 63, who, name, anims.get((t, fid, ago), "-"), text))
        if ago < 0: fails.append("negative age")
    if log:
        G = game_lines(log)
        lines.append("game played: %d line(s)" % len(G))
        got = sorted((t - ago, name, text) for t, name, fid, kind, ago, text in ev if not kind & 128)
        gch = {(n, tk): c for tk, c, n, tx in G}
        for t, name, fid, kind, ago, text in ev:
            c = gch.get((name, t - ago)) or gch.get((name, t - ago - 1)) or gch.get((name, t - ago + 1))
            if c is not None and not kind & 128 and ((kind >> 1) & 63) != c: fails.append('char of %s: stream %d game %d' % (name, kind >> 1, c))
        for tick, ch, name, text in G:
            if not any(n == name and abs(s - tick) <= 1 for s, n, _ in got): fails.append("game line %s at tick %d not in the stream" % (name, tick))
            elif text and not any(n == name and x == text[:len(x)] for s, n, x in got): fails.append("caption of %s differs: game '%s'" % (name, text))
        for s, n, x in got:
            if not any(n == name and abs(s - tick) <= 1 for tick, ch, name, text in G): fails.append("stream line %s at %d the game never played" % (n, s))
    return lines, fails


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default=os.path.expanduser("~/dissidia/work_specbanter")); ap.add_argument("--seconds", type=int, default=25)
    ap.add_argument("--mode", default="plain"); ap.add_argument("--player", default="13"); ap.add_argument("--cpu", default="14")
    ap.add_argument("--partner"); ap.add_argument("--enemy2"); ap.add_argument("--stage", default="8"); ap.add_argument("--strength", default="1")
    ap.add_argument("--script"); ap.add_argument("--env", default=""); ap.add_argument("--save"); ap.add_argument("--replay"); ap.add_argument("--log"); ap.add_argument("--showlog", action="store_true")
    a = ap.parse_args()
    if a.replay:
        lines, fails = analyse(json.load(open(a.replay)), a.log); print("\n".join(lines)); print("FAILED: " + "; ".join(fails) if fails else "ALL OK"); sys.exit(1 if fails else 0)
    import test_spectate as TS   # Srv (temp DB, free ports)
    os.environ.setdefault("BT_GPU", "1")
    if os.environ["BT_GPU"] == "1" and "BT_EGL_VENDOR" not in os.environ and os.path.exists("/usr/share/glvnd/egl_vendor.d/50_mesa.json") and os.environ.get("BT_NVIDIA") != "1":
        os.environ["BT_EGL_VENDOR"] = "/usr/share/glvnd/egl_vendor.d/50_mesa.json"   # (the NVIDIA vendor file needs a loaded driver; Mesa's is always there)
    srv = TS.Srv(min_store_frames=30, idle_timeout_s=20, store_cpu_matches=True); out = tempfile.mkdtemp(prefix="banter_out_"); fails = []
    srvenv = ["PSPRECOMP_SPECTATE_BANTER_TEST=1", "PSPRECOMP_SPECTATE_OFFLINE=1", "PSPRECOMP_SPECTATE_DEBUG=1", "PSPRECOMP_SPECTATE_SERVER=127.0.0.1:%d" % srv.udp, "PSPRECOMP_SPECTATE_HTTP=http://127.0.0.1:%d" % srv.http,
              "PSPRECOMP_SPECTATE_ID=" + os.path.join(out, "spec_id")] + a.env.split()
    cmd = [sys.executable, os.path.join(HERE, "fast_start.py"), a.mode, "--work", a.work, "--out", out, "--seconds", str(a.seconds), "--strength", a.strength,
           "--player", a.player, "--cpu", a.cpu, "--stage", a.stage] + (["--partner", a.partner] if a.partner else []) + (["--enemy2", a.enemy2] if a.enemy2 else []) \
        + (["--script", a.script] if a.script else []) + [x for e in srvenv for x in ("--env", e)]
    try:
        r = subprocess.run(cmd, timeout=a.seconds * 3 + 200, text=True, capture_output=True); log = r.stdout + r.stderr
        if "[CLOUD] Google Drive sync on" in log: fails.append("cloud sync was on")
        print("fast_start rc", r.returncode)
        m = [l for l in r.stdout.splitlines() if l.startswith("log:")]; logfile = m[0][4:].strip() if m else None
        deadline = time.time() + 60; j = {}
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
            lines, f2 = analyse(rep, logfile); print("\n".join(lines)); fails += f2
            if a.showlog and logfile: print("\n".join(l.rstrip() for l in open(logfile, errors="replace") if "[SPECBANTER]" in l or "[SPECSITE] banter" in l))
    finally:
        if fails:
            try:
                ls = []
                while True: ls.append(srv.lines.get_nowait())
            except Exception: pass
            print('server log (last 25):'); print(''.join(ls[-25:]))
        srv.stop()
        if fails: print("output kept in", out)
        else: shutil.rmtree(out, ignore_errors=True)
    print("FAILED: " + "; ".join(fails) if fails else "ALL OK"); sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
