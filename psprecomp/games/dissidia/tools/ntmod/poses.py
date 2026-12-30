"""NT's idle as poses the game only draws: p_<code>_<costume>.poses next to the model (runtime/nt_poses.h).
python3 -m ntmod.poses NT_FOLDER DISC MOD_FOLDER

The model keeps 012's motions, so hits, steps and online matches stay 012's; the runtime puts these poses in the place of 012's for the drawing."""
import os
import re
import struct
import sys

import numpy as np

IDLE = 1, 10                  # 012's scripts for standing
LOOSE = {'trans_include', 'camera_include', 'camera2_include'}
PARTS = re.compile(r'(m_)?wep\d+(_c)?')   # weapon parts of their own (Kuja's orbs): they stay 012's, NT's motions hide them under the floor
LIMBS = 'l_foarm', 'r_foarm', 'l_hand', 'r_hand', 'l_tibia', 'r_tibia', 'l_foot', 'r_foot', 'chest', 'head'
SAME = 0.10                   # m: two idles whose limbs are this near all the way are the same stance
PACKS = {'for101': 'for100'}  # the Paladin's fight motions are in the Dark Knight's pack


def clip_names(data):
    """the motions' names in a GAPK pack: behind the MotIndex tree of 8 bytes a node, two u16 for each clip (offsets of the name's end and of its start)"""
    n, = struct.unpack_from('<I', data, 0x14)
    at = data.find(b'MotIndex')
    at = next(t for t in range(at + 16, at + 48 + 8 * n, 4) if struct.unpack_from('<2H', data, t)[1] == 4 * n)
    word = lambda o: data[at + o + 1:at + o + 1 + data[at + o]].decode('ascii')
    return [word(b) + word(a) for a, b in (struct.unpack_from('<2H', data, at + 4 * k) for k in range(n))]


def table(bones, parents, posed, clips, stance=None, shown=()):
    """"NTPO", u32 version, u32 bones, u32 posed ones, u32 clips; i16 parent of each bone; u16 number of each posed one; then per clip u32 kind (0: loops at
    its own speed, 1: a frame for each of 012's), u32 frames, u32 scripts and those of 012 it is for, and per frame and posed bone its place seen from its
    parent (without one: from the fighter's own place): f32 quaternion xyzw, f32 translation (kind 1, without a parent: what it is off 012's).
    shown: the weapon parts (bone numbers) in his hands then, which 012 hides: "SHOW", u32 count, u16 numbers.
    stance: 012's own (numbers of the limbs, the hips first; their places in each frame): "STND", u32 limbs, u32 frames, u16 numbers, f32 places from the hips"""
    out = b'NTPO' + struct.pack('<4I', 2, bones, len(posed), len(clips)) + np.asarray(parents, '<i2').tobytes() + np.asarray(posed, '<u2').tobytes()
    out += b'\0' * (-len(out) % 4)
    for scripts, kind, q in clips:
        out += struct.pack('<3I%dI' % len(scripts), kind, len(q), len(scripts), *scripts) + np.asarray(q, '<f4').tobytes()
    if shown:
        out += b'SHOW' + struct.pack('<I%dH' % len(shown), len(shown), *shown)
        out += b'\0' * (-len(out) % 4)
    if stance:
        numbers, at = stance
        out += b'STND' + struct.pack('<2I', len(numbers), len(at)) + np.asarray(numbers, '<u2').tobytes()
        out += b'\0' * (-len(out) % 4) + np.asarray(at, '<f4').tobytes()
    return out


def warp(a, b):
    """the frame of motion `b` for each of motion `a` (places of the limbs, a row a frame), and how far the two are apart on the way (m)"""
    D = np.linalg.norm(a[:, None] - b[None], axis=-1) / np.sqrt(a.shape[1] / 3)
    C = np.full((len(a) + 1, len(b) + 1), np.inf)
    C[0, 0] = 0
    for i in range(len(a)):
        for j in range(len(b)):
            C[i + 1, j + 1] = D[i, j] + min(C[i, j], C[i, j + 1], C[i + 1, j])
    i, j, way = len(a), len(b), []
    while i and j:
        way.append((i - 1, j - 1))
        i, j = min(((i - 1, j - 1), (i - 1, j), (i, j - 1)), key=lambda x: C[x])
    way = np.array(way[::-1])
    at = np.array([way[way[:, 0] == f, 1].mean() for f in range(len(a))])
    wide = np.pad(at, 3, mode='reflect', reflect_type='odd')     # (evened out: the steps of the way would show as jerks)
    k = np.array([1, 6, 15, 20, 15, 6, 1]) / 64
    return np.clip(np.convolve(wide, k, 'valid'), 0, len(b) - 1), C[-1, -1] / len(way)


def retarget(nt, disc, recipe, path):
    """NT's motions on the built model `path`"""
    from dfx import spring
    from . import g1m, hands, scenes
    from .body import Character
    from .build import gmpk_split, held_weapons, scene_hands, weapon_sets
    code, name = recipe['mod']['code'], os.path.basename(path)[:-4]
    body = open(path, 'rb').read()
    ch = Character.load(body)
    ch.motions = [m for m in ch.motions if not m.name.startswith(scenes.PREFIX)]
    g1ms = [b for k, b in gmpk_split(nt.read(recipe['package'])) if k == 'g1m']
    sk = g1m.Skeleton.from_g1m(g1ms[recipe['g1m']['skeleton']])
    skin = scenes.flesh([g1m.Model(g1ms[i], sk) for i in dict.fromkeys([recipe['g1m']['body'], *recipe['g1m'].get('extra', [])])], sk, recipe)
    sets = dict(weapon_sets(recipe)) if recipe.get('weapons') else {}
    key = name[-2:] if name[-2:] in sets else None
    held = held_weapons(nt, bytes(disc.read('obj/p_%s_%s.gmo' % (code, key or '1p'))), sets[key]) if sets else None
    r = scenes.Retarget(sk, recipe, ch, scene_hands(recipe), held, hands.REST.get(name[2:]), skin)
    r.costume = name[2:]
    r.springs = [struct.unpack_from('<h', x)[0] for x in spring.parse(spring.arc_entry(bytes(disc.read('obj/p_%s.objx' % code))))['records']]
    return r


def places(r, clip, state):
    """an NT motion on r's body: every bone's place seen from its parent, and the limbs from the hips. state: empty at first, then keeps `posed`"""
    from . import motion, scenes
    ch = r.ch
    r._cape = r._braid = r._dress = lambda *a, **k: None                   # the cloth stays the game's
    m = r.body('POSE', [clip], [clip.frames], 0, ch.motions[0])
    posed = state.setdefault('posed', sorted({b.bone for b in m.bindings if b.bone not in r.springs and ch.bones[b.bone].name not in LOOSE
                                      and not PARTS.fullmatch(ch.bones[b.bone].name)}))
    W = motion.poses(ch, m, np.arange(clip.frames, dtype=float))
    L = np.stack([np.linalg.pinv(W[:, p]) @ W[:, b] if (p := ch.bones[b].parent) >= 0 else W[:, b] for b in posed], 1)
    return np.concatenate([np.stack([turns(L[:, i]) for i in range(len(posed))], 1), L[..., :3, 3]], -1), limbs(r, W)


def turns(M):
    """the turns of matrices (n, 4, 4) as quaternions xyzw; none for a flat one"""
    from . import scenes
    R = M[..., :3, :3] / np.maximum(np.linalg.norm(M[..., :3, :3], axis=1, keepdims=True), 1e-6)
    return scenes.quats(np.where(np.abs(np.linalg.det(R))[:, None, None] > 0.5, R, np.eye(3)))


def limbs(r, W):
    N = r.names
    return (W[:, [N[x] for x in LIMBS if x in N]][..., :3, 3] - W[:, None, N['hip'], :3, 3]).reshape(len(W), -1)


def apart(a, b, n=60):
    """how far two loops of limbs are apart (m), whichever moment each starts at"""
    a, b = (x[(np.arange(n) * len(x)) // n] for x in (a, b))
    return min(np.linalg.norm(a - np.roll(b, k, 0), axis=1).mean() for k in range(n)) / np.sqrt(a.shape[1] / 3)


def bake(nt, disc, recipe, path, log=print):
    """NT's idle for the built model `path` -> bytes, None where 012 has the same stance"""
    from . import g2a, motion, scenes
    code, name = recipe['mod']['code'], os.path.basename(path)[:-4]
    r = retarget(nt, disc, recipe, path)
    ch = r.ch
    who = re.match(r'character/p_([a-z]+\d+)_', recipe['package']).group(1)
    who = PACKS.get(who, who)
    pack = nt.read('character/p_%s/p_%s_mot_00.gapk' % (who, who))
    stand, state = dict(zip(clip_names(pack), (a for _, a in g2a.gapk(pack))))['000A'], {}
    q, at = places(r, stand, state)
    idle = ch.motions[scenes.script_motions(bytes(disc.read('obj/p_%s.objx' % code)))[IDLE[0]]]
    own = limbs(r, motion.poses(ch, idle, np.arange(int(idle.frame_end) + 1, dtype=float)))
    off = apart(own, at)
    shown = [r.names[x] for x in recipe.get('idle_shows', ()) if x in r.names]
    log('%s: NT idle, %d frames, limbs %.0f cm apart from 012%s' % (name, len(q), 100 * off, '' if off > SAME or shown else ': the same stance, left out'))
    if off <= SAME and not shown:
        return None
    n = max(2, round((len(q) - 1) * 30 / stand.rate) + 1)        # (the runtime counts 30 a second)
    clips = [(IDLE, 0, q[np.round(np.linspace(0, len(q) - 1, n)).astype(int)])]
    return table(len(ch.bones), [b.parent for b in ch.bones], state['posed'], clips,
                 ([r.names[x] for x in ('hip', *LIMBS) if x in r.names], own), shown)


def main(nt_dir, disc_dir, folder, bake=bake, kind='.poses'):
    import charmod
    from . import build
    nt, disc, obj = build.NTArchive(nt_dir), charmod.Disc(disc_dir), os.path.join(folder, 'install', 'obj')
    recipe = next(r for r in build.RECIPES.values() if r['mod']['folder'] == os.path.basename(os.path.normpath(folder)))
    for f in sorted(os.listdir(obj)):
        if re.fullmatch(r'p_%s_\dp\.gmo' % recipe['mod']['code'], f):
            data = bake(nt, disc, recipe, os.path.join(obj, f))
            if data is None:
                continue
            with open(os.path.join(obj, f[:-4] + kind), 'wb') as o:
                o.write(data)
            print('%s: %d KB' % (f[:-4] + kind, len(data) >> 10))


if __name__ == '__main__':
    main(*sys.argv[1:4])
