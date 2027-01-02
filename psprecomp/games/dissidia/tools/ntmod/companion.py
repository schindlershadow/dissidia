"""Angelo, Rinoa's dog: NT's item as an object of 012's battles on a skeleton and motions of her own (docs/spawned-objects.md).
python3 -m ntmod.companion NT_FOLDER DISC PACKAGE_FOLDER

Each of NT's clips is a motion, a script (FIRST + its number) and a `wpnp` row of the same order. runtime/nt_companion.cpp plays them: a row stays until its
time is up, whatever its owner does meanwhile, and the row NEXT names follows. She strikes herself, with hit windows of her own timelines (STRIKES) and Rinoa's hit
records, as Yuna's aeons do: what hits is where the dog is seen. She has no effects of her own.
Bytes of her rows 012 uses for Gilgamesh alone: +0xC s16 how many rows on the next one is (0 none), +0xE s16 its time in ticks (0: until the motion ends), +0x10 s16 bits of
nt_companion.cpp (R_HOW), +0x12 s16 how she flies (FLIES): turn, steepest, until how near, aim."""
import copy
import os
import struct
import sys

import numpy as np

ITEM, CLIPS = 'item/w_eht110_02.gmpk', 'item/w_eht110_02/w_eht110_02_mot_00.gapk'
OBJECT, LIKE = 'w_rin201', 'w_ten111'                       # LIKE: 012's file she is written into, Yuna's Valefor. The game loads a W_ file with the fighter whose code has the same first five letters (p_RIN20x)
SIZE = 0.0097                                               # cm -> m, as Rinoa's weapons
FIRST = 10000                                               # script of her first clip
GLINT, SHADE, EYES = 5, 6, 0                                # the clear dome over her eyes, the shadow of the lids on them, the eyes: three times the same surface
FUR = 7, 8, 9
SINK = {'620': 0.044, '650': 0.044, '730': 0.066, '731': 0.066, '800': 0.064}            # NT's clips stand so far above the floor (m)
WAIT = '620C'
LOOPS = WAIT, '650F'
NEXT = {'620A': '620B', '620B': WAIT, '620E': '620F', '650B': '650D', '650D': '650E', '650E': WAIT, '750B': '750C', '751B': '751C'}
START = 4                                                   # ticks until she is where she was called
LIFE = {'620E': 53, '620F': 30, '650B': START + 40, '750B': START + 58, '751B': START + 58}      # ticks, NT's projectiles 8411, 8412, 8419, 8427
FROM_WAIT = '620D', '620E'
# {clip: ([(from tick, m a tick)], turn to the foe (1/100 degree a tick), steepest (degrees), no turn nearer than (0.1 m), aims so high over the foe's feet (0.1 m))}, NT's values. 8411 gets faster: 0.1, 0.018 a tick more, at most 0.5
FLIES = {'620E': ([(0, .15), (6, .26), (12, .37), (18, .5)], 150, 90, 70, 0), '650B': ([(START, .7)], 0, 30, 0, 10), **dict.fromkeys(('750B', '751B'), ([(START, .5)], 50, 10, 50, 10))}
# {clip: [(from, to, NT's hit, radius, height over her place)]}, m: 8411, 8419, 8427 (each ends with its first hit: the next row begins), then 8428 and 8429 round the place
STRIKES = {'620E': [(0, 53, 8306, 1., 0.)], '650B': [(START, 44, 8311, 1., 0.)], **dict.fromkeys(('750B', '751B'), [(START, 62, 8312, 1., 0.)]),
           **dict.fromkeys(('750C', '751C'), [(0, 40, 8312, 1.5, -1.), (40, 58, 8313, 1.5, 0.)])}
INTRO, SCENE = 'INTRO', ('10100', '30100')                    # her part in Rinoa's intro and NT's two halves of it (fighters.py scene_events)
HELD = INTRO, '650A', '730A', '730B', '730C', '730D', '730E', '730G', '731A', '731B', '731C', '731D', '731E', '731G'      # NT draws her on Rinoa (0x0330), she goes where Rinoa goes
IN_THE_AIR = *FLIES, *HELD                                  # everywhere else she falls to the floor
PLACE = {'620A': (0, 0, 3), '650A': (0, .86, .11), '650B': (0, 1.8, 2), '750B': (0, 1.25, 1.75), '751B': (0, 1.25, 1.75)}      # m from Rinoa: where NT's projectile starts
OWNER, FLOOR, ROOT = 0x4000, 1, 2                           # where a called dog appears: the owner's place in the world; who is held: the same place by a bone that never moves (another number: she is still there when the thrown one comes), or at the hips
AT_HIPS = '730E', '731E'                                    # NT's bone 58, which she hangs on, goes with Rinoa's hips here and stays over the floor in the other clips
SHOT = {8407: '620A', 8419: '650B', 8427: '750B'}            # NT's projectile that is the dog: the clip she begins
OVER = 8414                                                 # the one that ends her wait
WAITING = 8410                                              # the wait; Rinoa's 0x0140 ends it and the rush follows
HERS = 8419, 8427, 8477                                     # the projectiles the dog strikes instead of (8477 looks for a wall for 8419)
GO = 'go'                                                   # the row behind those of the clips: the waiting dog goes, no other comes
NUMBER = ['620A', '620B', '620C', '620D', '620E', '620F', '650A', '650B', '650C', '650D', '650E', '650F', '650G', '650H', '650I', '730A', '730B', '730C', '730D', '730E',
          '731A', '731B', '731C', '731D', '731E', '750A', '750B', '750C', '751A', '751B', '751C', '800A', '730G', '731G',                     # as NT's file has them
          INTRO]
ROW = struct.Struct('<I2BHHHhhh4h')


def item(nt):
    """-> (g1m.Model, its pictures {number: RGBA})"""
    from . import g1m, g1t
    from .build import gmpk_split
    pack = gmpk_split(nt.read(ITEM))
    sheet, = (b for k, b in pack if k == 'g1t')
    model = g1m.Model(next(b for k, b in pack if k == 'g1m'))
    return model, {n: g1t.decode(sheet, n) for n in {t['id'] for s in model.submeshes for t in s.textures if t['kind'] == 1}}


def clips(nt):
    """-> [(name, g2a.Anim)], 60 frames a second"""
    from . import g2a, poses
    data = nt.read(CLIPS)
    return list(zip(poses.clip_names(data), (a for _, a in g2a.gapk(data))))


def intro(nt):
    """her clips in Rinoa's intro, one a shot, 30 frames a second"""
    from . import scenes
    return [c for e in SCENE for c in scenes.pack(nt.read('rtm/p_eht110_%s/Event_p_eht110_%s_Motion.motpack' % (e, e))) if len(c.bones) == 76]


def scene_size(nt, recipe, body):
    """cm -> m in the scenes of a fighter with this body (scenes.Retarget.k): as high as his hips are on 012's skeleton"""
    from . import g1m, motion
    from .body import Character
    from .build import gmpk_split
    sk = g1m.Skeleton.from_g1m([b for t, b in gmpk_split(nt.read(recipe['package'])) if t == 'g1m'][recipe['g1m']['skeleton']])
    ch = Character.load(body)
    high = np.linalg.inv(motion.bind_rest(ch))[next(i for i, b in enumerate(ch.bones) if b.name == 'hip')][1, 3]
    return high / next(b for b in sk.bones if recipe['renames'].get(b.name) == 'Hips').matrix()[1, 3]


def names(model):
    return ['root'] + ['angelo_%02d' % i for i in range(1, len(model.skeleton.bones))]


def colour(sub):
    return next(t['id'] for t in sub.textures if t['kind'] == 1)


def shaded(eye, shade, here, there):
    """an eye's picture with the shadow of the lids in it. here, there: where the same points lie in the one and in the other"""
    from scipy.ndimage import map_coordinates
    one = lambda v: np.concatenate([v, np.ones(v.shape[:-1] + (1,))], -1)
    to = np.linalg.lstsq(one(here), there, rcond=None)[0]
    if np.abs(one(here) @ to - there).max() > 0.01:
        raise ValueError('the shadow does not lie on the eye')
    h, w = eye.shape[:2]
    u, v = np.meshgrid((np.arange(w) + .5) / w, (np.arange(h) + .5) / h)
    uv = one(np.stack([u, v], -1)) @ to
    at = uv[..., 1] * shade.shape[0] - .5, uv[..., 0] * shade.shape[1] - .5
    r, g, b, k = (map_coordinates(shade[..., i].astype(float), at, order=1, mode='nearest')[..., None] for i in range(4))
    out = eye[..., :3] * (1 - k / 255) + np.concatenate([r, g, b], -1) * k / 255
    return np.dstack([np.clip(out, 0, 255).astype(np.uint8), np.full((h, w), 255, np.uint8)])


def surface(model, pictures):
    """-> mesh.Mesh in 012's space (m, Y up)"""
    from .mesh import Mesh
    who, parts = names(model), []
    subs = {s.index: s for s in model.submeshes if s.lod == 0 and len(s.triangles)}
    left = subs[EYES].positions[:, 0] > 0                    # the shadow lies mirrored on the other eye: a picture for each
    for i, tri, picture in [(EYES, subs[EYES].triangles[left[subs[EYES].triangles].all(1) == side],
                             shaded(pictures[colour(subs[EYES])], pictures[colour(subs[SHADE])], subs[EYES].uvs[left == side], subs[SHADE].uvs[left == side])) for side in (True, False)] \
            + [(i, s.triangles, pictures[colour(s)]) for i, s in subs.items() if i not in (EYES, GLINT, SHADE)]:
        sub = subs[i]
        uv = sub.uvs[tri].astype(np.float64)
        uv[..., 1] = 1.0 - uv[..., 1]
        weights = [{} for _ in sub.positions]
        for w, js, ws in zip(weights, sub.joints, sub.weights):
            for j, x in zip(js, ws):
                if x > 0:
                    w[who[int(j)]] = w.get(who[int(j)], 0.0) + float(x)
        m = Mesh(sub.positions * SIZE, tri, uv, None, weights, None, [picture], [True])
        if i in FUR:                                         # the locks are single cards
            m.double_sided(np.ones(len(m), bool), skip=m.has_back())
        parts.append(m)
    return Mesh.join(parts)


def skeleton(ch, model):
    """012's object `ch` gets NT's bones in both lists of its file"""
    from dfx.chunks import BONE, Chunk
    from dfx.encode import set_cmd
    from dfx.gmo import make_ref
    who = names(model)
    for m in {id(m): m for m in (ch.anim_model, ch.mesh_model)}.values():
        old = {b.name: b for b in m.find(BONE)}
        new = []
        for name, b in zip(who, model.skeleton.bones):
            c = copy.deepcopy(old['root'])
            c.name, c.children = name, []
            if b.parent >= 0:
                c.children.append(Chunk(0x8041, payload=struct.pack('<I', make_ref(BONE, b.parent))))
            c.children += [Chunk(0x8048, payload=struct.pack('<3f', *(np.asarray(b.pos) * SIZE))), Chunk(0x804B, payload=struct.pack('<4f', *b.rot))]
            new.append(c)
        drawn, way = old[LIKE], old['trans_include']
        drawn.name = OBJECT
        drawn.children = [c for c in drawn.children if c.type not in (0x8041, 0x8044, 0x8045, 0x8048, 0x804B, 0x804D)]      # (44, 45: the bones of the old mesh)
        set_cmd(drawn, 0x8041, struct.pack('<I', make_ref(BONE, 0)))
        at = next(i for i, c in enumerate(m.children) if c.type == BONE)
        m.children = m.children[:at] + new + [drawn, way] + [c for c in m.children[at:] if c.type != BONE]


def motions(model, moves, size=SIZE):
    """NT's clips as 012's motions: the same pace, at 30 frames a second. size: cm -> m in the intro, whose clips are the shots of one motion"""
    from dfx.chunks import Chunk
    from dfx.motion_encode import build_motion
    from . import g1m, g2a, scenes
    out, bones = [], model.skeleton.bones
    still = lambda v, n: np.tile(np.asarray(v, float), (n, 1))
    def sampled(clip, b):
        n, k = clip.frames, int(b.name[5:])
        own = clip.bones.get(k, {})
        return (scenes._values(clip, k, 'pos', range(n)) if 'pos' in own else still(b.pos, n),
                np.array([g2a._axis_angle_quat(v) for v in scenes._values(clip, k, 'rot', range(n))]) if 'rot' in own else still(b.rot, n))
    for name, clip in moves:
        shots, tracks = clip if name == INTRO else [clip], {}
        cuts = np.cumsum([c.frames for c in shots])[:-1]
        n, times = sum(c.frames for c in shots), np.arange(sum(c.frames for c in shots)) / (1.0 if name == INTRO else 2.0)
        keep = np.sort(np.r_[np.arange(n), cuts - 1])        # a shot's last pose stays until the next one begins
        times = times[keep]
        times[np.nonzero(np.diff(keep) == 0)[0] + 1] += 0.98
        n = len(keep)
        for i, b in enumerate(bones):
            at, turn = (np.concatenate(x)[keep] for x in zip(*(sampled(c, b) for c in shots)))
            at = at * SIZE - (i == 0) * np.array([0, SINK.get(name[:3], 0), 0])
            tracks[i] = at, turn, np.full((n, 3), size / SIZE if name == INTRO and i == 0 else 1.0)
        for i in len(bones), len(bones) + 1:                 # what draws her, and her way through the world: none of NT's clips has one
            tracks[i] = still([0, 0, 0], n), still([0, 0, 0, 1], n), np.ones((n, 3))
        m = build_motion('_' + name, times, tracks, extra=[Chunk(0x80B4, payload=struct.pack('<I', name in LOOPS))], header=b'')
        out.append(scenes.fine(m) or m)
    return out


def model(nt, disc, size=SIZE):
    """-> (the .gmo, her pictures). size: motions()"""
    from dfx.retarget import with_motions
    from .body import Character, write_parts
    nts, pictures = item(nt)
    ch = Character.load(bytes(disc.read('obj/%s.gmo' % LIKE)))
    skeleton(ch, nts)
    ch = Character.load(ch.gmo.to_bytes())
    data = with_motions(ch, motions(nts, [*clips(nt), (INTRO, intro(nt))], size))
    mesh = surface(nts, pictures)
    mesh.slot_names = {i: 'soft' for i in range(len(mesh.images))}
    return write_parts(data, {0: mesh}, OBJECT), mesh.images


def timeline(number, name, more, hits):
    """what she does by herself in a clip: turns to the foe, goes for him (nt_companion.cpp, aim_hook, steers), strikes. more: {'ranged': [..], 'keyed': [..]}. hits: {NT's: 012's number}"""
    from charmod_objx import ev_encode
    f = lambda v: {'f': float(v)}
    t = {'motion': number, 'ranged': list(more.get('ranged', [])), 'keyed': list(more.get('keyed', []))}
    if name in FLIES:
        speeds = FLIES[name][0]
        t['ranged'] += [{'start': 0, 'end': speeds[0][0] + 2, 'op': '0x0402', 'args': [180, 0, 1, 0]}, {'start': 0, 'end': 65535, 'op': '0x000A', 'args': []},
                        *[{'start': at, 'end': end, 'op': '0x0548', 'args': [f(0), f(0), f(v), 0, 0]} for (at, v), end in zip(speeds, [x for x, _ in speeds[1:]] + [LIFE[name]])]]
    t['ranged'] += [{'start': start, 'end': end, 'op': '0x0200', 'args': [hits[h], GROUP + i]} for i, (clip, start, end, h, *_) in enumerate(strikes()) if clip == name and h in hits]
    return ev_encode(t)


GROUP = 1                                                   # number of her first hit volume


def strikes():
    return [(name, *x) for name, rows in STRIKES.items() for x in rows]


def scripts(moves, like, more):
    """her .objx: script -> motion, the timelines, the hits and their volumes. like: 012's. more: {'events': {clip: see timeline}, 'parts': [(type, tag, bytes)], 'hits': {NT's hit: Rinoa's record}}"""
    import charmod_objx as co
    extra, parts = co.arc_read(like)
    head = struct.unpack_from('<I', next(d for t, _, d in parts if t == 8))[0]
    records = more.get('hits', {})
    hits = {n: int(r['id'], 16) for n, r in records.items()}
    lines = [timeline(i, name, more.get('events', {}).get(name, {}), hits) for i, (name, _) in enumerate(moves)]
    at = np.cumsum([8 + 4 * len(lines)] + [len(x) for x in lines])[:-1]
    tag = OBJECT[:4].encode()
    balls = b''.join(struct.pack('<IBBH6f', GROUP + i, 4, 3, 0x4000, 0, y, 0, 0, r, r) for i, (*_, r, y) in enumerate(strikes()))
    out = [(7, tag, struct.pack('<2I', 2, len(lines)) + b''.join(struct.pack('<2HI', FIRST + i, i, 0) for i in range(len(lines)))),
           (8, tag, struct.pack('<2I', head, len(lines)) + struct.pack('<%dI' % len(lines), *at) + b''.join(lines)),
           (5, tag, struct.pack('<4I', 1, 0, len(balls) // 32, 0) + balls)]
    if records:
        out.append((1, b'atkp', co.atkp_build({'header': 12, 'hits': sorted(records.values(), key=lambda r: int(r['id'], 16)), 'tail': ''})))
    return co.arc_write(extra, out + list(more.get('parts', [])))


class Calls:
    """What Rinoa's moves do with the dog (nt_fighter.build_moves), from NT's timelines: made before the projectiles that only count her wait are taken out of them"""

    def __init__(self, m, disc):
        import ability_add
        self.first = len(ability_add.Main(bytes(disc.read('general_archive/main/main.bin'))).wpnp)      # write() checks it
        self.rows = range(self.first, self.first + len(NUMBER) + 1)
        self.of = {k: self._of(t) for k, t in m.timelines.items()}
        self.back = {k: [e['frame'] for e in t['keyed'] if e['op'] == '0x012B' and e['args'] == [6]] for k, t in m.timelines.items()}      # NT takes her from Rinoa

    @staticmethod
    def _of(t):
        """an NT timeline -> [(tick, her clip or GO)]"""
        out = []
        for e in t['keyed']:
            a = e['args']
            name = SHOT.get(a[0]) if e['op'] == '0x020F' else NUMBER[a[1]] if e['op'] == '0x0330' and a[0] == 6 else '620E' if e['op'] == '0x0140' and a[0] == WAITING else None
            out += [(e['frame'], name)] * (name is not None) + [(e['frame'], GO)] * (e['op'] == '0x020F' and a[0] == OVER)
        return sorted(x for x in out if x[1] != GO or not any(y[0] == x[0] and y[1] != GO for y in out))      # (who is called sends the other away)

    def hits(self, clips):
        """NT's hits she strikes with in these clips of Rinoa's"""
        out = []
        for name in [name for k in clips for _, name in self.of.get(k, ())]:
            while name:
                out += [x[2] for x in STRIKES.get(name, ())]
                name = NEXT.get(name)
        return list(dict.fromkeys(out))

    def add(self, t, k, hits, chased):
        """our timeline t of Rinoa's clip k calls her. hits: {NT's: 012's}, chased: those of 012's that start a chase"""
        from .moves import CHASE_AFTER
        for tick, name in self.of.get(k, ()):
            t['ranged'].append(summon(self.rows, name, tick, min([x for x in [*self.back[k], *(x for x, _ in self.of[k])] if x > tick], default=65535)))
            t['ranged'] += [{'start': tick + CHASE_AFTER, 'end': 65535, 'op': '0x0120', 'args': [hits[x[2]]]} for x in STRIKES.get(name, ()) if hits[x[2]] in chased]

    def token(self, rush):
        """roster.txt's companion=. rush: her two actions of the Angelo Rush, floor and air"""
        if rush[1] != rush[0] + 1:
            raise ValueError('the rush in the air must follow the one on the floor')
        return 'companion=%d,20,%d' % (self.rows[NUMBER.index(WAIT)], rush[0])


def records(mod, code):
    """{NT's hit: its record} of the finished moveset in the mod folder"""
    import json
    with open(os.path.join(mod, 'moveset', 'p_' + code, 'hits.json')) as f:
        return {int(h['name'][3:]): h for h in json.load(f)['hits'] if h['name'].startswith('NT_') and int(h['name'][3:]) in {x[3] for x in strikes()}}


def summon(rows, name, tick=0, until=65535):
    """the event of Rinoa's timeline that lets Angelo begin a clip. rows: what write() gave, until: when who is held goes"""
    f, held, tick, until = lambda v: {'f': float(v)}, name in HELD, tick + tick % 2, min(until + until % 2, 65535)      # (the game steps by two ticks and calls nobody on an odd one)
    return {'start': tick, 'end': until if held else tick + 2, 'op': '0x0C65',
            'args': [ROOT if name in AT_HIPS else FLOOR if held else OWNER, rows[NUMBER.index(name) if name != GO else len(NUMBER)], 0, int(not held), 0, 0, *map(f, PLACE.get(name, (0, 0, 0))), 0, 0, 0xFFFFFFFF]}


def write(nt, disc, package, recipe, log=print):
    """Angelo in a built package: her files, her record and rows in abilities.add -> the numbers of her rows, in the order of NUMBER, and the one of GO.
    recipe['companion']: see scripts(), `first`, the row number Calls took, and scene_size(); may be missing"""
    import ability_add
    from .mouth import write_face
    from .summon import write_pictures
    install = os.path.join(package, 'install')
    base = ability_add.Main(bytes(disc.read('general_archive/main/main.bin')))
    path = os.path.join(install, ability_add.NAME)
    lines = open(path).read().splitlines() if os.path.exists(path) else ['abilities.add 1']
    words = [x.split() for x in lines]
    char = next((int(x[1]) for x in words if x[:1] == ['built-charid']), 28)
    first = len(base.wpnp) + sum(x[:1] == ['wpnp'] for x in words)
    if first != recipe.get('companion', {}).get('first', first):
        raise ValueError('her first row is %d, her moves call %d' % (first, recipe['companion']['first']))
    gmo, pictures = model(nt, disc, recipe.get('companion', {}).get('scene_size', SIZE))
    os.makedirs(os.path.join(install, 'obj'), exist_ok=True)
    path = os.path.join(install, 'obj', OBJECT)
    with open(path + '.gmo', 'wb') as f:
        f.write(gmo)
    with open(path + '.objx', 'wb') as f:
        f.write(scripts([*clips(nt), (INTRO, None)], bytes(disc.read('obj/%s.objx' % LIKE)), recipe.get('companion', {})))
    with open(path + '.face', 'wb') as f:
        f.write(write_face(path + '.gmo'))
    write_pictures(gmo, 0, pictures, os.path.join(install, 'textures'))
    number = max([struct.unpack_from('<H', r)[0] for r in base.obj] + [int(x[2]) for x in words if x[:2] == ['obj', 'add']]) + 1
    record = bytearray(next(r for r in base.obj if r[0x34:].split(b'\0')[0] == LIKE.encode()))
    record[2:4] = struct.pack('<H', number)                  # (the key of Valefor's own adjustments)
    record[0x24:] = OBJECT.upper().encode().ljust(16, b'\0') + OBJECT.encode().ljust(len(record) - 0x34, b'\0')
    records = []
    for i, kind in enumerate((0, 1, 8, 9)):                  # a fighter's, a manikin's, an assist's, a manikin assist's: only the kind of her owner is loaded
        record[:2], record[8] = struct.pack('<H', number + i), kind
        records.append('obj add %d %s' % (number + i, record.hex()))
    old = next(r for r in base.wpnp if struct.unpack_from('<H', r, 6)[0] == 0x100)
    new = []
    for i, name in enumerate([*NUMBER, GO]):
        r = bytearray(old)
        how = (name in FROM_WAIT) + 2 * (name in IN_THE_AIR) + 4 * (name in FLIES) + 8 * (name in HELD) + 16 * (name == GO)
        ROW.pack_into(r, 0, first + i, char, 0, 0x100 if name in HELD else 0x120, number, 0, NUMBER.index(NEXT[name]) - i if name in NEXT else 0, LIFE.get(name, 0), how,      # 0x100 her own attacker, 0x20 stays until let go
                      *FLIES.get(name, (0,) * 5)[1:])
        struct.pack_into('<h', r, 0x1C, FIRST + i if name != GO else 0)
        struct.pack_into('<3H', r, 0x2A, number + 1, number + 2, number + 3)
        r[0x30:0x38] = b'\xff' * 8
        new.append('wpnp %d %s' % (first + i, r.hex()))
    at = max((i + 1 for i, x in enumerate(words) if x[:2] == ['obj', 'add']), default=len(lines))
    with open(os.path.join(install, ability_add.NAME), 'w') as f:
        f.write('\n'.join(lines[:at] + records + new + lines[at:]) + '\n')
    log('%s: %.1f MB, object %d of fighter %d, rows %d to %d, she waits in %d' % (OBJECT, len(gmo) / 1e6, number, char, first, first + len(new) - 1, first + NUMBER.index(WAIT)))
    return list(range(first, first + len(new)))


if __name__ == '__main__':
    sys.path[:0] = [os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')]
    import charmod
    from .archive import NTArchive
    write(NTArchive(sys.argv[1]), charmod.Disc(sys.argv[2]), sys.argv[3], {})
