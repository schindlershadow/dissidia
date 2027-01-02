"""SQLite storage: finished matches (header columns for filters + one zlib blob of length-prefixed stream records), tokens."""
import hashlib, json, logging, os, sqlite3, struct, threading, time, zlib
import schema as S
log = logging.getLogger("spectate")

SCHEMA = """
CREATE TABLE IF NOT EXISTS matches(
  id INTEGER PRIMARY KEY, key TEXT, started REAL, ended REAL, mode INT, stage INT, tick_hz INT,
  frames INT, duration REAL, players TEXT, fighters TEXT, info TEXT, result TEXT, chars TEXT, names TEXT, winner INT, reason INT, keys TEXT,
  events INT, size INT, data BLOB);
CREATE INDEX IF NOT EXISTS m_started ON matches(started);
CREATE INDEX IF NOT EXISTS m_mode ON matches(mode);
CREATE TABLE IF NOT EXISTS match_pubs(match_id INT, pub TEXT, slot INT DEFAULT -1);
CREATE INDEX IF NOT EXISTS mp_pub ON match_pubs(pub);
CREATE TABLE IF NOT EXISTS suspended(key TEXT PRIMARY KEY, saved REAL, state TEXT, data BLOB);
CREATE TABLE IF NOT EXISTS rating_records(rid INTEGER PRIMARY KEY AUTOINCREMENT, key TEXT UNIQUE, started REAL, mode INT, finished INT, rec TEXT);
CREATE TABLE IF NOT EXISTS pub_names(pub TEXT PRIMARY KEY, name TEXT, at REAL);
CREATE TABLE IF NOT EXISTS pub_cards(pub TEXT PRIMARY KEY, card TEXT, at REAL);
CREATE TABLE IF NOT EXISTS pub_ident(pub TEXT PRIMARY KEY, discord TEXT, uuid TEXT, updated REAL);
CREATE INDEX IF NOT EXISTS pi_u ON pub_ident(uuid);
CREATE TABLE IF NOT EXISTS manual_links(a TEXT, b TEXT, made REAL, PRIMARY KEY(a,b));
CREATE TABLE IF NOT EXISTS rank_state(pub TEXT PRIMARY KEY, rank INT);
CREATE TABLE IF NOT EXISTS rank_events(id INTEGER PRIMARY KEY AUTOINCREMENT, pub TEXT, at REAL, old INT, new INT, acked INT DEFAULT 0);
CREATE INDEX IF NOT EXISTS re_pub ON rank_events(pub);
CREATE TABLE IF NOT EXISTS rank_settings(pub TEXT PRIMARY KEY, notify_all INT DEFAULT 0, notify_off INT DEFAULT 0);
CREATE TABLE IF NOT EXISTS web_sessions(sid TEXT PRIMARY KEY, pub TEXT, expires REAL);
CREATE TABLE IF NOT EXISTS added_chars(id INTEGER PRIMARY KEY, key TEXT UNIQUE, name TEXT);
CREATE TABLE IF NOT EXISTS meta(k TEXT PRIMARY KEY, v BLOB);
CREATE TABLE IF NOT EXISTS pubs(pub TEXT PRIMARY KEY, token BLOB, first_seen REAL, last_seen REAL, revoked INT DEFAULT 0, note TEXT, recovery TEXT);
"""
LIST_COLS = "id,debug,key,started,ended,mode,stage,tick_hz,frames,duration,players,fighters,info,result,winner,reason,events,size,evs"

STAT_ID = 1000       # the first statistics id of added fighters
# shortcut: names are never freed, a new one past the cap is counted under its raw id; drop unused names when a server gets near it
MAX_ADDED = 5000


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
        os.umask(0o077)                                   # DB + wal/shm files 0600 (they hold the publisher tokens)
        self.db = sqlite3.connect(path, check_same_thread=False, isolation_level=None)
        self.db.row_factory = sqlite3.Row
        self.lock = threading.Lock()
        with self.lock:
            self.db.execute("PRAGMA journal_mode=WAL"); self.db.execute("PRAGMA synchronous=NORMAL")
            self.db.executescript(SCHEMA)
            for tbl, col, ddl in (('pubs', 'recovery', 'TEXT'), ('match_pubs', 'slot', 'INT DEFAULT -1'), ('matches', 'debug', 'INT DEFAULT 0'), ('matches', 'evs', 'TEXT'), ('pub_ident', 'proven', "TEXT DEFAULT ''")):
                if col not in [r[1] for r in self.db.execute('PRAGMA table_info(%s)' % tbl)]:
                    self.db.execute('ALTER TABLE %s ADD COLUMN %s %s' % (tbl, col, ddl))
            self.db.execute('CREATE INDEX IF NOT EXISTS pi_p ON pub_ident(proven)')
            self.db.execute('CREATE INDEX IF NOT EXISTS pubs_rec ON pubs(recovery)')   # after the migration: an old DB has no recovery column yet
        self.x("CREATE INDEX IF NOT EXISTS m_debug ON matches(debug)")
        self.hide_unfinished()
        self.backfill_ratings()
        self.backfill_used_chars()
        self.backfill_stat_ids()
        for r in self.x("SELECT id, data FROM matches WHERE evs IS NULL"): self.x("UPDATE matches SET evs=? WHERE id=?", (self.evs_col(unpack_records(r["data"])), r["id"]))   # stored before the event filter
        try: os.chmod(path, 0o600)
        except OSError: pass

    def secret(self):
        """server secret for hashing Discord ids at rest (random, created once, lives only in this DB)"""
        r = self.x("SELECT v FROM meta WHERE k='identity_secret'")
        if r: return bytes(r[0][0])
        import secrets as _s
        v = _s.token_bytes(32); self.x("INSERT OR IGNORE INTO meta(k,v) VALUES('identity_secret',?)", (v,))
        return bytes(self.x("SELECT v FROM meta WHERE k='identity_secret'")[0][0])

    # ---- identity facts (see identity.py) ----
    def set_ident(self, pub, discord=None, uuid=None, proven=None):
        """discord: hash of the id the game claims; proven: hash of the id Discord's own sign-in gave; uuid: str. None keeps, '' clears"""
        self.x("INSERT OR IGNORE INTO pub_ident(pub,discord,uuid,updated) VALUES(?,'','',?)", (pub, time.time()))
        if discord is not None: self.x("UPDATE pub_ident SET discord=?, updated=? WHERE pub=?", (discord, time.time(), pub))
        if proven is not None: self.x("UPDATE pub_ident SET proven=?, updated=? WHERE pub=?", (proven, time.time(), pub))
        if uuid is not None: self.x("UPDATE pub_ident SET uuid=?, updated=? WHERE pub=?", (uuid, time.time(), pub))

    def idents(self):
        """{pub: (proven Discord hash, uuid, claimed Discord hash)}"""
        return {r[0]: (r[1] or "", r[2] or "", r[3] or "") for r in self.x("SELECT pub,proven,uuid,discord FROM pub_ident")}

    def pubs_by_discord(self, dh):
        """publishers that signed in to Discord with this (hashed) id, most recently seen first"""
        if not dh: return []
        return [r[0] for r in self.x("SELECT i.pub FROM pub_ident i LEFT JOIN pubs p ON p.pub=i.pub WHERE i.proven=? ORDER BY COALESCE(p.last_seen,0) DESC", (dh,))]

    def add_manual(self, a, b):
        if a != b: self.x("INSERT OR IGNORE INTO manual_links(a,b,made) VALUES(?,?,?)", (a, b, time.time()))

    def manual_links(self):
        return [(r[0], r[1]) for r in self.x("SELECT a,b FROM manual_links")]

    def remove_manual(self, pubs):
        """unlink: drop every manual edge between the given set of pubs and the rest"""
        ps = list(pubs)
        for p in ps: self.x("DELETE FROM manual_links WHERE a=? OR b=?", (p, p))

    def forget_pub(self, pub):
        """delete-my-data: the link data of a publisher (Discord hash, sidecar uuid, manual edges)"""
        self.x("DELETE FROM pub_ident WHERE pub=?", (pub,)); self.x("DELETE FROM manual_links WHERE a=? OR b=?", (pub, pub))

    # ---- rank-change notifications (ranknotify.py) ----
    def rank_states(self):
        return {r[0]: r[1] for r in self.x("SELECT pub, rank FROM rank_state")}

    def rank_apply(self, events, snapshot, now, keep=50):
        """store the new events [(pub, old, new)] and replace the snapshot in one go; each pub keeps its newest `keep` events"""
        with self.lock:
            db = self.db; db.execute("BEGIN")
            try:
                for pub, old, new in events: db.execute("INSERT INTO rank_events(pub,at,old,new) VALUES(?,?,?,?)", (pub, now, old, new))
                db.execute("DELETE FROM rank_state")
                db.executemany("INSERT INTO rank_state(pub,rank) VALUES(?,?)", list(snapshot.items()))
                for pub in {e[0] for e in events}:
                    db.execute("DELETE FROM rank_events WHERE pub=? AND id NOT IN (SELECT id FROM rank_events WHERE pub=? ORDER BY id DESC LIMIT ?)", (pub, pub, keep))
                db.execute("DELETE FROM rank_events WHERE at<?", (now - 90 * 86400,))
                db.execute("COMMIT")
            except Exception:
                db.execute("ROLLBACK"); raise

    def rank_pending_events(self, pub):
        return [dict(id=r[0], at=r[1], old=r[2], new=r[3]) for r in self.x("SELECT id,at,old,new FROM rank_events WHERE pub=? AND acked=0 ORDER BY id", (pub,))]

    def rank_last_event(self, pub):
        r = self.x("SELECT old,new FROM rank_events WHERE pub=? ORDER BY id DESC LIMIT 1", (pub,))
        return dict(old=r[0][0], new=r[0][1]) if r else None

    def rank_pending_pubs(self):
        return {r[0] for r in self.x("SELECT DISTINCT pub FROM rank_events WHERE acked=0")}

    def rank_ack(self, pub, upto):
        self.x("UPDATE rank_events SET acked=1 WHERE pub=? AND id<=?", (pub, int(upto)))
        return bool(self.x("SELECT 1 FROM rank_events WHERE pub=? AND acked=0 LIMIT 1", (pub,)))

    def rank_settings(self, pub):
        r = self.x("SELECT notify_all, notify_off FROM rank_settings WHERE pub=?", (pub,))
        return {"notify_all": bool(r[0][0]), "notify_off": bool(r[0][1])} if r else {"notify_all": False, "notify_off": False}

    def set_rank_settings(self, pub, notify_all=None, notify_off=None):
        self.x("INSERT OR IGNORE INTO rank_settings(pub) VALUES(?)", (pub,))
        if notify_all is not None: self.x("UPDATE rank_settings SET notify_all=? WHERE pub=?", (int(bool(notify_all)), pub))
        if notify_off is not None: self.x("UPDATE rank_settings SET notify_off=? WHERE pub=?", (int(bool(notify_off)), pub))
        return self.rank_settings(pub)

    def all_pubs(self):
        return [r[0] for r in self.x("SELECT pub FROM pubs UNION SELECT pub FROM match_pubs")]

    # ---- minimal rating records (kept when matches / names are deleted; see ranking.py) ----
    @staticmethod
    def rating_rec(info, end, slots):
        """slots {pid: pub}. -> (finished, mode, rec dict)"""
        pl = []
        place = {x["pid"]: x["placement"] for x in end.get("players", []) if x.get("placement")}
        for p in info.get("players", []):
            pl.append({"pid": p["pid"], "team": p["team"], "pub": slots.get(p["pid"], ""), "placement": place.get(p["pid"], 0),
                       "chars": [list(c) for c in S.player_chars(info, end, p["pid"])]})
        return (0 if end.get("incomplete") else 1), info.get("mode", 9), {"p": pl, "w": end.get("winner_team", 255)}

    def put_rating(self, key, started, info, end, slots):
        if (info.get("details") or {}).get("replay"): return      # a converted Battle Replay save: nobody's ranked match
        if end.get("disputed"): return                            # its players sent different winners
        fin, mode, rec = self.rating_rec(self.stat_info(info), end, slots)
        old = self.x("SELECT rec FROM rating_records WHERE key=?", (key,))
        if old:                                    # an appended / re-written match: keep publisher ids the new data lacks (their match_pubs link may be gone)
            prev = {p["pid"]: p["pub"] for p in json.loads(old[0][0])["p"]}
            for p in rec["p"]:
                if not p["pub"]: p["pub"] = prev.get(p["pid"], "")
        self.x("INSERT INTO rating_records(key,started,mode,finished,rec) VALUES(?,?,?,?,?) ON CONFLICT(key) DO UPDATE SET started=excluded.started,mode=excluded.mode,finished=excluded.finished,rec=excluded.rec",
               (key, started, mode, fin, json.dumps(rec, separators=(",", ":"))))
        for p in info.get("players", []):
            pub, nm = slots.get(p["pid"]), p.get("name", "")
            card = {k: p[k] for k in S.CARD_KEYS if k in p}
            if pub and card:
                self.x("INSERT INTO pub_cards(pub,card,at) VALUES(?,?,?) ON CONFLICT(pub) DO UPDATE SET card=excluded.card, at=excluded.at WHERE excluded.at>=pub_cards.at", (pub, json.dumps(card), started))
            if pub and nm and not nm.startswith("Player "):
                self.x("INSERT INTO pub_names(pub,name,at) VALUES(?,?,?) ON CONFLICT(pub) DO UPDATE SET name=excluded.name, at=excluded.at WHERE excluded.at>=pub_names.at", (pub, nm, started))

    def refresh_rating(self, mid):
        r = self.x("SELECT key,started,info,result,debug,data FROM matches WHERE id=?", (mid,))
        if not r: return
        info = json.loads(r[0]["info"])
        info["used"] = S.used_chars(info, unpack_records(r[0]["data"]))
        self.x("UPDATE matches SET info=?, chars=? WHERE id=?", (json.dumps(info, separators=(",", ":")), self.chars_col(self.stat_info(info)), mid))
        if not r[0]["debug"]:
            slots = {sl: pub for pub, sl in self.pubs_of_match(mid) if sl is not None and sl >= 0}
            self.put_rating(r[0]["key"], r[0]["started"], info, json.loads(r[0]["result"]), slots)

    def hide_unfinished(self):
        """matches stored without a proper result (disconnect / timeout / game closed) are hidden (debug=1) and leave the rankings; the server no longer stores them"""
        n = 0
        for r in self.x("SELECT id,key,result FROM matches WHERE debug=0"):
            try: res = json.loads(r["result"])
            except (TypeError, ValueError): res = {}
            if res.get("incomplete") or res.get("end_kind", 0) == 0:
                self.x("UPDATE matches SET debug=1 WHERE id=?", (r["id"],))
                self.x("DELETE FROM rating_records WHERE key=?", (r["key"],)); n += 1
        if n: log.info("hid %d unfinished stored match(es)", n)

    def backfill_ratings(self):
        """matches stored before rating records existed (or whose record is missing)"""
        for r in self.x("SELECT id,key,started,info,result FROM matches WHERE debug=0 AND key NOT IN (SELECT key FROM rating_records)"):
            slots = {sl: pub for pub, sl in self.pubs_of_match(r["id"]) if sl is not None and sl >= 0}
            self.put_rating(r["key"], r["started"], json.loads(r["info"]), json.loads(r["result"]), slots)

    @staticmethod
    def chars_col(info):
        return "|" + "|".join(sorted({str(ch) for _, ch, _ in info["used"]})) + "|"

    # ---- added fighters: one statistics id per NAME (their char ids differ per install) ----
    def stat_id(self, name):
        """the statistics id (>= STAT_ID) of an added fighter's name, given out at its first use; None = no usable name, or the table is full"""
        name = " ".join(S.clean_name(name, S.CHAR_NAME_MAX).split()); key = name.casefold()
        if not key: return None
        find = lambda: self.x("SELECT id FROM added_chars WHERE key=?", (key,))
        r = find()
        if not r:
            self.x("INSERT OR IGNORE INTO added_chars(id,key,name) SELECT i,?,? FROM (SELECT COALESCE(MAX(id),?)+1 AS i, COUNT(*) AS n FROM added_chars) WHERE n<?", (key, name, STAT_ID - 1, MAX_ADDED))
            r = find()
            if not r: log.warning("added fighters: all %d names are taken, a new one is counted under its raw id", MAX_ADDED)
        return r[0][0] if r else None

    def stat_info(self, info):
        """info for counting: the added fighters in "used" carry their statistics id (without a name: the raw id stays)"""
        names = S.added_names(info)
        if not names: return info
        ids = {n: self.stat_id(n) for n in dict.fromkeys(names.values())}
        return dict(info, used=[[fid, ids.get(names.get((fid, ch)) or names.get(ch)) or ch, co] for fid, ch, co in info.get("used") or S.used_chars(info)])

    def char_names(self, ids):
        """{"char_names": {id: name}} for an answer that holds these character ids; {} when none is an added fighter's"""
        ids = {i for i in ids if i >= STAT_ID}
        return {"char_names": {str(r[0]): r[1] for r in self.x("SELECT id,name FROM added_chars ORDER BY id") if r[0] in ids}} if ids else {}

    def backfill_stat_ids(self):
        """one time: matches stored before the statistics ids, and their rating records (only the characters in them change). One transaction: all or nothing"""
        if self.x("SELECT 1 FROM meta WHERE k='stat_ids'"): return
        self.x("BEGIN IMMEDIATE")
        try:
            raw = lambda chars: any(S.ADDED_CHAR <= c < STAT_ID for c in chars)
            for mid in [r["id"] for r in self.x("SELECT id, chars FROM matches") if raw(int(c) for c in (r["chars"] or "").split("|") if c)]:
                r = self.x("SELECT key, info, result FROM matches WHERE id=?", (mid,))[0]
                info = json.loads(r["info"]); st = self.stat_info(info)
                if st is info: continue
                self.x("UPDATE matches SET chars=? WHERE id=?", (self.chars_col(st), mid))
                for rr in self.x("SELECT rid, rec FROM rating_records WHERE key=?", (r["key"],)):
                    rec = json.loads(rr["rec"])
                    for p in rec["p"]:
                        if raw(c for c, _ in p["chars"]): p["chars"] = [list(c) for c in S.player_chars(st, json.loads(r["result"]), p["pid"])]
                    self.x("UPDATE rating_records SET rec=? WHERE rid=?", (json.dumps(rec, separators=(",", ":")), rr["rid"]))
            self.x("INSERT INTO meta(k,v) VALUES('stat_ids',?)", (b"1",)); self.x("COMMIT")
        except BaseException:
            self.x("ROLLBACK"); raise

    def backfill_used_chars(self):
        """one time: matches stored before every used character was recorded get it from their TAG_IN events, and are re-counted"""
        if self.x("SELECT 1 FROM meta WHERE k='used_chars'"): return
        for r in self.x("SELECT id FROM matches"):
            self.refresh_rating(r["id"])
        self.x("INSERT INTO meta(k,v) VALUES('used_chars',?)", (b"1",))

    def rank_epoch(self):
        """meta rank_reset_at: rating records of matches that started before it are ignored (rankings / W-L cleared; replays stay)"""
        r = self.x("SELECT v FROM meta WHERE k='rank_reset_at'")
        try: return float(bytes(r[0][0]).decode() if r else 0)
        except (ValueError, TypeError): return 0.0

    def rating_rows(self):
        out = []
        ep = self.rank_epoch()
        for r in self.x("SELECT rid,key,started,finished,rec FROM rating_records WHERE started>=?", (ep,)):
            d = json.loads(r["rec"])
            out.append({"id": r["rid"], "key": r["key"], "started": r["started"], "finished": bool(r["finished"]), "win": d["w"], "players": d["p"]})
        return out

    def card_rows(self):
        return {r[0]: (json.loads(r[1]), r[2]) for r in self.x("SELECT pub,card,at FROM pub_cards")}

    def name_rows(self):
        return {r[0]: (r[1], r[2]) for r in self.x("SELECT pub,name,at FROM pub_names")}

    def erase_profile(self, pubs):
        """"Erase my player profile": the pubs' ratings (their slots become anonymous in the rating records), names and every link"""
        for pub in pubs:
            self.forget_pub(pub); self.x("DELETE FROM pub_names WHERE pub=?", (pub,)); self.x("DELETE FROM pub_cards WHERE pub=?", (pub,))
            for t in ("rank_state", "rank_events", "rank_settings"): self.x("DELETE FROM %s WHERE pub=?" % t, (pub,))
        ps = set(pubs); n = 0
        for r in self.x("SELECT rid, rec FROM rating_records"):
            d = json.loads(r["rec"]); ch = False
            for p in d["p"]:
                if p["pub"] in ps: p["pub"] = ""; ch = True
            if ch:
                self.x("UPDATE rating_records SET rec=? WHERE rid=?", (json.dumps(d, separators=(",", ":")), r["rid"])); n += 1
        return n

    def x(self, sql, args=()):
        with self.lock:
            return self.db.execute(sql, args).fetchall()

    # ---- publishers (pub = 16 hex publisher_id; token stored for the HMAC check) ----
    def load_pubs(self):
        return {r["pub"]: [r["token"], r["last_seen"], bool(r["revoked"])] for r in self.x("SELECT * FROM pubs")}

    @staticmethod
    def rec_hash(code):
        c = "".join(ch for ch in code.upper() if ch.isalnum())
        return hashlib.sha256(("DSPC-recovery|" + c).encode()).hexdigest()

    def register_pub(self, pub, token, code, now, debug=False):
        self.x("INSERT INTO pubs(pub,token,first_seen,last_seen,revoked,recovery,note) VALUES(?,?,?,?,0,?,?)", (pub, token, now, now, self.rec_hash(code), "debug" if debug else None))

    def debug_pubs(self):
        return {r[0] for r in self.x("SELECT pub FROM pubs WHERE note='debug'")}

    def rekey(self, pub, token, new_code=None):
        if new_code is None: self.x("UPDATE pubs SET token=? WHERE pub=?", (token, pub))
        else: self.x("UPDATE pubs SET token=?, recovery=? WHERE pub=?", (token, self.rec_hash(new_code), pub))

    def pub_by_recovery(self, code):
        r = self.x("SELECT pub, revoked FROM pubs WHERE recovery=?", (self.rec_hash(code),))
        return (r[0][0], bool(r[0][1])) if r else (None, False)

    def check_recovery(self, pub, code):
        r = self.x("SELECT recovery, revoked FROM pubs WHERE pub=?", (pub,))
        import hmac
        return bool(r) and bool(r[0][0]) and hmac.compare_digest(r[0][0], self.rec_hash(code)), (bool(r[0][1]) if r else False)

    def pubs_of_match(self, mid):
        return [(r[0], r[1]) for r in self.x("SELECT pub, slot FROM match_pubs WHERE match_id=?", (mid,))]

    def touch_pubs(self, pubs, now):
        for p in pubs:
            self.x("UPDATE pubs SET last_seen=? WHERE pub=?", (now, p))

    def revoked_set(self):
        return {r[0] for r in self.x("SELECT pub FROM pubs WHERE revoked=1")}

    # ---- web sign-ins: kept across restarts; the cookie's value itself is never stored ----
    @staticmethod
    def sid_hash(sid): return hashlib.sha256(sid.encode()).hexdigest()

    def set_session(self, sid, pub, expires):
        self.x("INSERT OR REPLACE INTO web_sessions(sid,pub,expires) VALUES(?,?,?)", (self.sid_hash(sid), pub, expires))

    def session(self, sid):
        """-> (pub, expires) or None"""
        r = self.x("SELECT pub, expires FROM web_sessions WHERE sid=? AND expires>?", (self.sid_hash(sid), time.time())) if sid else None
        return tuple(r[0]) if r else None

    def drop_session(self, sid): self.x("DELETE FROM web_sessions WHERE sid=?", (self.sid_hash(sid),))

    def drop_other_sessions(self, pub, sid): self.x("DELETE FROM web_sessions WHERE pub=? AND sid<>?", (pub, self.sid_hash(sid)))

    def purge_sessions(self): self.x("DELETE FROM web_sessions WHERE expires<?", (time.time(),))

    def set_revoked(self, pub, flag, note=None):
        self.x("INSERT OR IGNORE INTO pubs(pub,token,first_seen,last_seen) VALUES(?,?,?,?)", (pub, b"", time.time(), time.time()))
        self.x("UPDATE pubs SET revoked=?, note=COALESCE(?,note) WHERE pub=?", (1 if flag else 0, note, pub))

    def check_token(self, pub, token):
        r = self.x("SELECT token FROM pubs WHERE pub=?", (pub,))
        return bool(r) and len(r[0][0]) == 16 and r[0][0] == token

    # ---- matches ----
    def insert_match(self, m, recs, pubs):
        info = dict(m["info"], used=S.used_chars(m["info"], recs))
        players, fighters = info["players"], info["fighters"]
        chars = self.chars_col(self.stat_info(info))
        names = "|" + "|".join(f["name"].lower() for f in players if f["name"]) + "|"
        blob = pack_records(recs)
        frames = m["last_frame"] - m["first_frame"] + 1
        with self.lock:
            cur = self.db.execute(
                "INSERT INTO matches(key,started,ended,mode,stage,tick_hz,frames,duration,players,fighters,info,result,chars,names,winner,reason,keys,events,size,data,debug,evs)"
                " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                (m["key"], m["started"], time.time(), info["mode"], info["stage"], info["tick_hz"], frames,
                 frames / info["tick_hz"], json.dumps(players, separators=(",", ":")), json.dumps(fighters, separators=(",", ":")), json.dumps(info, separators=(",", ":")), json.dumps(m["end"], separators=(",", ":")), chars, names,
                 m["end"].get("winner_team", 255), m["end"].get("end_kind", 0), json.dumps(m["key_frames"]), m["n_events"],
                 len(blob), blob, 1 if m.get("debug") else 0, self.evs_col(recs)))
            mid = cur.lastrowid
            self.db.executemany("INSERT INTO match_pubs(match_id,pub,slot) VALUES(?,?,?)", [(mid, p, sl) for p, sl in pubs])
        if not m.get("debug"): self.put_rating(m["key"], m["started"], info, m["end"], {sl: p for p, sl in m.get("rating_pubs", pubs) if sl is not None and sl >= 0})
        return mid

    # ---- suspended live matches (graceful restart: the server reloads them as live matches, a publisher that keeps sending resumes the SAME match) ----
    def save_suspended(self, key, state, recs):
        self.x("INSERT OR REPLACE INTO suspended(key,saved,state,data) VALUES(?,?,?,?)", (key, time.time(), json.dumps(state, separators=(",", ":")), pack_records(recs)))

    def load_suspended(self):
        return [(r["key"], r["saved"], json.loads(r["state"]), unpack_records(r["data"])) for r in self.x("SELECT * FROM suspended")]

    def drop_suspended(self, key):
        self.x("DELETE FROM suspended WHERE key=?", (key,))

    @staticmethod
    def evs_col(recs):
        """the HISTORY_EVENTS kinds that happen in a record list: |a|b|"""
        have = {S.EVENT_NAMES.get(r[5]) for r in recs if r[0] == S.R_EVENT}
        return "|" + "".join(k + "|" for k in S.HISTORY_EVENTS if k in have)

    # ---- joining stored segments of one match (crash append, admin merge) ----
    @staticmethod
    def stream_info(recs):
        """(first tick, last tick, key ticks, n events, end json or None) of a record list"""
        first = last = None; keys = []; nev = 0; end = None
        for r in recs:
            tk = S.rec_tick(r)
            if tk is not None:
                if first is None: first = tk
                last = tk if last is None else max(last, tk)
            if r[0] == S.R_KEY: keys.append(tk)
            elif r[0] == S.R_EVENT: nev += 1
            elif r[0] == S.R_END: end = json.loads(r[1:].decode())
        return first, last, keys, nev, end

    @staticmethod
    def join_streams(segs):
        """segs: record lists in tick order (each: info, key, ..., end). Result: the first info, all state records, the LAST end.
        A segment that overlaps the previous one in ticks is cut at its first keyframe past the previous last tick (a delta must never lose its base)."""
        out = [segs[0][0]]; last = None
        for recs in segs:
            body = [r for r in recs[1:] if r[0] != S.R_END]
            if last is not None:
                k = next((j for j, r in enumerate(body) if r[0] == S.R_KEY and S.rec_tick(r) > last), None)
                if k is None: continue
                ent = next((r for r in reversed(body[:k]) if r[0] == S.R_ENT), None)
                body = ([ent] if ent else []) + body[k:]
            out.extend(body)
            ts = [S.rec_tick(r) for r in body if S.rec_tick(r) is not None]
            if ts: last = max(ts + ([last] if last is not None else []))
        out.append(next(r for r in reversed(segs[-1]) if r[0] == S.R_END))
        return out

    def _rewrite(self, mid, recs, ended, started=None):
        """replace the stream of stored match `mid` (header columns recomputed from the stream)"""
        first, last, keys, nev, end = self.stream_info(recs)
        blob = pack_records(recs); frames = last - first + 1
        with self.lock:
            hz = self.db.execute("SELECT tick_hz FROM matches WHERE id=?", (mid,)).fetchone()[0]
            self.db.execute("UPDATE matches SET data=?, size=?, frames=?, duration=?, ended=?, result=?, winner=?, reason=?, keys=?, events=?, evs=?, started=COALESCE(?,started) WHERE id=?",
                            (blob, len(blob), frames, frames / hz, ended, json.dumps(end, separators=(",", ":")), end.get("winner_team", 255), end.get("end_kind", 0),
                             json.dumps(keys), nev, self.evs_col(recs), started, mid))

    def find_resume_target(self, key, first_tick, window_s, tol_ticks=300, max_gap_ticks=30 * 600):
        """stored, INCOMPLETE (no RESULT) match with this key that ended within window_s and whose last tick continues at first_tick -> id or None"""
        for r in self.x("SELECT id, ended, result FROM matches WHERE key=? AND ended>? ORDER BY id DESC", (key, time.time() - window_s)):
            end = json.loads(r["result"])
            if end.get("incomplete") and end["end_tick"] - tol_ticks <= first_tick <= end["end_tick"] + max_gap_ticks:
                return r["id"]
        return None

    def append_match(self, mid, recs, pubs):
        """append a continuing segment `recs` (info, key, ..., end) to stored match mid"""
        old = unpack_records(self.get_data(mid))
        self._rewrite(mid, self.join_streams([old, recs]), time.time())
        with self.lock:
            have = {r[0] for r in self.db.execute("SELECT pub FROM match_pubs WHERE match_id=?", (mid,))}
            self.db.executemany("INSERT INTO match_pubs(match_id,pub,slot) VALUES(?,?,?)", [(mid, p, sl) for p, sl in pubs if p not in have])
        self.refresh_rating(mid)

    def merge_matches(self, ids):
        """join stored matches of ONE key into ids[0] (tick order, final RESULT kept); the others are deleted. -> (target id, segments)"""
        rows = {}
        if len(set(ids)) != len(ids): raise ValueError("duplicate id")
        for i in ids:
            r = self.x("SELECT key, started, ended, data FROM matches WHERE id=?", (i,))
            if not r: raise ValueError("no stored match %d" % i)
            rows[i] = (r[0]["key"], r[0]["started"], unpack_records(r[0]["data"]), r[0]["ended"])
        if len(set(v[0] for v in rows.values())) != 1: raise ValueError("matches have different keys: " + ", ".join("%d=%s" % (i, v[0]) for i, v in rows.items()))
        order = sorted(ids, key=lambda i: self.stream_info(rows[i][2])[0] or 0)
        recs = self.join_streams([rows[i][2] for i in order])
        tgt = ids[0]
        self._rewrite(tgt, recs, max(v[3] for v in rows.values()), min(v[1] for v in rows.values()))
        with self.lock:
            for i in ids[1:]:
                for p, sl in self.db.execute("SELECT pub, slot FROM match_pubs WHERE match_id=?", (i,)).fetchall():
                    if not self.db.execute("SELECT 1 FROM match_pubs WHERE match_id=? AND pub=?", (tgt, p)).fetchone():
                        self.db.execute("INSERT INTO match_pubs(match_id,pub,slot) VALUES(?,?,?)", (tgt, p, sl))
                self.db.execute("DELETE FROM matches WHERE id=?", (i,)); self.db.execute("DELETE FROM match_pubs WHERE match_id=?", (i,))
        self.refresh_rating(tgt)
        return tgt, len(ids)

    def list_matches(self, mode=None, char=None, player=None, since=None, until=None, limit=50, offset=0, stage=None, event=None, longest=False, debug=False):
        w, a = ["debug=?"], [1 if debug else 0]      # test-run (debug) matches never show in the normal lists

        if mode is not None: w.append("mode=?"); a.append(mode)
        if char is not None: w.append("chars LIKE ?"); a.append("%%|%d|%%" % char)
        if player: w.append("names LIKE ?"); a.append("%%%s%%" % player.lower().replace("%", "").replace("_", ""))
        if stage is not None: w.append("stage=?"); a.append(stage)
        if event is not None: w.append("instr(evs, ?)"); a.append("|%s|" % event)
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

    def id_by_key(self, key):
        r = self.x("SELECT id FROM matches WHERE key=? ORDER BY id DESC LIMIT 1", (key,))
        return r[0][0] if r else None

    def get_data(self, mid):
        r = self.x("SELECT data FROM matches WHERE id=?", (mid,))
        return r[0][0] if r else None

    def my_matches(self, pubs):
        """matches these publishers (one player's installs) contributed to: [(row, slot, other_contributors)] newest first"""
        pubs = [pubs] if isinstance(pubs, str) else list(pubs)
        out, seen = [], set()
        for pub in pubs:
            for r in self.x("SELECT match_id, slot FROM match_pubs WHERE pub=?", (pub,)):
                if r[0] in seen: continue
                row = self.get_match(r[0])
                if not row: continue
                seen.add(r[0])
                others = self.x("SELECT COUNT(*) FROM match_pubs WHERE match_id=? AND pub NOT IN (%s)" % ",".join("?" * len(pubs)), [r[0]] + pubs)[0][0]
                out.append((row, r[1], others))
        out.sort(key=lambda x: -x[0]["started"])
        return out

    def filters(self):
        """what the public matches can be filtered by: only values that at least one of them has"""
        rows = self.x("SELECT DISTINCT mode, stage, chars, evs FROM matches WHERE debug=0")
        split = lambda i: {v for r in rows for v in (r[i] or "").split("|") if v}
        chars = sorted(int(c) for c in split(2) if c != "0")
        return {"modes": sorted({r[0] for r in rows}), "stages": sorted({r[1] for r in rows}), "chars": chars, "events": sorted(split(3)), **self.char_names(chars)}

    def match_ids(self):
        """{match key: id} of the public matches whose replay is still stored"""
        return {r[0]: r[1] for r in self.x("SELECT key, id FROM matches WHERE debug=0 OR debug IS NULL")}

    def recent_for_pubs(self, pubs, n):
        """-> ([(row, slot)] newest first, how many there are in all)"""
        rows = [(r[0], r[1]) for r in self.my_matches(pubs) if not r[0]["debug"]]     # a player page never lists test-run (debug) matches
        return rows[:n], len(rows)

    def delete_by_pub(self, pub, only=None):
        """"delete my matches": a match nobody else contributed to is deleted; otherwise only MY data goes: my player slot's name becomes
        'Player N' (also inside the stored INFO record) and my publisher link is dropped. -> (deleted, anonymised)"""
        if only is None: self.x("DELETE FROM pub_cards WHERE pub=?", (pub,))
        if only is None: self.x("DELETE FROM pub_names WHERE pub=?", (pub,))       # name visibility goes; the rating record (no name, no replay) stays
        rows = self.x("SELECT match_id, slot FROM match_pubs WHERE pub=?" + (" AND match_id=?" if only is not None else ""), (pub,) + ((only,) if only is not None else ()))
        dele = ano = 0
        for mid, slot in rows:
            others = self.x("SELECT COUNT(*) FROM match_pubs WHERE match_id=? AND pub<>?", (mid, pub))[0][0]
            if others == 0:
                with self.lock:
                    self.db.execute("DELETE FROM matches WHERE id=?", (mid,)); self.db.execute("DELETE FROM match_pubs WHERE match_id=?", (mid,))
                dele += 1; continue
            r = self.x("SELECT info, data FROM matches WHERE id=?", (mid,))
            if r and slot is not None and slot >= 0:
                info = json.loads(r[0][0])
                for p in info["players"]:
                    if p["pid"] == slot: p["name"] = "Player %d" % (slot + 1); [p.pop(k, None) for k in S.CARD_KEYS]
                recs = unpack_records(r[0][1]); recs[0] = S.rec_info(info)
                players = info["players"]
                names = "|" + "|".join(p["name"].lower() for p in players if p["name"]) + "|"
                with self.lock:
                    self.db.execute("UPDATE matches SET info=?, players=?, names=?, data=?, size=? WHERE id=?",
                                    (json.dumps(info, separators=(",", ":")), json.dumps(players, separators=(",", ":")), names, pack_records(recs), 0, mid))
                    self.db.execute("UPDATE matches SET size=length(data) WHERE id=?", (mid,))
            with self.lock:
                self.db.execute("DELETE FROM match_pubs WHERE match_id=? AND pub=?", (mid, pub))
            ano += 1
        return dele, ano

    def delete_by_pubs(self, pubs, only=None):
        """delete_by_pub for one player's devices. A battle several of them shared counts once: deleted if nobody else shared it."""
        dele = ano = 0
        for i, pub in enumerate(pubs):
            rest = list(pubs[i + 1:])      # what a later device of this player also shared is counted there
            shared = self.x("SELECT COUNT(DISTINCT a.match_id) FROM match_pubs a JOIN match_pubs b ON a.match_id=b.match_id WHERE a.pub=? AND b.pub IN (%s)" % ",".join("?" * len(rest)) +
                            (" AND a.match_id=?" if only is not None else ""), (pub, *rest) + ((only,) if only is not None else ()))[0][0] if rest else 0
            d, a = self.delete_by_pub(pub, only); dele += d; ano += a - shared
        return dele, ano

    def delete_key(self, key):
        with self.lock:
            ids = [r[0] for r in self.db.execute("SELECT id FROM matches WHERE key=?", (key,))]
            for i in ids:
                self.db.execute("DELETE FROM matches WHERE id=?", (i,)); self.db.execute("DELETE FROM match_pubs WHERE match_id=?", (i,))
            self.db.execute("DELETE FROM rating_records WHERE key=?", (key,))        # admin removal of a (test / abusive) match: its rating record goes too
        return len(ids)

    def mark_debug(self, ids=None, before=None, debug=True):
        """move stored matches to the debug view (debug=False: back to the normal site); ids = list of match ids and / or before = started < unix time.
        Their rating records go too (never in rankings / W-L / players); the pubs of a match marked debug are registered as debug publishers.
        Returns the matches changed."""
        w, a = [], []
        if ids: w.append("id IN (%s)" % ",".join("?" * len(ids))); a += list(ids)
        if before: w.append("started<?"); a.append(float(before))
        if not w: return []
        with self.lock:
            rows = [(r[0], r[1]) for r in self.db.execute("SELECT id,key FROM matches WHERE debug=? AND (%s)" % " AND ".join(w), [0 if debug else 1] + a)]
            for mid, key in rows:
                self.db.execute("UPDATE matches SET debug=? WHERE id=?", (1 if debug else 0, mid))
                if debug:
                    self.db.execute("DELETE FROM rating_records WHERE key=?", (key,))
                    self.db.execute("UPDATE pubs SET note='debug' WHERE note IS NULL AND pub IN (SELECT pub FROM match_pubs WHERE match_id=?)", (mid,))
        if not debug:
            for mid, key in rows: self.refresh_rating(mid)
        return [r[0] for r in rows]

    def purge(self, keep_days, max_matches, max_bytes):
        n = 0
        with self.lock:
            q = self.db.execute
            # test-run (debug) matches: short-lived, newest 100 / 3 days only, and never counted against the real matches' limits
            n += q("DELETE FROM matches WHERE debug=1 AND (started<? OR id NOT IN (SELECT id FROM matches WHERE debug=1 ORDER BY started DESC LIMIT 100))", (time.time() - 3 * 86400,)).rowcount
            if keep_days:
                n += q("DELETE FROM matches WHERE debug=0 AND started<?", (time.time() - keep_days * 86400,)).rowcount
            while True:
                cnt, size = q("SELECT COUNT(*),COALESCE(SUM(size),0) FROM matches WHERE debug=0").fetchone()
                if (max_matches and cnt > max_matches) or (max_bytes and size > max_bytes):
                    n += q("DELETE FROM matches WHERE id IN (SELECT id FROM matches WHERE debug=0 ORDER BY started LIMIT 20)").rowcount
                else:
                    break
            q("DELETE FROM match_pubs WHERE match_id NOT IN (SELECT id FROM matches)")
        return n

    def stats(self):
        r = self.x("SELECT COUNT(*),COALESCE(SUM(size),0) FROM matches")[0]
        return {"matches": r[0], "bytes": r[1]}
