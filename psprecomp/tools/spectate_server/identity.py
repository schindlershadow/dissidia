"""Player identity (issue #179): a server-side PLAYER is a set of publisher ids (installs). Pure function of stored facts, so it is recomputed
whenever a fact changes (and after deletions):
  1. Discord: publishers that signed in to Discord itself (OAuth, on the web page) with the same account are one player. Ids are stored only as
     HMAC-SHA256(server secret, id). The id a game reports is a claim anybody can make: it links nothing, it only tells copied sidecars apart (2).
  2. Sidecar: a per-player random UUID kept next to the save (carried by cloud sync / save transfer, not by "export save"). Publishers that
     report the same UUID are one player, UNLESS that UUID was reported together with two different Discord ids: that is a copied file, so it
     links nobody (Discord links still apply) and every publisher in that group WITHOUT a Discord id is told to regenerate its sidecar.
  3. Manual: edges made on the web "My matches" page (one-time device code or recovery code); removed by "unlink".
Display names are not part of identity: they come from the latest match of the player (ranking.compute)."""
import hashlib, hmac


def discord_hash(secret, did):
    d = "".join(ch for ch in str(did) if ch.isdigit())
    if not (15 <= len(d) <= 22): return ""
    return hmac.new(secret, b"discord|" + d.encode(), hashlib.sha256).hexdigest()[:32]


def entity_id(pubs):
    return "p" + hashlib.sha256(min(pubs).encode()).hexdigest()[:10]


def resolve(pubs, ident, manual):
    """pubs: iterable of pub ids; ident: {pub: (proven discord hash or '', uuid or '', claimed discord hash or '')}; manual: iterable of (a, b).
    -> (pub -> entity id, set of pubs that must regenerate their sidecar uuid)"""
    par = {p: p for p in pubs}
    def find(x):
        while par[x] != x: par[x] = par[par[x]]; x = par[x]
        return x
    def union(a, b):
        if a not in par or b not in par: return
        ra, rb = find(a), find(b)
        if ra != rb: par[max(ra, rb)] = min(ra, rb)
    by_d, by_u = {}, {}
    for p, (d, u, _) in ident.items():
        if p not in par: continue
        if d: by_d.setdefault(d, []).append(p)
        if u: by_u.setdefault(u, []).append(p)
    for ps in by_d.values():
        for q in ps[1:]: union(ps[0], q)
    regen = set()
    for u, ps in by_u.items():
        who = {p: ident[p][0] or ident[p][2] for p in ps}
        ds = {d for d in who.values() if d}
        if len(ds) >= 2:
            regen.update(p for p in ps if not who[p])       # a copied file: no uuid link; the non-Discord side gets a fresh sidecar
            continue
        for q in ps[1:]: union(ps[0], q)
    for a, b in manual: union(a, b)
    groups = {}
    for p in par: groups.setdefault(find(p), []).append(p)
    return {p: entity_id(g) for g in groups.values() for p in g}, regen
