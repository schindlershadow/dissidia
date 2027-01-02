"""A built model's cape as cloth the game swings while it is played: p_<code>_<costume>.cloth next to the model (runtime/nt_cloth.h).
python3 -m ntmod.cloth NT_FOLDER DISC MOD_FOLDER

The same sheet as in the scenes (drape.py), which are worked out beforehand; here the runtime hangs it on the fighter's bones, only for the drawing."""
import re
import struct
import sys

import numpy as np

from . import poses

CELL = 0.07                   # m: one point of the skin in each; the game has 1/60 s for all of it


def table(sheet, skin, bind, chest, lifts, keyed=True):
    """"NTCL", u32 version (1; 2: not `keyed`, NT's scenes have no motion for it), bones, columns, rows, points of the skin, chains, lifts, the chest's bone; then, all f32 but the numbers (i32):
    each bone's rest matrix (3 rows of 4); per column its two pins (bone, place on it) x 2 and how far it is from the first to the second;
    the sheet at rest (column by column) and its distance from the skin; per point of the skin place, normal, 3 bones, 3 weights;
    per chain its column, its bones' count, the bones, their joints (one more, in rows), their share; per lift (what is drawn between a shoulder and a
    cape's low top) its bone and the top's place"""
    C, R = sheet.rest.shape[:2]
    P, N, B, W = (np.asarray(x) for x in skin[:4])
    side = np.abs(N).argmax(1)                                   # (one for each of the six ways the skin faces there)
    at = np.unique(np.c_[np.floor(P / CELL), side, N[np.arange(len(N)), side] > 0].astype(int), axis=0, return_index=True)[1]
    P, N, B, W = P[at], N[at], B[at], W[at]
    assert B.shape[1] == 3
    f = lambda x: np.asarray(x, '<f4').tobytes()
    out = b'NTCL' + struct.pack('<8I', 1 if keyed else 2, len(bind), C, R, len(P), len(sheet.chain), len(lifts), chest) + f(bind[:, :3])
    for x in sheet.mix:
        i = min(int(x), len(sheet.pins) - 2)
        for b, p in sheet.pins[i:i + 2]:
            out += struct.pack('<i3f', b, *p[:3])
        out += f(x - i)
    out += f(sheet.rest) + f(sheet.gap)
    for p, n, b, w in zip(P, N, B, W):
        out += f(p) + f(n) + struct.pack('<3i', *b) + f(w)
    for k, (c, joint, share) in enumerate(zip(sheet.chain, sheet.at, sheet.share)):
        out += struct.pack('<%di' % (2 + len(c)), sheet.main[1 if sheet.single else k], len(c), *c) + f(joint) + f(share)
    for b, p in lifts:
        out += struct.pack('<i3f', b, *p)
    return out


def swung(skin, co, B, W, swings, reach=0.08):
    """the skin with what hangs on him (a sash, a skirt, Kain's tail) on the bones the game swings it with, those of the built model (co, B, W) next to it:
    on his hips it stood still in here while the drawn one swung out through the cape"""
    from scipy.spatial import cKDTree
    P, N, b, w, loose = (np.array(x) for x in skin)
    d, near = cKDTree(co).query(P)
    most = np.argsort(-W[near], axis=1, kind='stable')[:, :b.shape[1]]
    b1, w1 = np.take_along_axis(B[near], most, 1), np.take_along_axis(W[near], most, 1)
    on = loose & (d < reach) & ((w1 * np.isin(b1, swings)).sum(1) > 0.5)
    b[on], w[on] = b1[on], w1[on] / w1[on].sum(1, keepdims=True)
    return (P, N, b, w, loose), int(on.sum())


def bake(nt, disc, recipe, path, log=print):
    from . import motion
    r = poses.retarget(nt, disc, recipe, path)
    ch, N = r.ch, r.names
    idle = motion.poses(ch, ch.motions[0], np.array([float(ch.motions[0].frame_start)]))[0]
    parents = [b.parent for b in ch.bones]
    loc = np.stack([np.linalg.pinv(idle[p]) @ idle[i] if p >= 0 else idle[i] for i, p in enumerate(parents)])
    was = idle.copy()
    hips = next(i for i, (j, _) in r.map.items() if j == r.hips)
    r._cape(out := idle[None].copy(), loc[None].copy(), idle, hips, [])      # (a frame of it: that sets up the sheet)
    if r.sheet is None:
        return b''
    sheet, skin = r.sheet
    cape = set(r.cape)
    lifts = []                                                   # (Golbez: _cape has turned what holds the cape's low tops)
    for c, joint in zip(sheet.chain, sheet.rest[[sheet.main[1 if sheet.single else k] for k in range(len(sheet.chain))], 0]):
        q = parents[c[0]]
        if q not in r.map and q not in cape and not np.allclose(out[0, q], was[q], atol=1e-5):
            lifts.append((q, joint))
    loose = [b.name for i, b in enumerate(ch.bones) if i not in cape and b.parent in cape]
    _, co, _, B, W, _ = motion.load(open(path, 'rb').read())
    if not np.isin(B[W > 0], list(cape)).any():                  # an outfit without the cape (Kain's first two): nothing to swing
        return b''
    # (what NT does not move, 012 does: by springs, or by its own motions, like Exdeath's skirts)
    own = [i for i, b in enumerate(ch.bones) if i not in r.map and i not in cape and not re.search('sword|wep|nt_item|arm|hand|clavicle|shoulder', b.name)]
    skin, moved = swung(skin, co, B, W, own)
    log('%s: cape of %s, sheet %d x %d, held by %s, lifts %s, not carried: %s, %d points of the skin swing' % (
        path.split('/')[-1], [[ch.bones[b].name for b in c] for c in sheet.chain], *sheet.rest.shape[:2],
        sorted({ch.bones[b].name for b, _ in sheet.pins}), [ch.bones[b].name for b, _ in lifts], loose, moved))
    return table(sheet, skin, r.bind, N['chest'], lifts)


def _sheet(nt, disc, recipe, path):
    from . import coat
    from .colours import bodies
    own = bodies(recipe, int(re.search(r'_(\d)p\.gmo$', path)[1]))[0][1]
    return coat.sheet(path, own['coat']) if own.get('coat') else bake(nt, disc, recipe, path)


def write(nt, disc, recipe, folder, jobs=1):
    """'cloth': False in a recipe: his cape went through him while the game swung it, he keeps 012's springs; 'coat': the skirt of a coat in the cape's place (coat.py)"""
    return poses.write(nt, disc, recipe, folder, _sheet, '.cloth', jobs) if recipe.get('cloth', True) else []


if __name__ == '__main__':
    poses.main(*sys.argv[1:4], write=write)
