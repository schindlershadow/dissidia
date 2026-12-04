"""Rank-change notifications (issue #179). Pure functions: no I/O, no clock. The server snapshots every publisher's rank after each re-rating
(store.rank_state), turns a change into an event, and the game / the background helpers poll `GET /api/my/rank` with their token.

Rules (PROTOCOL_V2.md D.6):
  * rank up  = the rank number got smaller, or unranked -> ranked ("ranked" kind);
  * rank down = the rank number got bigger;
  * top 3 flag = an UP that lands on rank 1..3;
  * normal mode: every up notifies, a down notifies only if the old rank was in the top 20; notify_all: every change; notify_off: nothing.
"""
TOP_N = 20          # a rank DOWN notifies in normal mode only when the player was in the top TOP_N
PODIUM = 3


def classify(old, new):
    """(old, new) ranks (int or None) -> None for no notifiable change, else {"kind": "up"|"down"|"ranked", "old", "new", "top3"}.
    A drop back to unranked (an erase, a merge) is not a rank change a player can act on: None."""
    if new is None or old == new: return None
    if old is None: kind = "ranked"
    else: kind = "up" if new < old else "down"
    return {"kind": kind, "old": old, "new": new, "top3": kind != "down" and new <= PODIUM}


def qualifies(ch, settings):
    """ch: classify() result (or None); settings {"notify_all": bool, "notify_off": bool}"""
    if not ch or settings.get("notify_off"): return False
    if settings.get("notify_all"): return True
    if ch["kind"] in ("up", "ranked"): return True
    return ch["old"] is not None and ch["old"] <= TOP_N


def summarize(events, settings):
    """events: oldest-first [{"old","new"}] of the unacknowledged ones -> the NET change a client shows ({"kind","old","new","top3","notify"}) or None.
    Several matches before the next poll collapse into one message: first old rank -> last new rank."""
    if not events: return None
    ch = classify(events[0]["old"], events[-1]["new"])
    if not ch: return None
    ch["notify"] = qualifies(ch, settings)
    return ch


def diff(state, ranks):
    """state {pub: old rank or None} (the snapshot; empty = first run, baseline only), ranks {pub: new rank or None}
    -> (events [(pub, old, new)], new snapshot). A pub without a snapshot row is baselined silently (new install, identity merge)."""
    ev = []
    if state:
        for pub, new in ranks.items():
            if pub in state and state[pub] != new and new is not None: ev.append((pub, state[pub], new))
    return ev, dict(ranks)
