import re, time
GRP = re.compile(r'joined group "(\d+)"')
def after_lobby(t):
    i = t.rfind('joined group "LOBBY0"')
    return t[i:] if i >= 0 else ''
def lobby_challenge(A, B, scale, wait):
    """event-driven Online Lobby step: both in LOBBY0, A sends the battle request, B accepts until it has joined A's battle group (A re-sends when no group shows)."""
    bt = lambda c, mask, ms=120: c.cmd('B %x %d' % (mask, ms))
    wait(lambda: all('joined group "LOBBY0"' in c.text() for c in (A, B)), 90 * scale, 'both in the lobby')
    time.sleep(4 * scale)
    bt(A, 0x10); time.sleep(0.8 * scale); bt(A, 0x4000); time.sleep(3 * scale); bt(A, 0x4000)
    end = time.time() + 90 * scale; last_req = time.time()
    while time.time() < end:
        ga, gb = GRP.findall(after_lobby(A.text())), GRP.findall(after_lobby(B.text()))
        if ga and gb and gb[-1] == ga[-1]:
            return True
        if gb:   # (B in a battle group A is not in yet: wait for A)
            pass
        elif time.time() - last_req > 5 * scale:
            bt(B, 0x4000)   # B: YES on "Accept challenge and begin online match?" (no log line marks the dialog; the press is harmless before it)
        if not ga and time.time() - last_req > 30 * scale:
            bt(A, 0x4000); last_req = time.time()   # A: the request again
        time.sleep(3 * scale)
    return False
