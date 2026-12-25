#!/usr/bin/env python3
"""Converts the Battle Replay saves uploaded on the site, one at a time (the folder: replay_jobs.py; the conversion: games/dissidia/tools/replay_convert.py --sandbox).

  replay_worker.py --jobs DIR --work WORKDIR [--timeout S]

A service of its own (deploy/dissidia-replays.service.in): it has no part in the web server, its database or its config. The game runs shut in (bwrap: no network,
no devices, no files but its own), because a save from a stranger is parsed by the game's own code."""
import argparse, json, os, re, shutil, signal, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try: import replay_convert as RC                      # installed: next to this file
except ImportError:
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../games/dissidia/tools")); import replay_convert as RC

MAX_REC, TRIES = 4000000, 2


def verdict(rec, note):
    """convert()'s answer -> None (good) or the error code the page explains"""
    if rec and "WARNING" not in note: return None if os.path.getsize(rec) <= MAX_REC else "failed"
    if "did not play back as recorded" in note: return "inexact"
    return "timeout" if "exit timeout" in note else "failed"


def one(root, jid, a):
    run = os.path.join(root, "run", jid); t = os.path.join(root, "work", jid); shutil.rmtree(t, ignore_errors=True); os.mkdir(t, 0o770)
    try:
        with open(run) as f: tries = int(f.read() or 0)
    except (OSError, ValueError): tries = 0
    with open(run, "w") as f: f.write(str(tries + 1))
    if tries >= TRIES: rec, note = None, "gave up after %d tries" % tries                  # it took the converter down each time
    else:
        try: rec, note = RC.convert(os.path.join(root, "in", jid), argparse.Namespace(work=a.work, ms0=None, exe=None, out=t, ff=0, timeout=a.timeout, keep_log=False, sandbox=True))[1:]
        except SystemExit:                                                                  # the service is being stopped: not this save's fault
            with open(run, "w") as f: f.write(str(tries))
            raise
        except Exception as e: rec, note = None, "%s: %s" % (type(e).__name__, e)
    err = verdict(rec, note); print("%s: %s (%s)" % (jid[:8], err or "ok", note), flush=True)
    if rec and not err: os.rename(rec, os.path.join(t, "replay.dspcrec"))
    elif rec: os.unlink(rec)
    with open(os.path.join(t, "result.json"), "w") as f: json.dump({"ok": True} if not err else {"ok": False, "error": err}, f)
    out = os.path.join(root, "out", jid); shutil.rmtree(out, ignore_errors=True); os.rename(t, out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--jobs", required=True); ap.add_argument("--work", required=True); ap.add_argument("--timeout", type=float, default=900)
    a = ap.parse_args(); root = os.path.abspath(os.path.expanduser(a.jobs)); a.work = os.path.abspath(os.path.expanduser(a.work))
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))                                   # (convert() ends its game on the way out; the upload is done again)
    for d in ("in", "run", "out", "work"): os.makedirs(os.path.join(root, d), mode=0o700, exist_ok=True)
    print("waiting for uploads in " + root, flush=True)
    while True:
        new = [i for i in os.listdir(os.path.join(root, "in")) if re.fullmatch("[0-9a-f]{32}", i) and not os.path.exists(os.path.join(root, "out", i))]
        def age(i):
            try: return os.stat(os.path.join(root, "in", i)).st_mtime
            except OSError: return float("inf")
        if new: one(root, min(new, key=age), a)
        else: time.sleep(1)


if __name__ == "__main__":
    main()
