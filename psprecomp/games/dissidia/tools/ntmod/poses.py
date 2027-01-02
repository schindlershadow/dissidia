"""NT's idle, run, landing, dash and recovery as poses the game only draws: p_<code>_<costume>.poses next to the model (runtime/nt_poses.h).
python3 -m ntmod.poses NT_FOLDER DISC MOD_FOLDER

The model keeps 012's motions, so hits, steps and online matches stay 012's; the runtime puts these poses in the place of 012's for the drawing."""
import os
import re
import struct
import sys

import numpy as np

IDLE = 1, 10                  # 012's scripts for standing
LOOSE = {'trans_include', 'camera_include', 'camera2_include'}
PARTS = re.compile(r'(m_)?wep\d+(_c)?|u?[lr]_tentacle\d')   # weapon parts of their own and Cloud of Darkness's tentacles: they stay 012's. NT's motions hide the first under the floor and stretch the others
LIMBS = 'l_foarm', 'r_foarm', 'l_hand', 'r_hand', 'l_tibia', 'r_tibia', 'l_foot', 'r_foot', 'chest', 'head'
# 012's motion -> NT's (the games number them alike), looping?, in the air? The dodges stay 012's: flips on a high way there, low lunges in NT.
# So do jump, fall and air hop (020A, 021A, 023A): the same in both, and 012's do not start at frame 0
MOVES = {'010A': ('010B', True, False), '022A': ('022A', False, False), '051A': ('051B', True, True), '170A': ('170A', False, True)}
OWN = {'fiv200': {'010A'}, 'eht200': {'010A'}}   # another way of moving in NT: Exdeath and Ultimecia walk in 012 and glide there
# {code: {012's motion: pieces of NT's motions one after the other: (motion, from its frame, to its frame, in so many ticks)}}, in the air. 012's hits and ticks stay.
# Hyperdrive, all at NT's own speed: 012 charges in one motion, 60 ticks at least, and shoots in another. He swings back before the 60th as in NT; who holds the button sees him dance on
ATTACKS = {'six200': {'701A': (('731A', 0, 39, 39), ('731B', 0, 21, 21), ('731A', 60, 205, 145), ('731A', 118, 205, 87)), '702A': (('731B', 21, 130, 109),)}}
BLEND = 10                    # ticks in which a piece comes out of the one before
SAME = 0.10                   # m: two idles whose limbs are this near all the way are the same stance
PACKS = {'for101': 'for100'}  # the Paladin's fight motions are in the Dark Knight's pack


def clip_names(data):
    """the motions' names in a GAPK pack: behind the MotIndex tree of 8 bytes a node, two u16 for each clip (offsets of the name's end and of its start)"""
    n, = struct.unpack_from('<I', data, 0x14)
    at = data.find(b'MotIndex')
    at = next(t for t in range(at + 16, at + 48 + 8 * n, 4) if struct.unpack_from('<2H', data, t)[1] == 4 * n)
    word = lambda o: data[at + o + 1:at + o + 1 + data[at + o]].decode('ascii')
    return [word(b) + word(a) for a, b in (struct.unpack_from('<2H', data, at + 4 * k) for k in range(n))]


def table(bones, parents, posed, clips, stance=None, shown=(), pivots=None):
    """"NTPO", u32 version, u32 bones, u32 posed ones, u32 clips; i16 parent of each bone; u16 number of each posed one; then per clip u32 kind (0: loops at
    its own speed, 1: a frame for each of 012's, 2: the same, looping), u32 frames, u32 scripts and those of 012 it is for, and per frame and posed bone its place seen from its
    parent (without one: from the fighter's own place): f32 quaternion xyzw, f32 translation (without a parent, but for kind 0: what it is off 012's).
    No turn at all (0 0 0 0): the bone stays where 012 has it, whatever its parent does.
    shown: the weapon parts (bone numbers) in his hands then, which 012 hides: "SHOW", u32 count, u16 numbers.
    pivots: where each posed bone is in the model at rest, if the places are the bones' own and not their matrices' (creature.py): "PIVO", f32 places.
    stance: 012's own (numbers of the limbs, the hips first; their places in each frame): "STND", u32 limbs, u32 frames, u16 numbers, f32 places from the hips"""
    out = b'NTPO' + struct.pack('<4I', 2, bones, len(posed), len(clips)) + np.asarray(parents, '<i2').tobytes() + np.asarray(posed, '<u2').tobytes()
    out += b'\0' * (-len(out) % 4)
    for scripts, kind, q in clips:
        out += struct.pack('<3I%dI' % len(scripts), kind, len(q), len(scripts), *scripts) + np.asarray(q, '<f4').tobytes()
    if shown:
        out += b'SHOW' + struct.pack('<I%dH' % len(shown), len(shown), *shown)
        out += b'\0' * (-len(out) % 4)
    if pivots is not None:
        out += b'PIVO' + np.asarray(pivots, '<f4').tobytes()
    if stance:
        numbers, at = stance
        out += b'STND' + struct.pack('<2I', len(numbers), len(at)) + np.asarray(numbers, '<u2').tobytes()
        out += b'\0' * (-len(out) % 4) + np.asarray(at, '<f4').tobytes()
    return out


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


def free(names):
    """the weapon parts that fly about him (Kuja's orbs, with a bone m_wepN_c each): 012 has its glows where it has the orbs, so they must not go along with NT's body"""
    fly = {m.group(1) for m in (re.fullmatch(r'm_(wep\d+)_c', x) for x in names) if m}
    return [i for i, x in enumerate(names) if re.sub(r'^m_|_c$', '', x) in fly]


def places(r, clip, state):
    """an NT motion on r's body: every bone's place seen from its parent, and the limbs from the hips. state: empty at first, then keeps `posed`"""
    from . import motion, scenes
    ch = r.ch
    r._cape = r._braid = r._dress = lambda *a, **k: None                   # the cloth stays the game's
    m = r.body('POSE', [clip], [clip.frames], 0, ch.motions[0])
    still = free([b.name for b in ch.bones])
    posed = state.setdefault('posed', sorted({*still} | {b.bone for b in m.bindings if b.bone not in r.springs and ch.bones[b.bone].name not in LOOSE
                                      and not PARTS.fullmatch(ch.bones[b.bone].name)}))
    W = motion.poses(ch, m, np.arange(clip.frames, dtype=float))
    L = np.stack([np.linalg.pinv(W[:, p]) @ W[:, b] if (p := ch.bones[b].parent) >= 0 else W[:, b] for b in posed], 1)
    q = np.concatenate([np.stack([turns(L[:, i]) for i in range(len(posed))], 1), L[..., :3, 3]], -1)
    q[:, np.isin(posed, still)] = 0
    return q, limbs(r, W)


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


def pace(n, m):
    """the frame of a motion of m frames (30 a second) for each of 012's n: at its own speed first, then so that both end together"""
    x = np.arange(n, dtype=float)
    return np.clip(x + (m - n) * (x / max(n - 1, 1)) ** 2, 0, m - 1)


def looped(own, at, n, rate):
    """the frame of the loop `at` (limbs, a row a frame, `rate` a second) for each of 012's n (its last is its first again), begun where the limbs are nearest;
    as many whole rounds as come nearest to its own speed"""
    m = len(at) - 1
    x = np.arange(n) * m * max(1, round((n - 1) / 30 * rate / m)) / max(n - 1, 1)
    row = lambda k: np.round((x + k) % m).astype(int)
    k = min(range(m), key=lambda k: np.linalg.norm(own - at[row(k)], axis=1).mean())
    return (x + k) % m


def between(q, at):
    """poses (frames, bones, quaternion + place) at broken frames"""
    a = np.floor(at).astype(int)
    b, t = np.minimum(a + 1, len(q) - 1), (at - a)[:, None, None]
    p, r = q[a], q[b].copy()
    r[..., :4] *= np.where((p[..., :4] * r[..., :4]).sum(-1, keepdims=True) < 0, -1, 1)
    out = p * (1 - t) + r * t
    out[..., :4] /= np.maximum(np.linalg.norm(out[..., :4], axis=-1, keepdims=True), 1e-9)
    return out


def off_own(new, W, posed, parents, hip, air):
    """`new` (places(), one for each of 012's frames W): the bones without a parent as what they are off 012's; in the air the hips where 012 has them"""
    for i, b in enumerate(posed):
        if parents[b] < 0:
            new[:, i, 4:] = 0 if air else new[:, i, 4:] - W[:, b, :3, 3]
    p = parents[hip]
    if air and p >= 0:
        assert parents[p] < 0 and p in posed, 'the hips hang on a bone that hangs on another'
        q = new[:, posed.index(p), :4]
        q = q / np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-9)
        v, u = W[:, hip, :3, 3] - W[:, p, :3, 3], -q[:, :3]          # (turned back by the new pose of what they hang on)
        c = 2 * np.cross(u, v)
        new[:, posed.index(hip), 4:] = v + q[:, 3:] * c + np.cross(u, c)


def pieces(parts, n):
    """ATTACKS' pieces at each of n frames of 012's (2 ticks) -> [(piece, its frame, how much of it is drawn, the rest: the last frame of the piece before)]"""
    out, begun, k = [], 0, 0
    for t in range(0, 2 * n, 2):
        while k + 1 < len(parts) and t >= begun + parts[k][3]:
            begun, k = begun + parts[k][3], k + 1
        _, a, b, ticks = parts[k]
        out.append((k, a + (b - a) * min((t - begun) / ticks, 1), min((t - begun) / BLEND, 1) if k else 1))
    return out


def attack(r, clips, parts, n, state):
    """the poses (places()) of ATTACKS' pieces for 012's n frames"""
    q = [places(r, clips[name], state)[0] for name, *_ in parts]
    out = []
    for k, at, much in pieces(parts, n):
        now = between(q[k], np.array([at]))
        if much < 1:
            now = between(np.concatenate([between(q[k - 1], np.array([float(parts[k - 1][2])])), now]), np.array([much]))
        out.append(now[0])
    return np.stack(out)


def moves(r, clips, scripts, state, log):
    """NT's ways of getting about, frame by frame for 012's -> [(scripts, kind, poses)]. In the air his hips stay where 012 has them: that is where he is hit"""
    from . import motion
    ch, out = r.ch, []
    for name, parts in ATTACKS.get(r.recipe['mod']['code'], {}).items():
        number, m = next((i, m) for i, m in enumerate(ch.motions) if m.name.strip('_') == name)
        n = int(m.frame_end) + 1
        new = attack(r, clips, parts, n, state)
        off_own(new, motion.poses(ch, m, np.arange(n, dtype=float)), state['posed'], [b.parent for b in ch.bones], r.names['hip'], True)
        out.append((scripts[number], 1, new))
        log('  %s: NT %s' % (name, ', '.join(p[0] for p in parts)))
    for number, m in enumerate(ch.motions):
        want, loop, air = MOVES.get(m.name.strip('_'), (None, 0, 0))
        n = int(m.frame_end) + 1
        if m.name.strip('_') in OWN.get(r.recipe['mod']['code'], ()) or want not in clips or number not in scripts or m.frame_start or n < 2:
            continue
        c = clips[want]
        q, at = places(r, c, state)
        W = motion.poses(ch, m, np.arange(n, dtype=float))
        own = limbs(r, W)
        k = looped(own, at, n, c.rate) if loop else pace(n, (c.frames - 1) * 30 / c.rate + 1) * c.rate / 30
        new = between(q, np.clip(k, 0, c.frames - 1))
        if loop:
            new[-1] = new[0]
        off_own(new, W, state['posed'], [b.parent for b in ch.bones], r.names['hip'], air)
        out.append((scripts[number], 2 if loop else 1, new))
        log('  %s: NT %s, %d frames for %d, %.0f cm apart' % (m.name.strip('_'), want, c.frames, n, 100 * np.linalg.norm(own - at[np.round(k).astype(int).clip(0, len(at) - 1)], axis=1).mean() / np.sqrt(own.shape[1] / 3)))
    return out


def bake(nt, disc, recipe, path, log=print):
    """NT's idle (where 012 has another stance) and MOVES for the built model `path` -> bytes"""
    from . import g2a, motion, scenes
    code, name = recipe['mod']['code'], os.path.basename(path)[:-4]
    r = retarget(nt, disc, recipe, path)
    ch = r.ch
    who = re.match(r'character/p_([a-z]+\d+)_', recipe['package']).group(1)
    who = PACKS.get(who, who)
    pack = nt.read('character/p_%s/p_%s_mot_00.gapk' % (who, who))
    clips, state = dict(zip(clip_names(pack), (a for _, a in g2a.gapk(pack)))), {}
    stand, by = clips['000A'], scenes.script_motions(bytes(disc.read('obj/p_%s.objx' % code)))
    q, at = places(r, stand, state)
    idle = ch.motions[by[IDLE[0]]]
    scripts = {}
    for s, m in by.items():
        scripts.setdefault(m, []).append(s)
    own = limbs(r, motion.poses(ch, idle, np.arange(int(idle.frame_end) + 1, dtype=float)))
    off = apart(own, at)
    shown = [r.names[x] for x in recipe.get('idle_shows', ()) if x in r.names]
    log('%s: NT idle, %d frames, limbs %.0f cm apart from 012%s' % (name, len(q), 100 * off, '' if off > SAME or shown else ': the same stance, left out'))
    ways = moves(r, clips, scripts, state, log)
    bones = len(ch.bones), [b.parent for b in ch.bones], state['posed']
    if off <= SAME and not shown:
        return table(*bones, ways) if ways else None
    n = max(2, round((len(q) - 1) * 30 / stand.rate) + 1)        # (the runtime counts 30 a second)
    loop = [(IDLE, 0, q[np.round(np.linspace(0, len(q) - 1, n)).astype(int)])]
    return table(*bones, loop + ways,
                 ([r.names[x] for x in ('hip', *LIMBS) if x in r.names], own), shown)


def write(nt, disc, recipe, folder, bake=bake, kind='.poses', jobs=1):
    """a file next to each built model of the mod `folder` -> their names. jobs: models side by side"""
    from . import side
    obj, done = os.path.join(folder, 'install', 'obj'), []
    models = [f for f in sorted(os.listdir(obj)) if re.fullmatch(r'p_%s_\dp\.gmo' % recipe['mod']['code'], f)]
    for f, data in zip(models, side.each(bake, [(nt, disc, recipe, os.path.join(obj, f)) for f in models], jobs)):
        path = os.path.join(obj, f[:-4] + kind)
        if os.path.exists(path):
            os.remove(path)          # (one of another build; sets of mods share files by hard links)
        if data:
            with open(path, 'wb') as o:
                o.write(data)
            done.append(f[:-4] + kind)
            print('%s: %d KB' % (done[-1], len(data) >> 10))
    return done


def main(nt_dir, disc_dir, folder, write=write):
    import charmod
    from . import build
    recipe = next(r for r in build.RECIPES.values() if r['mod']['folder'] == os.path.basename(os.path.normpath(folder)))
    write(build.NTArchive(nt_dir), charmod.Disc(disc_dir), recipe, folder)


if __name__ == '__main__':
    main(*sys.argv[1:4])
