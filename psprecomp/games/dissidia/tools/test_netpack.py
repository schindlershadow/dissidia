"""netpack.py: what an owner sends of an added fighter builds the same files again at the other player's, and the compiled-in list is the JSON's (made-up files): python3 test_netpack.py"""
import json
import os
import random
import re
import tempfile

import netpack as N

rnd = random.Random(1)
body, moves = rnd.randbytes(5000), rnd.randbytes(3000)
files = {'install/obj/p_x_1p.gmo': b'NT', 'install/obj/p_x_2p.gmo': b'NT2', 'install/obj/p_x_1p_a.gmo': b'NT', 'install/obj/p_x.objx': moves, 'install/obj/p_x_a.objx': moves[:900] + b'assist' + moves[900:],
         'install/obj/p_x_1p.poses': body[:600], 'install/obj/p_x_2p.poses': body[:600], 'install/obj/p_x_3p.poses': body[:600],
         'voice_jp/voice/en/battle/voice_p_x_00.scd': body[7:900], 'install/textures/0.png': b'sharp', 'install/obj/p_x_zako.gmo': b'small', 'scenes/a.bin': b'scene'}
with tempfile.TemporaryDirectory() as t:
    package, models = os.path.join(t, 'p'), os.path.join(t, 'm')
    for p, d in files.items():
        os.makedirs(os.path.dirname(os.path.join(package, p)), exist_ok=True)
        open(os.path.join(package, p), 'wb').write(d)
    os.makedirs(models)
    for o in '12':
        open(os.path.join(models, 'p_x_%sp.gmo' % o), 'wb').write(body + o.encode())
    N.share(package, models, 'x')
    there, sent = {}, set()
    for f in json.load(open(os.path.join(package, 'share', 'list.json')))['files']:      # as net_packs.cpp does it, in the list's order
        base = there[f['base']] if f['base'] else b''
        assert (len(base), N.sha(base) if base else '') == (f['base_size'], f['base_sha256'])
        if f['sha256'] == f['base_sha256']:
            there[f['path']] = base
        else:
            there[f['path']] = N.decode(open(os.path.join(package, 'share', f['sha256'] + '.dlt'), 'rb').read(), base)
            sent.add(f['sha256'] + '.dlt')
        assert (len(there[f['path']]), N.sha(there[f['path']])) == (f['size'], f['sha256'])
    want = {p: d for p, d in files.items() if p.startswith(('install/obj', 'voice_jp')) and 'zako' not in p}
    want.update({'install/obj/p_x_1p.gmo': body + b'1', 'install/obj/p_x_1p_a.gmo': body + b'1', 'install/obj/p_x_2p.gmo': body + b'2'})      # the simple models, not NT's
    assert there == want
    assert set(os.listdir(os.path.join(package, 'share'))) == sent | {'list.json'}        # the same poses three times: sent once
    line = '9 nm=x'
    marks = [N.mark(package, 'rin200', 35, line)]
    for n, d in ('w_rin201.objx', b'hits'), ('w_rin201.objx', b'hitS'):                   # his companion's blows have to be the same in both games
        open(os.path.join(package, 'install/obj', n), 'wb').write(d)
        marks.append(N.mark(package, 'rin200', 35, line))
    assert len(set(marks)) == 3
    open(os.path.join(package, 'install/obj/w_rin201.gmo'), 'wb').write(b'NT')
    try:
        N.share(package, models, 'x')
    except ValueError as e:
        assert 'w_rin201.gmo' in str(e)
    else:
        raise AssertionError("NT's own model would be sent")

listed = json.load(open(N.GUESTS_JSON, encoding='utf-8'))['fighters']
inc = open(N.GUESTS_INC, encoding='utf-8').read()
for g in listed:
    assert '0x%08Xu' % g['mark'] in inc and '{"%s", %d, %d, {' % (g['name'], g['version'], g['char']) in inc and ')~~"' not in g['roster'] + g['abilities'] + g['menu']
    assert re.findall(r'^    \{"([^"]+)", (\d+), "(\w+)"', inc, re.M) == [(f['path'], str(f['size']), f['sha256']) for x in listed for f in x['files']]
print('ok')
