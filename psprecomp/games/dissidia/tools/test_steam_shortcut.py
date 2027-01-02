#!/usr/bin/env python3
"""steam_shortcut.py: only our own entry is updated or removed, never another program with a similar name. Run: python3 test_steam_shortcut.py"""
import os
import sys
import tempfile
import types

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import steam_shortcut as S  # noqa: E402


def entry(name, exe):
    e = S.new_entry()
    S.kv_set(e, "AppName", 1, name)
    S.kv_set(e, "Exe", 1, '"%s"' % exe)
    S.kv_set(e, "appid", 2, S.signed(S.app_id(exe, name)))
    return [0, "0", e]


def names(cfg):
    return [(S.kv_get(e[2], "AppName"), S.unq(S.kv_get(e[2], "Exe"))) for e in S.load_shortcuts(os.path.join(cfg, "shortcuts.vdf"))[0][2]]


with tempfile.TemporaryDirectory() as d:
    d = os.path.realpath(d)
    game, new = os.path.join(d, "game"), os.path.join(d, "new", "play.sh")
    a = types.SimpleNamespace(name=S.NAME, art=d, icon=None, pic1=None, launch_options=None, dry_run=False, keep_steam_input=True)
    other = [("Dissidia", "/usr/bin/ppsspp"), ("Dissidia 012", "/usr/bin/ppsspp"), ("run.sh", "/opt/other/run.sh")]

    def setup(*more):
        with open(os.path.join(d, "shortcuts.vdf"), "wb") as f:
            f.write(S.kv_dump([[0, "shortcuts", [entry(*e) for e in other + list(more)]]]))

    setup()
    S.update_user(d, a, new, [game], lambda *_: None)
    assert names(d) == other + [(S.NAME, new)], names(d)
    assert S.remove_user(d, a, new, [game], lambda *_: None) == 1 and names(d) == other, names(d)
    # ours: under a folder of the game whatever its name, or under a name only this project uses (the game was moved)
    for mine in (("run.sh", game + "/run.sh"), (S.NAME, "/gone/play.sh"), ("Dissidia 012 duodecim Recompiled", "/gone/run.sh"), ("Dissidia 012 Duodecim Final Fantasy", "/gone/DissidiaRecomp")):
        setup(mine)
        S.update_user(d, a, new, [game], lambda *_: None)
        assert names(d) == other + [(S.NAME, new)], (mine, names(d))
print("test_steam_shortcut: ok")
