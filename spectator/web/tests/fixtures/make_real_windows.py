#!/usr/bin/env python3
"""Builds real_windows.json.gz: short windows of REAL stored matches (the server's replay JSON, as the viewer receives it) around the events that used to show up twice
(EX mode on / off, EX burst, KO, BRV break, two-stage HP hits). Player names are replaced. Needs a copy of the server's spectate.db (never the live file):
    make_real_windows.py COPY_OF_spectate.db OUT.json.gz            (run from psprecomp/tools/spectate_server)"""
import gzip, json, sqlite3, sys
sys.path.insert(0, '.')
import schema as S, store, webcompat as W
WINDOWS = [(1, 4110, 4300, 'EX mode on + BRV break'), (1, 4850, 4950, 'EX mode off'), (1, 5490, 5600, 'KO + HP hit'), (1, 7180, 7300, 'EX burst'), (3, 900, 1000, 'two-stage HP hit'), (3, 6000, 6100, 'KO'), (3, 2350, 2450, 'EX mode on')]
db = sqlite3.connect('file:%s?mode=ro' % sys.argv[1], uri=True); out = []
for mid in sorted({w[0] for w in WINDOWS}):
    data, = db.execute('select data from matches where id=?', (mid,)).fetchone()
    recs = store.unpack_records(data); info = json.loads(recs[0][1:])
    for p in info['players']: p['name'] = 'Player %d' % p['pid']
    rf = W.replay_file(info, recs[1:], mid, 0, None)
    for (m, lo, hi, what) in WINDOWS:
        if m != mid: continue
        out.append({'what': what, 'source': 'stored match %d, ticks %d-%d' % (mid, lo, hi), 'match': rf['match'], 'frames': [f for f in rf['frames'] if lo <= f['t'] <= hi]})
with gzip.open(sys.argv[2], 'wt') as f: json.dump(out, f, separators=(',', ':'))
