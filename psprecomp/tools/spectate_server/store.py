"""SQLite storage: finished matches (header columns for filters + one zlib blob of length-prefixed stream records), tokens."""
import json, sqlite3, struct, threading, time, zlib

SCHEMA = """
CREATE TABLE IF NOT EXISTS matches(
  id INTEGER PRIMARY KEY, key TEXT, started REAL, ended REAL, mode INT, stage INT, tick_hz INT,
  frames INT, duration REAL, players TEXT, fighters TEXT, info TEXT, result TEXT, chars TEXT, names TEXT, winner INT, reason INT, keys TEXT,
  events INT, size INT, data BLOB);
CREATE INDEX IF NOT EXISTS m_started ON matches(started);
CREATE INDEX IF NOT EXISTS m_mode ON matches(mode);
CREATE TABLE IF NOT EXISTS match_pubs(match_id INT, pub TEXT);
CREATE INDEX IF NOT EXISTS mp_pub ON match_pubs(pub);
CREATE TABLE IF NOT EXISTS pubs(pub TEXT PRIMARY KEY, token BLOB, first_seen REAL, last_seen REAL, revoked INT DEFAULT 0, note TEXT);
"""
LIST_COLS = "id,key,started,ended,mode,stage,tick_hz,frames,duration,players,fighters,info,result,winner,reason,events,size"


def pack_records(recs):
    return zlib.compress(b"".join(struct.pack("<I", len(r)) + r for r in recs), 6)


def unpack_records(blob):
    raw, o, out = zlib.decompress(blob), 0, []
    while o < len(raw):
        n = struct.unpack_from("<I", raw, o)[0]; o += 4
        out.append(raw[o:o + n]); o += n
    return out


class Store:
    def __init__(self, path):
        self.db = sqlite3.connect(path, check_same_thread=False, isolation_level=None)
        self.db.row_factory = sqlite3.Row
        self.lock = threading.Lock()
        with self.lock:
            self.db.execute("PRAGMA journal_mode=WAL"); self.db.execute("PRAGMA synchronous=NORMAL")
            self.db.executescript(SCHEMA)

    def x(self, sql, args=()):
        with self.lock:
            return self.db.execute(sql, args).fetchall()

    # ---- publishers (pub = 16 hex publisher_id; token stored for the HMAC check) ----
    def load_pubs(self):
        return {r["pub"]: [r["token"], r["last_seen"], bool(r["revoked"])] for r in self.x("SELECT * FROM pubs")}

    def bind_pub(self, pub, token, now):
        self.x("INSERT OR REPLACE INTO pubs(pub,token,first_seen,last_seen,revoked,note) VALUES(?,?,COALESCE((SELECT first_seen FROM pubs WHERE pub=?),?),?,COALESCE((SELECT revoked FROM pubs WHERE pub=?),0),(SELECT note FROM pubs WHERE pub=?))",
               (pub, token, pub, now, now, pub, pub))

    def touch_pubs(self, pubs, now):
        for p in pubs:
            self.x("UPDATE pubs SET last_seen=? WHERE pub=?", (now, p))

    def revoked_set(self):
        return {r[0] for r in self.x("SELECT pub FROM pubs WHERE revoked=1")}

    def set_revoked(self, pub, flag, note=None):
        self.x("INSERT OR IGNORE INTO pubs(pub,token,first_seen,last_seen) VALUES(?,?,?,?)", (pub, b"", time.time(), time.time()))
        self.x("UPDATE pubs SET revoked=?, note=COALESCE(?,note) WHERE pub=?", (1 if flag else 0, note, pub))

    def check_token(self, pub, token):
        r = self.x("SELECT token FROM pubs WHERE pub=?", (pub,))
        return bool(r) and len(r[0][0]) == 16 and r[0][0] == token

    # ---- matches ----
    def insert_match(self, m, recs, tokens):
        info = m["info"]
        players, fighters = info["players"], info["fighters"]
        chars = "|" + "|".join(str(f["char"]) for f in fighters) + "|"
        names = "|" + "|".join(f["name"].lower() for f in players if f["name"]) + "|"
        blob = pack_records(recs)
        frames = m["last_frame"] - m["first_frame"] + 1
        with self.lock:
            cur = self.db.execute(
                "INSERT INTO matches(key,started,ended,mode,stage,tick_hz,frames,duration,players,fighters,info,result,chars,names,winner,reason,keys,events,size,data)"
                " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                (m["key"], m["started"], time.time(), info["mode"], info["stage"], info["tick_hz"], frames,
                 frames / info["tick_hz"], json.dumps(players, separators=(",", ":")), json.dumps(fighters, separators=(",", ":")), json.dumps(info, separators=(",", ":")), json.dumps(m["end"], separators=(",", ":")), chars, names,
                 m["end"].get("winner_team", 255), m["end"].get("end_kind", 0), json.dumps(m["key_frames"]), m["n_events"],
                 len(blob), blob))
            mid = cur.lastrowid
            self.db.executemany("INSERT INTO match_pubs VALUES(?,?)", [(mid, t) for t in tokens])
        return mid

    def list_matches(self, mode=None, char=None, player=None, since=None, until=None, limit=50, offset=0, stage=None, end_kind=None, longest=False):
        w, a = [], []
        if mode is not None: w.append("mode=?"); a.append(mode)
        if char is not None: w.append("chars LIKE ?"); a.append("%%|%d|%%" % char)
        if player: w.append("names LIKE ?"); a.append("%%%s%%" % player.lower().replace("%", "").replace("_", ""))
        if stage is not None: w.append("stage=?"); a.append(stage)
        if end_kind is not None: w.append("reason=?"); a.append(end_kind)
        if since is not None: w.append("started>=?"); a.append(since)
        if until is not None: w.append("started<?"); a.append(until)
        wh = (" WHERE " + " AND ".join(w)) if w else ""
        rows = self.x("SELECT %s FROM matches%s ORDER BY %s LIMIT ? OFFSET ?" % (LIST_COLS, wh, "duration DESC" if longest else "started DESC"), a + [limit, offset])
        total = self.x("SELECT COUNT(*) FROM matches" + wh, a)[0][0]
        return [self.row(r) for r in rows], total

    @staticmethod
    def row(r):
        d = dict(r)
        d["players"] = json.loads(d["players"]); d["fighters"] = json.loads(d["fighters"]); d["info"] = json.loads(d["info"]); d["result"] = json.loads(d["result"])
        d.pop("data", None)
        if "keys" in d: d["keys"] = json.loads(d["keys"])
        return d

    def get_match(self, mid):
        r = self.x("SELECT %s,keys FROM matches WHERE id=?" % LIST_COLS, (mid,))
        return self.row(r[0]) if r else None

    def get_data(self, mid):
        r = self.x("SELECT data FROM matches WHERE id=?", (mid,))
        return r[0][0] if r else None

    def delete_by_pub(self, pub):
        ids = [r[0] for r in self.x("SELECT match_id FROM match_pubs WHERE pub=?", (pub,))]
        with self.lock:
            for i in ids:
                self.db.execute("DELETE FROM matches WHERE id=?", (i,))
                self.db.execute("DELETE FROM match_pubs WHERE match_id=?", (i,))
        return len(ids)

    def delete_key(self, key):
        with self.lock:
            ids = [r[0] for r in self.db.execute("SELECT id FROM matches WHERE key=?", (key,))]
            for i in ids:
                self.db.execute("DELETE FROM matches WHERE id=?", (i,)); self.db.execute("DELETE FROM match_pubs WHERE match_id=?", (i,))
        return len(ids)

    def purge(self, keep_days, max_matches, max_bytes):
        n = 0
        with self.lock:
            q = self.db.execute
            if keep_days:
                n += q("DELETE FROM matches WHERE started<?", (time.time() - keep_days * 86400,)).rowcount
            while True:
                cnt, size = q("SELECT COUNT(*),COALESCE(SUM(size),0) FROM matches").fetchone()
                if (max_matches and cnt > max_matches) or (max_bytes and size > max_bytes):
                    n += q("DELETE FROM matches WHERE id IN (SELECT id FROM matches ORDER BY started LIMIT 20)").rowcount
                else:
                    break
            q("DELETE FROM match_pubs WHERE match_id NOT IN (SELECT id FROM matches)")
        return n

    def stats(self):
        r = self.x("SELECT COUNT(*),COALESCE(SUM(size),0) FROM matches")[0]
        return {"matches": r[0], "bytes": r[1]}
