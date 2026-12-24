"""Battle Replay saves uploaded on the site: the queue between the web server and the converter (replay_worker.py), which is a service of its own.

A replay save holds pad presses, so a copy of the game has to play it. The web server never runs the game: it only puts the files down and picks the result up.
Folder (config `replay_jobs_dir`; empty = uploads are off):
  meta/ID.json    web server only: whose upload, its state
  in/ID/          the save's files; moved there whole, so the converter never sees half of one
  run/ID          the converter is at it (holds the number of tries)
  work/ID/        the converter alone: where it puts a result together
  out/ID/         result.json {"ok": bool, "error": CODE} and, when ok, replay.dspcrec; moved there whole
"""
import base64, binascii, json, os, re, secrets, shutil, stat, time

REPLAY_SIZES = (48800, 48832)                         # REPLAY.BIN: 48800 bytes, with or without the savedata cipher's 16
FILES = {"REPLAY.BIN": REPLAY_SIZES + (None,), "PARAM.SFO": (20, 16384, b"\0PSF"), "WALK.BIN": (24, 524288, b"DSPWALK1")}
MAX_BODY = 900000                                     # the three as base64 in JSON
ERRORS = ("inexact", "timeout", "failed")
KEEP_S, STUCK_S = 86400, 86400


class BadSave(ValueError): pass


def read_result(folder, name, limit):
    """a file the converter left. Its account is not trusted: a link, a pipe or a device in the place of the file or its folder is not opened"""
    d = os.open(folder, os.O_RDONLY | os.O_NOFOLLOW | os.O_DIRECTORY)
    try: fd = os.open(name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=d)
    finally: os.close(d)
    with open(fd, "rb") as f:
        if not stat.S_ISREG(os.fstat(fd).st_mode): raise OSError("not a file")
        return f.read(limit + 1)


def remove(path):
    if os.path.isdir(path) and not os.path.islink(path): shutil.rmtree(path, ignore_errors=True)
    else:
        try: os.unlink(path)
        except OSError: pass


def read_files(obj):
    """{"files": {NAME: base64}} -> {NAME: bytes}; only the names of a replay save, only at sizes one can have"""
    f = obj.get("files")
    if not isinstance(f, dict) or not {"REPLAY.BIN", "PARAM.SFO"} <= set(f) <= set(FILES): raise BadSave("not_a_replay")
    out = {}
    for n, v in f.items():
        lo, hi, magic = FILES[n]
        try: b = base64.b64decode(v, validate=True) if isinstance(v, str) else b""
        except (binascii.Error, ValueError): b = b""
        if not lo <= len(b) <= hi or (magic and not b.startswith(magic)): raise BadSave("not_a_replay")
        out[n] = b
    return out


class ReplayJobs:
    def __init__(self, root):
        self.root = os.path.abspath(os.path.expanduser(root)); self.jobs = {}
        for d in ("meta", "in", "run", "out", "tmp"): os.makedirs(self._p(d), mode=0o700, exist_ok=True)
        for n in os.listdir(self._p("tmp")): shutil.rmtree(self._p("tmp", n), ignore_errors=True)
        for n in os.listdir(self._p("meta")):
            if not re.fullmatch(r"[0-9a-f]{32}\.json", n): continue
            try:
                with open(self._p("meta", n)) as f: self.jobs[n[:-5]] = json.load(f)
            except (OSError, ValueError): pass

    def _p(self, *a): return os.path.join(self.root, *a)

    def _save(self, jid):
        t = self._p("tmp", jid + ".json")
        with open(t, "w") as f: json.dump(self.jobs[jid], f)
        os.replace(t, self._p("meta", jid + ".json"))

    def waiting(self, pub=None): return sum(j["state"] == "queued" and pub in (None, j["pub"]) for j in self.jobs.values())

    def add(self, pub, files):
        jid = secrets.token_hex(16); t = self._p("tmp", jid); os.mkdir(t); os.chmod(t, 0o755)           # (the converter reads it from its own account; the folder above keeps everyone else out)
        for n, b in files.items():
            with open(os.path.join(t, n), "wb") as f: os.fchmod(f.fileno(), 0o644); f.write(b)
        self.jobs[jid] = {"pub": pub, "at": time.time(), "state": "queued"}; self._save(jid)
        os.rename(t, self._p("in", jid))
        return jid

    def view(self, pub):
        """the uploads of one player, newest first, as the page gets them"""
        order = sorted((j["at"], i) for i, j in self.jobs.items() if j["state"] == "queued"); place = {i: k for k, (_, i) in enumerate(order)}; out = []
        for i, j in sorted(self.jobs.items(), key=lambda x: -x[1]["at"]):
            if j["pub"] != pub: continue
            d = {"id": i, "at": int(j["at"] * 1000), "state": j["state"]}
            if j["state"] == "queued":
                if os.path.exists(self._p("run", i)): d["state"] = "converting"
                else: d["ahead"] = place[i]
            for k in ("error", "match", "duplicate"):
                if k in j: d[k] = j[k]
            out.append(d)
        return out

    def finished(self):
        """uploads the converter is through with: [(id, publisher, folder with replay.dspcrec or None, error)]"""
        out = []
        for d in ("in", "out", "run"):                 # what the converter still put down for an upload that is gone (erased, given up)
            for n in os.listdir(self._p(d)):
                if self.jobs.get(n, {}).get("state") == "queued": continue
                remove(self._p(d, n))
        for i, j in list(self.jobs.items()):
            if j["state"] != "queued": continue
            if os.path.lexists(self._p("out", i)):
                try: d = json.loads(read_result(self._p("out", i), "result.json", 4096))
                except (OSError, ValueError): d = {}
                if not isinstance(d, dict): d = {}
                rec = self._p("out", i) if d.get("ok") is True else None
                out.append((i, j["pub"], rec, None if rec else d.get("error") if d.get("error") in list(ERRORS) else "failed"))
            elif time.time() - j["at"] > STUCK_S: out.append((i, j["pub"], None, "failed"))
        return out

    def close(self, jid, **result):
        """the end of an upload: its files go, its line stays for a day"""
        self.jobs[jid].update(result, state="failed" if "error" in result else "done"); self._save(jid)
        for d in ("in", "out", "run"): remove(self._p(d, jid))

    def drop(self, pub):
        """the player erases their data: nothing of an upload stays, converted or not"""
        for i, j in list(self.jobs.items()):
            if j["pub"] == pub and j["state"] == "queued": self.close(i, error="failed")
        self.forget(pub)

    def forget(self, pub=None):
        """drops the lines older than a day, or all finished ones of a player"""
        for i, j in list(self.jobs.items()):
            if j["state"] == "queued" or (time.time() - j["at"] < KEEP_S if pub is None else j["pub"] != pub): continue
            del self.jobs[i]
            try: os.unlink(self._p("meta", i + ".json"))
            except OSError: pass
