"""Noctis's EX Burst "Armiger Unleashed" (docs/nt-moves.md "EX Burst"): NT has no bursts, so this one is staged here, with NT's motions, weapons and the 13 royal arms of his
light effects. It goes over a fighter that has his moves and lights but not yet his assist and own sound banks (nt_fighter.py): the motions into his models, their events, texts and effects into his moveset. The timed press is runtime/nt_burst.cpp.

    python3 -m ntmod.burst NT_FOLDER DISC MODS_SRC/NAME PACKAGE [--fast]         (--fast: only the first costume)

The foe floats at the origin, y up, metres; motions have 30 frames a second, events and effects 60 ticks. Each beat is one script with its own motion, camera and effects:
8000 the call, 8101 the arms stand round the foe, then for each weapon a pair: the prompt (a ring of light closes on him) and the strike, 8500 / 8501 the end after all four / fewer (`legacy`)."""
import json
import os
import shutil
import struct
import sys

import numpy as np

from . import effect_maker as fx
from .effect_maker import Piece

ROUNDS, FIRST, LAST = 4, 44, 56                                    # the presses, the ticks of a prompt in which one counts (as Squall's burst has them: 12)
PIECES = 100
TOKEN = 'ringburst=%d,%d,%d' % (ROUNDS, FIRST, LAST)
CALL, CAGE, PROMPT, STRIKE, PERFECT, NORMAL = 8000, 8101, 8102, 8103, 8500, 8501
OLD = {8000: 71, 8101: 72, 8102: 73, 8103: 74, 8104: 75, 8105: 76, 8106: 77, 8500: 78}      # the motions of Bartz's burst, used again
LEAVE = 79                                                                                # its motion back in the arena (script 8600)
NAME, FINISH, HELP = 'Armiger Unleashed', 'Legacy of the Lucii', 'Press \u25b3 when the ring closes!'
EX_MODE = 'Armiger!'                                                 # text 10, shown when EX Mode starts
ARMS, ARM_TRIANGLES = range(111, 136, 2), 1100                     # NT's meshes in e_fit100.gepk, how many triangles each keeps
WEAPONS = {'sword': ('r_wep6', 'wep7'), 'great': ('r_wep', 'wep0'), 'lance': ('r_wep1', 'wep1'), 'dagger': ('r_wep5', 'wep5'), 'dagger_l': ('l_wep4', 'wep14')}
HIT = 0x7F00                                                       # its hits' first number
BLUE, PALE, GOLD = np.array((.45, .75, 1.)), np.array((.75, .9, 1.)), np.array((1., .86, .55))
AWAY = np.array([0, -60., 0])


def unit(v):
    return np.asarray(v, float) / max(np.linalg.norm(v), 1e-9)


def ease(t, a, b):
    x = np.clip((np.asarray(t, float) - a) / (b - a), 0, 1)
    return x * x * (3 - 2 * x)


def smooth(t, keys):
    """[(time, value)] at the times t, soft at each key"""
    ks, v = [k for k, _ in keys], np.array([np.atleast_1d(x) for _, x in keys], float)
    if len(ks) == 1:
        return np.repeat(v, len(t), 0)
    j = np.clip(np.searchsorted(ks, t, 'right') - 1, 0, len(ks) - 2)
    return np.array([v[i] + (v[i + 1] - v[i]) * ease(x, ks[i], ks[i + 1]) for x, i in zip(t, j)])


def look(eye, at, fov):
    """012's camera bone: it looks along -z, its z is as long as the field of view in degrees"""
    M = np.eye(4)
    z = unit(np.asarray(eye, float) - at)
    x = unit(np.cross((0, 1, 0), z))
    M[:3, 0], M[:3, 1], M[:3, 2], M[:3, 3] = x, np.cross(z, x), z * fov, eye
    return M


def turns(R):
    """matrices (n, 3, 3) as degrees about x, y, z (Rx Ry Rz) that go on from one to the next"""
    from scipy.spatial.transform import Rotation
    e = Rotation.from_matrix(R).as_euler('XYZ', degrees=True)
    for i in range(1, len(e)):
        a, b = e[i], np.array([e[i, 0] + 180, 180 - e[i, 1], e[i, 2] + 180])
        e[i] = min((x - 360 * np.round((x - e[i - 1]) / 360) for x in (a, b)), key=lambda x: np.abs(x - e[i - 1]).sum())
    return e


def down_to(d, spin=0.):
    """the turn of an arm (its point down, broad side to z) whose point shows along d; spin: about itself, radians"""
    from scipy.spatial.transform import Rotation
    y = -unit(d)
    side = np.cross((0, 1, 0), y)
    x = unit(side) if np.linalg.norm(side) > 1e-3 else np.array((1., 0, 0))
    M = np.stack([x, y, np.cross(x, y)], 1)
    return Rotation.from_rotvec(y * spin).as_matrix() @ M


class Stage:
    """the fighter's model with NT's clips on it"""

    def __init__(self, nt, disc, recipe, body):
        from . import g2a, moves, poses
        self.r = poses.retarget(nt, disc, recipe, body)
        self.ch = self.r.ch
        self.N = {b.name: i for i, b in enumerate(self.ch.bones)}
        who = recipe['package'].split('/')[1][:8]
        pack = nt.read('character/%s/%s_mot_00.gapk' % (who, who))
        self.nt = dict(zip(poses.clip_names(pack), (a for _, a in g2a.gapk(pack))))
        self.moves, self.clips, self.like = moves, {}, self.ch.motions[OLD[CALL]]

    def poses(self, clip, frames):
        from . import motion
        if clip not in self.clips:
            c, stand = self.nt[clip], self.nt['000A']
            h = [float(x._value(*x.bones[1]['pos'], 0)[1]) for x in (c, stand)]
            self.clips[clip] = self.moves.motion(self.r, c, self.ch.motions[0], h[1] if h[0] < .3 * h[1] and clip not in ('710A', '890A', '892A') else 0.)
        m = self.clips[clip]
        return motion.poses(self.ch, m, np.clip(frames, 0, m.frame_end))

    def blade(self, weapon):
        """its point and its foot, seen from its bone"""
        turn, _, ends = self.r.weapons[WEAPONS[weapon][0]][:3]
        x = np.asarray(ends)[:, 0] * self.r.k
        return [np.asarray(turn) @ np.array([v, 0, 0]) for v in (x.max(), max(x.min(), 0) + .08 * np.ptp(x))]


class Beat:
    """the frames of one script: bodies from clips, the camera, the events, the lights"""

    def __init__(self, stage, frames):
        self.stage, self.n, self.t = stage, frames, np.arange(frames, dtype=float)
        self.W = np.zeros((frames, len(stage.ch.bones), 4, 4))
        self.cam = np.tile(np.eye(4), (frames, 1, 1))
        self.held = [()] * frames
        self.free, self.keyed, self.ranged, self.lights, self.trails, self.blurs = {}, [], [], [], [], []

    def play(self, a, b, clip, first, speed, place, yaw=0, held=(), pitch=0):
        """frames a..b: the clip from its frame `first` on; place: [(frame, where his hips stand)] (m), 0.95 over the floor of the clip"""
        from scipy.spatial.transform import Rotation
        t = self.t[a:b]
        c0 = first + (t - a) * speed if np.isscalar(speed) else smooth(t, speed)[:, 0]
        W, P = self.stage.poses(clip, c0), smooth(t, place)
        G = np.tile(np.eye(4), (len(t), 1, 1))
        G[:, :3, :3] = Rotation.from_euler('YX', [yaw, pitch], degrees=True).as_matrix()
        G[:, :3, 3] = P - G[:, :3, :3] @ (0, .95, 0)
        self.W[a:b] = G[:, None] @ W
        self.held[a:b] = [held] * (b - a)
        return self

    def camera(self, a, b, eye, at, fov, shake=()):
        """shake: [(frame, metres)], gone after 8 frames"""
        t = self.t[a:b]
        E, A, F = smooth(t, eye), smooth(t, at), smooth(t, fov)[:, 0]
        for f, much in shake:
            on = (t >= f) & (t < f + 10)
            k = (t[on] - f)[:, None]
            E[on] += much * np.exp(-k / 3) * np.c_[np.sin(k * 2.9 + 1), np.cos(k * 3.7), np.sin(k * 2.3)]
        self.cam[a:b] = [look(e, q, f) for e, q, f in zip(E, A, F)]
        return self

    def at(self, bone, tick, local=(0, 0, 0)):
        f = min(tick / 2, self.n - 1)
        a, b = int(f), min(int(f) + 1, self.n - 1)
        M = self.W[:, self.stage.N[bone]]
        p = [(M[i] @ np.r_[local, 1])[:3] for i in (a, b)]
        return p[0] + (p[1] - p[0]) * (f - a)

    def eye(self, tick):
        return self.cam[min(int(tick / 2), self.n - 1), :3, 3]

    def sound(self, tick, number):
        self.keyed.append({'frame': int(tick), 'op': 'sound', 'sound': number, 'args': [0, 0]})

    def voice(self, tick, number):
        self.keyed.append({'frame': int(tick), 'op': 'voice', 'voice': number, 'only_if_alt_off': 0, 'only_if_alt_on': 0})

    def heard(self, timeline, start, first, last, speed=1., lines=True):
        """the sounds (and lines) of a move's timeline from its tick `first` to `last`, from the tick `start` on"""
        for e in timeline['keyed']:
            if first <= e['frame'] < last and (e['op'] == '0x0303' or lines and e['op'] in ('0x0315', '0x0243')):
                self.keyed.append({**e, 'frame': int(start + (e['frame'] - first) / speed)})

    def hit(self, tick, name):
        self.keyed.append({'frame': int(tick), 'op': 'forced_hit', 'hit': name})

    def motion(self, name):
        from dfx.motion_encode import build_motion
        from scipy.spatial.transform import Rotation
        ch, N, W = self.stage.ch, self.stage.N, self.W.copy()
        hidden = np.eye(4)
        hidden[:3, 3] = AWAY
        for w, (bone, _) in WEAPONS.items():
            for i in range(self.n):
                if w not in self.held[i]:
                    W[i, N[bone]] = self.free[w](i) if w in self.free and self.free[w](i) is not None else hidden
            if bone + '_acc' in N:
                W[:, N[bone + '_acc']] = W[:, N[bone]] @ ch.bones[N[bone + '_acc']].local_matrix()
        W[:, N['camera_include']], W[:, N['trans_include']] = self.cam, np.eye(4)
        used = {b.bone for b in ch.motions[84].bindings} | {N[x] for x in ('root', 'camera_include', 'trans_include')} | {N[b] for b, _ in WEAPONS.values()}
        tracks = {}
        for j in sorted(used):
            up = ch.bones[j].parent
            L = np.linalg.inv(W[:, up]) @ W[:, j] if up >= 0 else W[:, j]
            size = np.linalg.norm(L[:, :3, :3], axis=1)
            tracks[j] = L[:, :3, 3], Rotation.from_matrix(L[:, :3, :3] / size[:, None]).as_quat(), size
        like = self.stage.like
        return build_motion(name, self.t, tracks, extra=like.extra)                      # (no header taken over: it holds the name, and the effects go by the name)

    def timeline(self, number):
        parts = {WEAPONS[w][1] for h in self.held for w in h} | {WEAPONS[w][1] for w in self.free}
        always = [{'op': 'motion_camera', 'preset': 5, 'camera_bone': 0, 'args': [0]}, {'op': 'pin_physics_group', 'group': 0, 'max_deg_per_tick': 180},
                  *({'op': 'face_texture', 'face_part': k, 'pattern': 2} for k in (0, 1)), *({'op': 'show_part', 'part': p} for p in sorted(parts))]
        return {'motion': number, 'ranged': [{'start': 0, 'end': 65535, **e} for e in always] + self.ranged, 'keyed': sorted(self.keyed, key=lambda e: e['frame'])}


def small(a, w, h):
    from PIL import Image
    return np.asarray(Image.fromarray(np.asarray(a).astype(np.uint8)[..., :4]).resize((w, h), Image.LANCZOS)).astype(float) / 255


def royal_arms(nt, code):
    """-> the picture of their crystal (256, 256, 3), [(points m, triangles)] standing along y, their middle at 0"""
    from . import g1t, gepk
    from concurrent.futures import ProcessPoolExecutor
    from .thin import thinned
    part = gepk.parts(nt.read('effect/e_%s.gepk' % code))
    meshes = gepk.meshes(part[0])
    pic = lambda n: small(g1t.decode(part[1], n), 256, 256)[..., :3]
    full = [meshes[i].fields[gepk.POSITION][:, :3].astype(float) for i in ARMS]
    with ProcessPoolExecutor(6) as pool:                                    # (each takes seconds)
        thin = list(pool.map(thinned, full, [meshes[i].triangles for i in ARMS], [ARM_TRIANGLES] * len(ARMS)))
    out = []
    for f, (P, T) in zip(full, thin):
        P = P - (f.max(0) + f.min(0)) / 2
        P = P if np.ptp(f[:, 0]) >= np.ptp(f[:, 1]) else np.c_[P[:, 1], -P[:, 0], P[:, 2]]                 # (its broad side to z)
        out.append((np.c_[P[:, 0], -P[:, 2], P[:, 1]], T))
    return np.clip(pic(125) * (.35 + .9 * pic(185).mean(-1, keepdims=True)) * 1.25 + .05, 0, 1), out


def facets(P, T):
    """crystal: each side has its own light, the ones seen from the edge shine -> that light (m,), its corners' places in the picture (m, 3, 2)"""
    n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    side, Q = np.abs(n).argmax(1), P[T]
    uv = np.where((side == 0)[:, None, None], Q[..., [2, 1]], np.where((side == 1)[:, None, None], Q[..., [0, 2]], Q[..., [0, 1]])) * (1.3, .9)
    return .13 + .30 * np.abs(n @ unit((.5, .35, .8))) ** 3 + .24 * np.abs(n[:, 0]) ** 2, uv


class Lights:
    """the pictures and meshes, and what they are put together to"""

    def __init__(self, maker, nt, stage, code):
        from . import g1t, gepk
        self.m, self.stage = maker, stage
        part = gepk.parts(nt.read('effect/e_%s.gepk' % code))
        pic = lambda n, w, h: small(g1t.decode(part[1], n), w, h)
        y, x = np.mgrid[-1:1:256j, -1:1:256j]
        d = np.hypot(x, y)
        grey = lambda v, tint=(1, 1, 1): np.dstack([np.clip(v, 0, 1)[..., None] * tint, np.ones(v.shape)])
        crystal, arms = royal_arms(nt, code)
        self.crystal = maker.picture(np.dstack([crystal, np.ones((256, 256))]))
        q = d[::4, ::4]
        self.glow = maker.card(maker.picture(grey(np.exp(-5 * q ** 2) * np.clip(1.15 - q, 0, 1) * .9)))
        star = pic(40, 256, 256)[..., :3].mean(-1)                         # (grey: a picture has 256 colours, and in colour its faint rim came out in blocks)
        self.star = maker.card(maker.picture(grey(np.clip(star / star.max() * 1.6 - .02, 0, 1) * np.clip(1.6 - 1.6 * d, 0, 1))))
        ring = np.exp(-((d - .88) / .012) ** 2) + .33 * np.exp(-((d - .88) / .05) ** 2)
        ring = maker.picture(grey(ring))
        self.ring, self.floor_ring = maker.card(ring), maker.card(ring, flat=True)
        self.streak = maker.card(maker.picture(grey(np.exp(-(y[::8, ::4] / .28) ** 2) * np.clip(1 - np.abs(x[::8, ::4]) ** 1.5, 0, 1))), 1., .03)
        beam = pic(87, 128, 128)[..., :3].mean(-1)
        beam = beam / beam.max() * np.cos(x[::2, ::2] * np.pi / 2) ** 2 + .55 * np.exp(-(x[::2, ::2] / .33) ** 2)
        beam = beam * np.clip((1 - np.abs(y[::2, ::2])) / .12, 0, 1)          # (no edge where it ends)
        up = np.array([(.53, .53, .53, 0), (.53, .53, .53, 0), (.53,) * 4, (.53,) * 4])
        self.beam = maker.card(maker.picture(grey(beam)), 1., 1., uv=(0, 0, 1, 1), colour=up)
        self.band = maker.picture(grey(np.linspace(.12, 1, 32)[None, :] ** 1.6 * np.ones((32, 1))))
        s = np.array([(0, 1, 0), (.16, 0, .06), (-.1, -.05, .14), (-.06, .02, -.15), (.02, -.7, 0)], float)
        self.shard = self._solid(s, np.array([(0, 1, 2), (0, 2, 3), (0, 3, 1), (4, 2, 1), (4, 3, 2), (4, 1, 3)]), .8, 1)
        self.arms = [(self._solid(P, T, .7, 6), np.ptp(P[:, 1])) for P, T in arms]
        self.white = maker.card(maker.picture(np.ones((8, 8, 4))))
        up, u = np.array((0., 1, 0)), np.linspace(-1, 1, 9)
        line = self.line_pic = maker.picture(grey(np.exp(-(y[::8, ::8] / .3) ** 2) + .5 * np.exp(-(y[::8, ::8] / .08) ** 2)))
        self.ray = self._strip(up * u[:, None] / 2, np.ones(9), 1 - abs(u), line)                               # (half over the next one, a row of them is an even line)
        v = np.linspace(0, 1, 41)                                                # (short pieces: 012 leaves out a triangle that reaches behind the camera)
        self.edge = self._strip(up * v[:, None], np.sqrt(np.clip(1.02 - v ** 3, 0, 1)), np.minimum(1, (1.04 - v) * 6), line, 1., 3)
        a = np.linspace(0, np.radians(250), 41)
        self.sweep = self._strip(np.c_[np.sin(a), 0 * a, np.cos(a)], np.linspace(.15, 1, 41) ** .8, np.linspace(0, 1, 41) ** 1.6 * np.minimum(1, np.linspace(8, 0, 41)), line, .10, 4)
        g = np.random.default_rng(5)
        self.bolts = [self._strip(np.c_[g.normal(size=15) * .035, np.linspace(-.5, .5, 15), g.normal(size=15) * .035], np.ones(15), np.minimum(1, np.linspace(7, 0, 15)) * np.minimum(1, np.linspace(0, 7, 15)), line) for _ in range(3)]

    def _solid(self, P, T, bright, pieces):
        light, uv = facets(P, T)
        c = np.repeat(np.c_[bright * light, bright * light, bright * light, np.full(len(T), 8 / 15)][:, None], 3, 1)
        return self.m.mesh(P, T, uv, c, self.crystal, pieces=pieces)

    def _strip(self, Q, wide, strength, pic, half=1., pieces=1):
        """a band along the points Q, once in each of two planes; wide: its half width at each, times `half` (1: a Piece's x and z size are the width)"""
        P, T, U, C = [], [], [], []
        along = np.gradient(Q, axis=0)
        for one in ((1., 0, 0), (0, 0, 1.)):
            side = np.tile(one, (len(Q), 1)) if half == 1. else np.array([unit(q) if one[0] else np.cross(unit(q), unit(d)) for q, d in zip(Q, along)])
            n = sum(map(len, P))
            P.append(np.stack([Q - side * half * wide[:, None], Q + side * half * wide[:, None]], 1).reshape(-1, 3))
            U.append(np.tile([(.5, 0), (.5, 1)], (len(Q), 1)))
            C.append(np.repeat(np.c_[np.full((len(Q), 3), 8 / 15), strength * 8 / 15], 2, 0))
            i = n + 2 * np.arange(len(Q) - 1)
            T += [np.c_[i, i + 1, i + 2], np.c_[i + 1, i + 3, i + 2]]
        P, T, U, C = np.concatenate(P), np.concatenate(T), np.concatenate(U), np.concatenate(C)
        return self.m.mesh(P, T, U[T], C[T], pic, pieces=pieces)

    # what it is put together to; each -> [Piece]
    def flash(self, t, at, size=1., tint=PALE, life=16, near=.8):
        c = lambda a, w=0.: (*(tint * (1 - w) + w), a)
        return [Piece(self.glow, t, life, p=[(0, at)], s=[(0, .5 * size), (4, 1.5 * size), (life, 2. * size)], c=[(0, c(1.6, .8)), (3, c(1.3, .3)), (life, c(0))], face=1, near=near),
                Piece(self.star, t, life * .8, p=[(0, at)], s=[(0, 1.2 * size), (3, 3. * size), (life * .8, 3.4 * size)], c=[(0, c(1.6, .7)), (3, c(1.4, .5)), (life * .8, c(0))], face=1, near=near)]

    def line(self, t, at, angle, length, width=1., tint=PALE, life=10, near=.8):
        c = lambda a, w=0.: (*(tint * (1 - w) + w), a)
        return [Piece(self.streak, t, life, p=[(0, at)], r=[(0, (0, 0, angle))], s=[(0, (.2 * length, 2 * width, 1)), (3, (length, 1.4 * width, 1)), (life, (1.15 * length, .2 * width, 1))],
                      c=[(0, c(1.6, .9)), (4, c(1.4, .5)), (life, c(0))], face=1, near=near)]

    def between(self, mesh, t, a, b, width, tint=PALE, life=12, strength=1.6, last=None):
        """a mesh along y drawn from the place a to b"""
        d = np.asarray(b, float) - a
        c = lambda x, w=0.: (*(tint * (1 - w) + w), x)
        return Piece(mesh, t, life, p=[(0, (np.asarray(a) + b) / 2)], r=[(0, turns(down_to(-d)[None])[0])], s=[(0, (width, np.linalg.norm(d), width)), (life, (width * .15 if last is None else last, np.linalg.norm(d), width * .15 if last is None else last))],
                     c=[(0, c(strength, .8)), (life // 3, c(.75 * strength, .3)), (life, c(0))])

    def wake(self, way, t0, t1, step=3, width=.05, tint=BLUE, life=14, strength=1.5):
        """the light something leaves on its way (tick -> place)"""
        P = [np.asarray(way(t), float) for t in np.arange(t0 - step, t1 + step + 1, step)]
        return [self.between(self.ray, t0 + (i - 1) * step, a, b, width, tint, life, strength) for i, (a, b) in enumerate(zip(P, P[2:]), 1) if np.linalg.norm(b - a) > .05]

    def rush(self, beat, t, many=18, life=9, tint=BLUE, seed=0, strength=.8):
        """the picture's rim streams past: lines from its middle outwards, before the camera"""
        g, out = np.random.default_rng(seed), []
        for j in range(many):
            a, near, much = 2 * np.pi * (j + g.uniform(-.4, .4)) / many, g.uniform(.75, 1.05), g.uniform(.5, 1)
            ways, turn = [], []
            for k in (0, life // 2, life):
                M = beat.cam[min(int((t + k) / 2), beat.n - 1)]
                z, wide = unit(M[:3, 2]), np.tan(np.radians(np.linalg.norm(M[:3, 2]) / 2)) * 1.3
                way = np.cos(a) * M[:3, 0] + np.sin(a) * M[:3, 1] * .62
                ways.append((k, M[:3, 3] - z * 1.3 + way * wide * (near + .35 * k / life)))
                turn.append(down_to(way))
            out.append(Piece(self.ray, t + int(g.integers(0, 3)), life, p=ways, r=list(zip((0, life // 2, life), turns(np.array(turn)))), s=[(0, (.010, .5, .010)), (life, (.004, 1., .004))],
                             c=[(0, (*tint, 0)), (2, (*tint, strength * much)), (life, (*tint, 0))]))
        return out

    def orbit(self, t, at, size, tilt, first, turn=300., life=26, tint=PALE, strength=1.8):
        """a band of light sweeps round a place; tilt: degrees about x and z, first: where it begins, turn: how far it goes"""
        from scipy.spatial.transform import Rotation
        ks = np.arange(0, life + 1, 2)
        x = np.sin(np.minimum(ks / life, 1) * np.pi / 2)
        R = (Rotation.from_euler('XZ', tilt, degrees=True) * Rotation.from_euler('Y', (first + turn * x)[:, None], degrees=True)).as_matrix()
        c = lambda a, w=0.: (*(tint * (1 - w) + w), a)
        return [Piece(self.sweep, t, life, p=[(0, at)], r=fx.thin(ks, turns(R), 2.), s=[(0, size * .82), (life, size * 1.08)], c=[(0, c(.2)), (4, c(strength, .8)), (life * 3 // 5, c(.8 * strength, .3)), (life, c(0))])]

    def shards(self, t, at, many=8, speed=2.5, size=.09, seed=0, toward=None, life=26):
        g, out = np.random.default_rng(seed), []
        for _ in range(many):
            v = unit(g.normal(size=3) + (0 if toward is None else 1.4 * unit(toward))) * speed * g.uniform(.45, 1.1) / 60
            n, a, w = int(life * g.uniform(.6, 1)), g.uniform(0, 360, 3), g.uniform(-9, 9, 3)
            drop = lambda k: np.asarray(at) + v * k * (1 - .28 * k / life) + (0, -.00055 * k * k, 0)
            out.append(Piece(self.shard, t, n, p=[(k, drop(k)) for k in (0, n // 3, 2 * n // 3, n)], r=[(0, a), (n, a + w * n)], s=[(0, size * g.uniform(.5, 1.3)), (n, size * .3)],
                             c=[(0, (1.6, 1.8, 2, 1.6)), (n // 2, (1.1, 1.4, 1.6, 1.3)), (n, (.7, 1, 1.3, 0))]))
        return out

    def hoop(self, t, at, size, life=22, tint=PALE, flat=True):
        c = lambda a: (*tint, a)
        return [Piece(self.floor_ring if flat else self.ring, t, life, p=[(0, at)], s=[(0, .15 * size), (life // 3, .75 * size), (life, size)], c=[(0, c(1.8)), (life // 2, c(1.)), (life, c(0))], face=0 if flat else 1)]

    def screen(self, beat, t, life, strength=1., tint=(1, 1, 1)):
        """the whole picture turns to light for a moment"""
        def at(k):
            M = beat.cam[min(int((t + k) / 2), beat.n - 1)]
            return M[:3, 3] - unit(M[:3, 2]) * .6
        ks = sorted({0, 2, life // 3, 2 * life // 3, life})
        c = lambda a: (*tint, a)
        return [Piece(self.glow, t, life, p=[(k, at(k)) for k in ks], s=[(0, 5.)], c=[(0, c(.5 * strength)), (2, c(1.4 * strength)), (life // 3, c(.6 * strength)), (life, c(0))], face=1, near=.3)]

    def blind(self, beat, t, up, stay, down, seen):
        """nothing but white: it comes in `up` ticks, stays, goes in `down`. seen: the first and last frame of the camera it stands before (a hit holds the camera, not the lights: a cut comes late)"""
        life = up + stay + down
        def at(k):
            M = beat.cam[int(np.clip((t + k) / 2, *seen))]
            return M[:3, 3] - unit(M[:3, 2]) * 2.3
        return [Piece(self.white, t, life, p=[(k, at(k)) for k in range(0, life + 1, 2)], s=[(0, 6.6)], c=[(0, (1, 1, 1, 0)), (up, (1, 1, 1, 1.)), (up + stay, (1, 1, 1, 1.)), (up + stay + down // 3, (1, 1, 1, .5)), (life, (1, 1, 1, 0))], face=1, near=.3)]

    def warp(self, t, at, way=None, size=1., seed=0):
        """he comes out of the light, or goes into it"""
        out = self.flash(t, at, .8 * size, BLUE, 14) + self.shards(t, at, 7, 2.2, .08, seed, way)
        for k, (dy, l) in enumerate(((.5, 1.7), (.1, 2.4), (-.35, 1.9), (-.7, 1.2))):
            out += self.line(t + k, np.asarray(at) + (0, dy, 0), 0, l * size, .5, BLUE, 12)
        return out

    def strike(self, t, at, angle, size=1., seed=0, tint=PALE):
        return self.flash(t, at, .62 * size, tint, 13) + self.line(t, at, angle, 2.3 * size, 1.2, tint, 11) + self.shards(t, at, 6, 3.4 * size, .075, seed, None, 20)

    def closing(self, at, end):
        """the ring of light of a prompt: it is on him at the middle of the ticks that count, and flares while they last"""
        mid, out = (FIRST + LAST) // 2, []
        size = lambda k: 3.4 - 2.6 * (k - 6) / (mid - 6)
        out.append(Piece(self.ring, 6, LAST - 6, p=[(0, at)], s=[(0, size(6)), (LAST - 6, size(LAST))], face=1, near=1.,
                         c=[(0, (*BLUE, 0)), (10, (*BLUE, 1.3)), (FIRST - 8, (*PALE, 1.7)), (FIRST - 6, (*GOLD, 2.)), (mid - 6, (1, 1, 1, 2)), (LAST - 6, (*GOLD, 1.2))]))
        out.append(Piece(self.ring, 14, mid - 14, p=[(0, at)], s=[(0, 1.35 * size(14)), (mid - 14, size(mid))], c=[(0, (*BLUE, 0)), (12, (*BLUE, .5)), (mid - 14, (*PALE, 1.1))], face=1, near=1.))
        out.append(Piece(self.ring, 4, LAST - 4, p=[(0, at)], s=[(0, size(mid))], c=[(0, (*BLUE, 0)), (12, (*BLUE, .55)), (FIRST - 4, (*BLUE, .7)), (LAST - 4, (*GOLD, .6))], face=1, near=1.))      # (where it has to be)
        out += [Piece(self.glow, FIRST - 2, LAST - FIRST + 4, p=[(0, at)], s=[(0, 1.0), (8, 1.6), (LAST - FIRST + 4, 1.)], c=[(0, (*GOLD, 0)), (7, (*GOLD, .75)), (LAST - FIRST + 4, (*GOLD, 0))], face=1, near=.9),
                Piece(self.star, mid - 6, 16, p=[(0, at)], s=[(0, 1.), (6, 3.2), (16, 1.6)], c=[(0, (*GOLD, 0)), (6, (1, 1, 1, 1.5)), (16, (*GOLD, 0))], face=1, near=1.1)]
        out.append(Piece(self.ring, LAST, min(12, end - LAST), p=[(0, at)], s=[(0, size(LAST)), (12, .25)], c=[(0, (.5, .6, .8, .8)), (12, (.3, .4, .6, 0))], face=1, near=1.))
        return out

    def standing(self, beat, way, shine=None, glow=.5, ticks=None, size=1.25):
        """the 13 arms: way(i, tick) -> (place, turn), shine(i, tick) -> their light, 1 as they are. One that stands before the camera is left out"""
        t = np.arange(0, 2 * beat.n + 1, 2) if ticks is None else np.asarray(ticks)
        out = []
        for i, (mesh, tall) in enumerate(self.arms):
            P, R = map(np.array, zip(*(way(i, k) for k in t)))
            a = np.array([shine(i, k) if shine else 1. for k in t], float)
            E, V = np.array([beat.eye(k) for k in t]), np.array([-unit(beat.cam[min(int(k / 2), beat.n - 1), :3, 2]) for k in t])
            deep = ((P - E) * V).sum(1)
            aside = np.linalg.norm(P - E - deep[:, None] * V, axis=1)
            a = a * np.clip((aside / np.maximum(deep, .1) + np.maximum(deep - 4.2, 0) * .5 - .12) / .22, .0, 1) * np.clip((deep - .9) / .8, 0, 1)
            on = np.flatnonzero(a > .01)
            if not len(on):
                continue
            j0, j1 = max(on[0] - 1, 0), min(on[-1] + 1, len(t) - 1)
            k, T0 = slice(j0, j1 + 1), t[j0]
            if j1 - j0 < 1:
                continue
            way_, turn, c = fx.thin(t[k] - T0, P[k], .012), fx.thin(t[k] - T0, turns(R[k]), .9), fx.thin(t[k] - T0, a[k], .04)
            life = t[j1] - T0 + 1
            out.append(Piece(mesh, T0, life, p=way_, r=turn, s=[(0, size)], c=[(q, (1, 1.05, 1.1, 1)) if v[0] >= 1 else (q, (1, 1.05, 1.1, max(v[0], 0))) for q, v in c]))
            if glow:
                out.append(Piece(self.glow, T0, life, p=way_, s=[(0, (.42, .62 * tall * size, 1))], c=[(q, (*BLUE, glow * max(v[0], 0))) for q, v in c], face=1))
        return out


def spin(i, turn, radius):
    a = 2 * np.pi * i / 13 + turn
    return np.array([radius * np.sin(a), 0, radius * np.cos(a)]), a


def round_foe(i, tick, turn, radius=2.75):
    """an arm's place in the ring round the foe, point down"""
    from scipy.spatial.transform import Rotation
    p, a = spin(i, turn, radius)
    return p + (0, .25 + .10 * np.sin(tick / 24 + i * 2.1), 0), Rotation.from_euler('Y', a).as_matrix()


def beats(S, L, heard, code):
    """-> {script: Beat}. heard: NT clip -> the timeline of the move that has it"""
    from scipy.spatial.transform import Rotation
    out, near = {}, lambda a, b, x: a + (b - a) * x
    home, chest = np.array((0, 0, -5.4)), np.array((0, .25, 0))

    # the call: the sword goes up, the thirteen come out of the light round him
    b = out[CALL] = Beat(S, 56)
    b.play(0, 56, '890A', 0, [(0, 0), (12, 10), (40, 15), (56, 24)], [(0, home)], 0, ('sword',))
    b.camera(0, 14, [(0, home + (1.5, -.35, 3.1)), (14, home + (1.25, -.45, 2.7))], [(0, home + (0, .15, 0)), (14, home + (0, .4, 0))], [(0, 46), (14, 44)])
    b.camera(14, 56, [(14, home + (2.6, -.8, 4.6)), (56, home + (-1.6, -.6, 5.0))], [(14, home + (0, .45, 0)), (56, home + (0, .4, 0))], [(14, 58), (56, 54)], [(14, .12)])

    def rise(i, k):
        p, a = spin(i, .25 + .010 * k, 1.75)
        x = ease(k, 28 + 2 * i, 52 + 2 * i)
        return home + p + (0, -2.6 * (1 - x) + .3 + .08 * np.sin(k / 20 + i), 0), Rotation.from_euler('Y', a).as_matrix()
    b.lights += L.standing(b, rise, lambda i, k: float(ease(k, 28 + 2 * i, 40 + 2 * i)) * (1 + 1.2 * np.exp(-((k - 44 - 2 * i) / 5) ** 2)))
    top = b.at(WEAPONS['sword'][0], 26, S.blade('sword')[0])
    b.lights += L.flash(22, top, 1.5, BLUE, 26) + L.screen(b, 27, 18, .9, PALE) + L.shards(26, home + (0, .3, 0), 20, 3.6, .1, 1, (0, .6, 0), 50)
    b.lights += L.hoop(27, home + (0, -.9, 0), 4.5, 34) + L.hoop(33, home + (0, -.9, 0), 3., 34, BLUE)
    for i in range(13):
        b.lights += L.flash(40 + 2 * i, rise(i, 40 + 2 * i)[0], .3, BLUE, 12)
    b.lights.append(Piece(L.beam, 26, 60, p=[(0, home + (0, 2.6, 0))], s=[(0, (.3, 4, 1)), (8, (1.5, 4, 1)), (60, (.7, 4, 1))], c=[(0, (*PALE, 0)), (5, (*PALE, 1.)), (30, (*BLUE, .45)), (60, (*BLUE, 0))], face=2))
    b.voice(8, 1810009), b.sound(2, 1800003), b.sound(20, 1800042), b.sound(26, 1800043), b.sound(54, 1800054)

    # he points: they cross over and stand round the foe
    b = out[CAGE] = Beat(S, 46)
    b.play(0, 46, '892A', 5, [(0, 8), (12, 18), (30, 26), (46, 30)], [(0, home)], 0, ('sword',))
    b.camera(0, 46, [(0, (-5.6, .5, -6.6)), (46, (-6.4, 1.2, -4.4))], [(0, (.2, .2, -3.6)), (46, (0, .1, -1.3))], [(0, 56), (46, 58)])
    from_, turn0 = lambda i, k: rise(i, 112 + k), .35

    def cross(i, k):
        x = float(ease(k, 20 + 1.6 * i, 46 + 1.6 * i))
        (p, R), (q, Q) = from_(i, k), round_foe(i, k, turn0 + .006 * k)
        lean = Rotation.from_matrix(down_to((0, -.35, 1), .0))
        w = np.sin(np.pi * x)
        base = Rotation.from_matrix(R) if x < .5 else Rotation.from_matrix(Q)
        tilt = (lean * base.inv()).as_rotvec() * min(1, 1.25 * w)
        return near(p, q, x) + (0, 1.1 * w * (1 if i % 2 else .3), 0), (Rotation.from_rotvec(tilt) * base).as_matrix()
    b.lights += L.standing(b, cross, lambda i, k: 1 + 1.3 * np.exp(-((k - 33 - 1.6 * i) / 7) ** 2))
    for i in range(13):
        k = 24 + 1.6 * i
        b.lights += L.line(k + 4, cross(i, k + 9)[0], 0, 1.9, .7, BLUE, 14, 0) + L.flash(48 + 1.6 * i, round_foe(i, 0, turn0 + .3)[0], .28, BLUE, 12)
    b.lights += L.flash(18, b.at(WEAPONS['sword'][0], 20, S.blade('sword')[0]), .8, PALE, 16) + L.hoop(70, chest + (0, -1, 0), 4.6, 22)
    b.voice(4, 1810037), b.sound(18, 1800001), b.sound(24, 1800037), b.sound(40, 1800038), b.sound(66, 1800054)

    # one weapon a round: he stands in the ring, the light closes on him; pressed in time he is through the foe
    rounds = (
        # weapon, clip, first frame of the prompt, of the strike, place in the ring (degrees), how near he strikes, height, [(tick, angle, name)], camera
        ('sword', '600B', (0, 2.6), 2.6, 205, .95, 0., [(12, 35, 'A'), (38, -28, 'B')], dict(side=-1, low=-.45)),
        ('lance', '610B', (3, 5.5), 7, 118, 1.75, .05, [(18, 4, 'A'), (23, -10, 'A'), (28, 12, 'A'), (33, 0, 'B')], dict(side=1, low=-.7)),
        ('great', '620B', (5, 9), 11, 320, 1.55, .15, [(21, 78, 'C')], dict(side=-1, low=1.4)),
        ('dagger', '751B', (0, 3), 3, 28, .62, .0, [(8, 60, 'A'), (17, -45, 'A'), (40, 15, 'B')], dict(side=1, low=.15)))
    for n, (w, clip, (c0, c1), c2, deg, reach, up, hits, cam) in enumerate(rounds):
        a = np.radians(deg)
        p = np.array([np.sin(a), 0, np.cos(a)])
        side, yaw, held = np.array([p[2], 0, -p[0]]) * cam['side'], deg + 180, (w, 'dagger_l') if w == 'dagger' else (w,)
        far, turn = 3.35, turn0 + .55 + .9 * n
        world = lambda out_, aside, y: p * out_ + side * aside + np.array([0, y, 0])

        b = out[PROMPT + 2 * n] = Beat(S, 37)
        b.play(0, 37, clip, 0, [(0, c0), (8, near(c0, c1, .7)), (37, c1)], [(0, p * far + (0, up, 0)), (37, p * (far - .12) + (0, up, 0))], yaw, held)
        b.camera(0, 37, [(0, world(far + 2.9, 2.5, .55 + .5 * cam['low'])), (37, world(far + 2.5, 2.2, .45 + .45 * cam['low']))], [(0, world(far - .9, .1, -.3)), (37, world(far - .8, .1, -.3))], [(0, 58), (37, 55)])
        hip = b.at('hip', 40) + (0, .12, 0)
        b.lights += L.standing(b, lambda i, k: round_foe(i, k, turn + .006 * k), glow=.4) + L.warp(0, p * far + (0, up, 0), -p, 1., 10 + n) + L.closing(hip, 2 * b.n)
        b.sound(0, 1800042), b.sound(4, 1800003), b.sound(FIRST - 8, 1800001)

        b = out[STRIKE + 2 * n] = Beat(S, 32)
        begin = [(0, p * (far - .1) + (0, up, 0)), (1, p * (far - .1) + (0, up, 0)), (5, p * reach + (0, up, 0))]
        if w == 'sword':
            b.play(0, 14, '600B', c2, 1.05, begin + [(14, p * (reach - .15))], yaw, held).play(14, 32, '600C', 4.5, 1., [(14, p * (reach - .15)), (32, p * (reach - .25))], yaw, held)
            b.heard(heard['600B'], 0, 2 * c2, 26), b.heard(heard['600C'], 28, 10, 40, 1., False)
        else:
            b.play(0, 32, clip, c2, 1., begin + [(32, p * (reach - .1) + (0, up, 0))], yaw, held)
            b.heard(heard[clip], 0, 2 * c2, 2 * c2 + 50)
        b.sound(1, 1800042)
        b.camera(0, 32, [(0, world(1.9, 3.7, .35 + cam['low'])), (6, world(1.0, 3.5, .2 + cam['low'])), (32, world(.7, 3.7, .1 + cam['low']))],
                 [(0, world(1.6, 0, .15)), (6, world(.6, 0, .2)), (32, world(.35, 0, .2))], [(0, 58), (6, 52), (32, 49)], [(t / 2, .10 if k == 'C' else .05) for t, _, k in hits])
        b.lights += L.standing(b, lambda i, k: round_foe(i, k, turn + .45 + .006 * k), glow=.4)
        b.lights += L.warp(0, p * far + (0, up, 0), -p, 1.1, 30 + n)
        for j in range(6):
            b.lights += L.line(1 + j // 2, near(p * far, p * reach, .15 + .15 * j) + (0, .75 - .3 * j, 0), 0, 1.5, .8, BLUE, 10)
        for t, angle, kind in hits:
            b.lights += L.strike(t, chest + (0, .05 * np.cos(angle), 0) + .25 * p, angle, 1.5 if kind == 'C' else 1., 50 + int(t) + n)
            b.hit(t, 'NCT_BURST_' + kind)
        if w == 'great':
            b.lights += L.hoop(21, chest + (0, -.9, 0), 3.4, 22) + L.screen(b, 21, 8, .4, PALE)
        for x in held:
            b.trails.append(x)

    for script, full in ((PERFECT, True), (NORMAL, False)):
        out[script] = legacy(S, L, heard, full, legacy(S, L, heard, full))
    return out


def legacy(S, L, heard, full, seen=None):
    """the end, after FFXV's Legacy of the Lucii: he stands before the thirteen, they dive at the foe and he after them; a cut from above; bands of light round the foe; he calls the arms
    together, they strike as one; the sword grows to a pillar of light and comes down. full: all of it (every round hit); else without what lies between the first dive and the call, and no
    Bravery hits. seen: the same from a first go, for lights that need the camera of a later part"""
    from scipy.spatial.transform import Rotation
    names = ('stand', 'dive', 'dash', 'above', 'land', 'light', 'call', 'strike', 'glow', 'raise', 'fall', 'rest')
    long = dict(zip(names, (46, 26, 10, 12, 18, 46, 38, 14, 10, 24, 6, 72) if full else (22, 0, 0, 0, 0, 0, 34, 14, 8, 22, 6, 68)))
    at, n = {}, 0
    for x in names:
        at[x], n = n, n + long[x]
    f = lambda x, k=0: at[x] + k                                                       # a frame of a part
    t = lambda x, k=0: 2 * at[x] + k                                                   # a tick of it
    end = lambda x: at[x] + long[x]
    b, chest, floor = Beat(S, n), np.array((0, .25, 0)), -.95
    b.cam = b.cam if seen is None else seen.cam
    b.W[:] = S.poses('000A', [0])[0]
    b.W[:, :, :3, 3] += AWAY
    tip = S.blade('sword')[0]
    crystal = lambda a, z: b.ranged.append({'start': int(a), 'end': int(z), 'op': 'show_part', 'part': 'wep2'})
    way = lambda deg, y=0.: np.array([np.sin(np.radians(deg)), y, np.cos(np.radians(deg))])
    beam = lambda *a, **k: [L.between(*a, **k)]

    # he stands before them, his face to the camera, light in his hand; they lie in the air round him and turn slowly
    q = np.array((0, 0, -5.4))
    a, z = f('stand'), end('stand')
    b.play(a, z, '463A', 2, .5, [(a, q)], 0)
    b.camera(a, z, [(a, q + (.12, .22, 1.75)), (z, q + (-.35, .85, 3.3))], [(a, q + (-.18, .32, 0)), (z, q + (-.55, .42, 0))], [(a, 50), (z, 58)], [(a, .06)])

    def lying(i, k):
        turn = 27.7 * i + 20 + .35 * k
        p = q + way(turn) * [2.1, 2.7, 2.35, 3.0][i % 4] + (0, [.15, .95, .5, 1.45, -.25][i % 5] + .05 * np.sin(k / 17 + i), 0)
        return p, down_to(way(turn, .12 * np.sin(i * 2.)), np.radians(.9 * k + 50 * i))
    lit = lambda i, k: 1 + .8 * np.exp(-((k - 6 - 5 * i) / 6) ** 2)

    def dive(i, k, start):
        """from where they lie up, over and down at the foe, close past him"""
        x = float(np.clip((k - start) / 18, 0, 1.25)) ** 1.6
        p0, R0 = lying(i, min(k, start))
        side = way(i * 97., 0)
        aim = np.array((.55 * side[0], [-.75, -.2, .3][i % 3], .5 * side[2]))
        p1, p2 = p0 + (0, 2.3, 1.2), aim + (0, .9, -1.6)
        c = lambda x: (1 - x) ** 3 * p0 + 3 * x * (1 - x) ** 2 * p1 + 3 * x * x * (1 - x) * p2 + x ** 3 * aim if x <= 1 else aim + (x - 1) * 3 * (aim - p2)
        d = unit(c(x + .02) - c(x))
        A, B = Rotation.from_matrix(R0), Rotation.from_matrix(down_to(d))
        turned = Rotation.from_rotvec((B * A.inv()).as_rotvec() * float(ease(x, 0, .25))) * A
        return c(x), turned.as_matrix()
    if full:
        # over his shoulder: they rise, tip over and dive at the foe in streaks; he goes after them as light
        a, z = f('dive'), end('dive')
        b.play(a, z, '463A', 25, .4, [(a, q)], 0)
        b.camera(a, z, [(a, q + (-1.7, .55, -3.1)), (z, q + (-1.25, .35, -2.1))], [(a, (1.3, .55, 0)), (z, (.9, .3, 0))], [(a, 56), (z, 52)])
        go = lambda i: t('dive', 4 + 2 * ((i * 5) % 13))
        dark = lambda i, k: lit(i, k) * (1 - float(ease(k, go(i) + 18, go(i) + 23)))
        b.lights += L.standing(b, lambda i, k: dive(i, k, go(i)), dark, glow=.45, ticks=np.arange(0, t('dash', 12), 2))
        for i in range(13):
            b.lights += L.wake(lambda k: dive(i, k, go(i))[0], go(i) + 5, go(i) + 22, 3, .09, BLUE, 18)
            b.sound(go(i) + 4, (1800037, 1800017, 1800038)[i % 3])
        b.lights += L.warp(t('dash', -5), q, (0, 0, 1), 1.5, 21) + L.screen(b, t('dash', -4), 10, .7, PALE)

        a, z = f('dash'), end('dash')
        b.play(a, a + 6, '850B', 1, .8, [(a, q), (a + 6, (0, .1, -1.0))], 0, ('sword',))
        b.camera(a, z, [(a, (-1.15, .5, -6.6)), (z, (-1.3, .65, -3.4))], [(a, (.5, .3, 0)), (z, (.2, .3, 0))], [(a, 64), (z, 74)], [(a + 4, .08), (a + 7, .08)])
        crystal(2 * a, 2 * a + 12)
        for j in range(5):
            b.lights += beam(L.ray, 2 * a + 2 * j, q + (.2 * np.sin(j * 2), .5 - .25 * j, .4 * j), (.2 * np.sin(j * 2), .5 - .25 * j, .4), .05, BLUE, 12)
        b.lights += L.rush(b, 2 * a, 22, 12, BLUE, 3) + L.rush(b, 2 * a + 8, 18, 12, PALE, 4)
        for j, (k, turn) in enumerate(((7, 24), (13, -38))):
            b.lights += L.strike(2 * a + k, chest + (0, .1 * j, -.25), turn, 1.1, 40 + j) + beam(L.ray, 2 * a + k, (-2.2, -.7 + 1.5 * j, .5), (2.2, 1. - 1.6 * j, -.5), .06, PALE, 12)
            b.hit(2 * a + k, 'NCT_BURST_S'), b.blurs.append((2 * a + k, chest))
        b.heard(heard['850B'], 2 * a, 0, 30)

        # high over the foe the sword takes the light, and he comes down with it
        a, z = f('above'), end('above')
        p, yaw = np.array((.35, .45, -1.25)), -15
        b.play(a, z, '650A', 0, [(a, 10.6), (a + 5, 11.7), (z, 12)], [(a, p), (a + 5, p + (0, .75, 0)), (z, p + (0, .9, 0))], yaw, ('sword',))
        b.camera(a, z, [(a, (-1.5, 5.2, -4.3)), (z, (-1.3, 4.9, -3.9))], [(a, (.15, 1.7, -.5)), (z, (.15, 1.6, -.45))], [(a, 58), (z, 56)])
        crystal(2 * a, 2 * a + 60)
        top = b.at(WEAPONS['sword'][0], 2 * a + 11, tip)
        b.lights += L.warp(2 * a, b.at('hip', 2 * a), None, 1., 22) + L.flash(2 * a + 9, top, 1.3, BLUE, 18) + L.hoop(2 * a + 7, top, 1.5, 16) + L.hoop(2 * a + 11, top - (0, .3, 0), 1.1, 14, BLUE) + L.line(2 * a + 10, top, 0, 5., .8, BLUE, 16)
        b.sound(2 * a, 1800042), b.sound(2 * a + 8, 1800043)
        b.heard(heard['650A'], 2 * a + 8, 0, 20)

        a, z = f('land'), end('land')
        p = np.array((.28, 0, -1.05))
        b.play(a, a + 2, '650A', 12, .5, [(a, p + (0, .1, 0)), (a + 2, p)], yaw, ('sword',)).play(a + 2, z, '650C', 0, [(a + 2, 0), (a + 8, 2), (z, 8)], [(a + 2, p)], yaw, ('sword',))
        b.camera(a, z, [(a, (-2.9, -.25, -2.3)), (z, (-2.6, -.35, -2.05))], [(a, (.1, .3, -.55)), (z, (.1, -.05, -.6))], [(a, 60), (z, 54)], [(a + 1, .2), (a + 4, .08)])
        cut = np.array((.1, 0, -.35))
        for j, (much, wide) in enumerate(((1.9, .22), (1.5, .6))):
            b.lights += beam(L.ray, 2 * a, cut + (.55, 4.2, -.3), cut + (-.35, -2.6, .15), wide, PALE, 26 + 6 * j, much)
        b.lights += L.screen(b, 2 * a + 1, 8, .55, PALE) + L.strike(2 * a + 2, chest + (0, .1, -.2), 80, 1.6, 60) + L.shards(2 * a + 2, cut + (0, -.7, 0), 18, 4.4, .09, 61, (0, .8, 0), 44)
        b.lights += L.rush(b, 2 * a + 2, 20, 12, BLUE, 5)
        for j, (k, y) in enumerate(((9, -.35), (15, .35), (20, .02), (24, .65))):
            b.lights += L.line(2 * a + k, cut + (0, y, 0), 0, 9., .55, BLUE, 16)
        b.hit(2 * a + 2, 'NCT_BURST_T'), b.blurs.append((2 * a + 2, cut))
        b.heard(heard['650C'], 2 * a, 0, 30), b.sound(2 * a + 1, 1800003), b.sound(2 * a + 2, 1800006), b.sound(2 * a + 2, 1800025)
        b.ranged.append({'start': 2 * a + 4, 'end': 2 * a + 26, 'op': 'slow_foe_exburst', 'speed': {'f': .25}})
        b.lights += L.warp(2 * z - 7, p + (0, -.4, 0), None, 1.3, 62)

        # he is light: bands of it sweep round the foe and through him
        a, z = f('light'), end('light')
        b.camera(a, z, [(a + k, 5.6 * way(200 + 62 * float(ease(k, 0, 46))) * (1 - .10 * k / 46) + (0, -.15 + .9 * k / 46, 0)) for k in range(0, 47, 2)], [(a, chest)], [(a, 52), (z, 60)],
                 [(a + k, .09) for k in (5, 14, 20, 27, 34)])
        blows = ((10, 20), (28, -50), (40, 65), (54, -15), (68, 35))
        tilts = ((62, 12), (-48, 30), (25, -58), (-20, -30), (70, -35), (12, 48), (-65, -10), (38, 20), (-30, 62), (5, -12), (55, 40), (-55, -45))
        for j, tilt in enumerate(tilts):
            k = 2 * a + 2 + int(5.6 * j)
            b.lights += L.orbit(k, chest, [2.0, 2.7, 2.3, 3.1][j % 4], tilt, 137 * j, 330 if j % 2 else -330, 30, PALE if j % 3 else BLUE)
            b.sound(k, (1800042, 1800001, 1800038)[j % 3])
        for j, (k, turn) in enumerate(blows):
            d = way(turn * 2.3 + 60 * j, [.25, -.5, .6, 0, .35][j]) * 2.6
            b.lights += L.strike(2 * a + k, chest + .1 * d, turn, 1.2, 70 + j) + [L.between(L.ray, 2 * a + k - 1, chest - d, chest + d, .07, PALE, 14, 2.), L.between(L.bolts[j % 3], 2 * a + k, chest - 1.1 * d, chest + 1.1 * d, .035, BLUE, 26, 1.7)]
            b.lights += L.rush(b, 2 * a + k, 16, 10, BLUE if j % 2 else PALE, 80 + j) + L.shards(2 * a + k, chest, 7, 4.2, .07, 90 + j, d, 30)
            b.blurs += [(2 * a + k, chest)] * (j % 2)
            b.hit(2 * a + k, 'NCT_BURST_T' if j in (1, 4) else 'NCT_BURST_S'), b.sound(2 * a + k, 1800006), b.sound(2 * a + k, 1800003)

    # from above: he stands aside with the sword up, the thirteen lie round the foe, all points at him; then he gives the sign
    a, m, z, g = f('call'), f('strike'), end('strike'), f('glow')
    p, yaw = np.array((2.35, 0, -2.45)), -44
    if not full:
        b.lights += L.standing(b, lying, lambda i, k: lit(i, k) * (1 - float(ease(k, 2 * a - 1, 2 * a))), glow=.45, ticks=np.arange(0, 2 * a + 1, 2))
    b.play(a + 3, m, '463A', 0, [(a + 3, 12), (m - 2, 30), (m, 34)], [(a + 3, p)], yaw, ('sword',)).play(m, z, '463A', 0, [(m, 34), (m + 7, 43), (z, 45)], [(m, p)], yaw, ('sword',))
    b.play(z, z + 5, '463A', 45, .2, [(z, p)], yaw, ('sword',))
    b.camera(a, z, [(a, (.55, 4.4, -6.3)), (m, (.35, 3.7, -5.7)), (z, (.35, 3.4, -5.3))], [(a, (.35, .1, -.6)), (z, (.25, .15, -.4))], [(a, 60), (z, 55)], [(m + 5 + k, .05) for k in (0, 2, 4, 6)])
    crystal(2 * a + 6, 2 * a + 26)
    hand = b.at(WEAPONS['sword'][0], 2 * a + 24, tip)
    b.lights += L.warp(2 * a + 5, p, None, 1.2, 100) + L.flash(2 * a + 20, hand, .8, PALE, 18) + L.shards(2 * a + 18, p + (0, .2, 0), 14, 1.6, .06, 101, (0, 1., 0), 50) + L.line(2 * a + 20, hand, 0, 3., .6, BLUE, 16)
    b.sound(2 * a + 5, 1800042), b.sound(2 * a + 18, 1800043), b.sound(2 * a + 30, 1800054)
    if full:                                                                              # (what is left of the light he was)
        for j, (o, d) in enumerate((((-.3, 1.2, .5), (.5, 1.9, .4)), ((-1.2, 1.6, .9), (.2, 1.7, -.7)))):
            b.lights += [L.between(L.bolts[j], 2 * a, np.array(o) - d, np.array(o) + d, .05, BLUE, 44, 1.5, .03)]
        b.lights += L.shards(2 * a, chest, 20, 3., .06, 110, None, 60)

    fly = lambda i: 2 * m + 9 + [0, 7, 3, 10, 5, 12, 1, 8, 4, 11, 2, 9, 6][i]
    struck = [chest + .3 * way(27.7 * i, np.sin(i * 1.9)) for i in range(13)]

    def ring(i, k):
        s = k - 2 * a
        turn = 27.7 * i + .22 * s
        half = L.arms[i][1] * 1.25 / 2
        out_ = 2.45 + .9 * (1 - float(ease(s, 0, 26))) + .35 * float(ease(k, fly(i) - 9, fly(i) - 1)) + half * .35
        p0 = chest + way(turn) * out_ + (0, [.05, .55, .3, .8][i % 4] + .06 * np.sin(k / 15 + i), 0)
        aim = unit(struck[i] - p0)
        x = float(np.clip((k - fly(i)) / 5, 0, 1)) ** 1.4
        return p0 + (struck[i] + .5 * aim - aim * (half * .3) - p0) * x, down_to(aim, np.radians(2.2 * s + 40 * i))
    gone = lambda i, k: float(ease(k, 2 * a + 4 + i, 2 * a + 18 + i)) * (1 + 1.4 * np.exp(-((k - 2 * a - 16 - 3 * i) / 7) ** 2)) * (1 - float(ease(k, fly(i) + 6, fly(i) + 10)))
    b.lights += L.standing(b, ring, gone, glow=.4, ticks=np.arange(2 * a, 2 * g + 4))
    hits = sorted(fly(i) + 5 for i in range(13))
    for i in range(13):
        k = fly(i) + 5
        b.lights += L.wake(lambda x: ring(i, x)[0], fly(i) + 1, k, 2, .08, PALE, 16, 1.8) + L.flash(k, struck[i], .45, PALE, 12) + L.shards(k, struck[i], 3, 3.2, .07, 120 + i, struck[i] - chest, 24)
        b.sound(fly(i), (1800037, 1800017, 1800038)[i % 3]), b.sound(k, 1800006)
    for j, k in enumerate((hits[2], hits[5], hits[8], hits[12])):
        b.hit(k, ('NCT_BURST_T' if j == 3 else 'NCT_BURST_S') if full else 'NCT_BURST_N')
    b.lights += L.rush(b, hits[0], 22, 14, BLUE, 130) + L.rush(b, hits[7], 22, 14, PALE, 131) + L.screen(b, hits[12], 8, .45, PALE) + L.strike(hits[12], chest, 15, 1.8, 132) + L.hoop(hits[12], chest, 4.5, 24, PALE, False)
    b.blurs += [(hits[2], chest), (hits[12], chest), (2 * f('rest') - 1, chest)]
    b.ranged.append({'start': 2 * a, 'end': hits[0], 'op': 'slow_foe_exburst', 'speed': {'f': .3}})

    # cold fire under the foe; he turns to light once more
    fire = np.array((0, floor + .05, 0))
    rise = f('raise')
    for j in range(20):
        d = way(51 * j + 9 * (j % 3)) * (.25 + .11 * (j % 5))
        b.lights += [L.between(L.bolts[j % 3], 2 * g - 2 + (j * 5) % 26, fire + d * .5, fire + d * 1.5 + (0, .7 + .35 * (j % 4), 0), .12, BLUE if j % 2 else PALE, 22, 2.)]
    b.lights += [Piece(L.floor_ring, 2 * g, 56, p=[(0, fire)], s=[(0, .3), (20, 1.7), (56, 2.1)], c=[(0, (*BLUE, 0)), (8, (*BLUE, 1.6)), (56, (*BLUE, 0))]),
                 Piece(L.glow, 2 * g, 60, p=[(0, fire + (0, .15, 0))], s=[(0, (.6, .3, 1)), (14, (2.2, 1., 1)), (60, (2.6, .7, 1))], c=[(0, (*BLUE, 0)), (10, (*BLUE, 1.2)), (60, (*BLUE, 0))], face=1)]
    b.lights += L.warp(2 * g + 8, p, None, 1.3, 140)
    b.sound(2 * g, 1800029), b.sound(2 * g + 8, 1800042)

    # over the foe with the great sword up: it grows to a pillar of light
    a, c2, r = rise, f('fall'), f('rest')
    over, yaw = np.array((1.05, .75, -1.45)), -36
    ground = over * (1, 0, 1) + (0, .42, 0)
    back, right = -way(yaw), way(yaw + 90)
    b.play(a, c2, '720C', 0, [(a, 8), (a + 7, 11.5), (c2 - 3, 13), (c2, 13.6)], [(a, over)], yaw, ('great',)).play(c2, r, '720C', 0, [(c2, 13.6), (r, 21)], [(c2, over), (r, ground)], yaw, ('great',))
    b.camera(g, a, [(g, (.35, 3.4, -5.3)), (a, (.5, 3.9, -5.2))], [(g, (.25, .15, -.4)), (a, (.4, .9, -.6))], [(g, 55), (a, 56)])
    high = over + right * 4.3 + back * 1.5 + (0, 1.3, 0)                              # (from the side: the pillar goes back over him and never through the camera)
    b.camera(a, c2, [(a, high + right * .5), (c2, high)], [(a, over + (0, .35, 0) - back * .5), (c2, over + (0, .9, 0) + back * .3)], [(a, 58), (c2, 64)], [(c2 - 6, .02), (c2 - 3, .03)])
    b.camera(c2, r, [(c2, high), (r, over + right * 4. + back * 1.9 + (0, .3, 0))], [(c2, over + (0, .9, 0) + back * .3), (r, (.3, .5, -.4))], [(c2, 64), (r, 70)], [(r - 2, .15)])
    crystal(2 * a, 2 * r + 30)
    grip, point = WEAPONS['great'][0], S.blade('great')
    b.lights += L.warp(2 * a, b.at('hip', 2 * a), None, 1.2, 150)

    def blade(k):
        lo, hi = b.at(grip, k, point[1]), b.at(grip, k, point[0])
        return lo, unit(hi - lo)
    grown = lambda k: .6 + 5.6 * float(ease(k, 2 * a + 14, 2 * a + 34))
    ks = np.arange(2 * a + 12, 2 * r + 5)
    P, D = map(np.array, zip(*(blade(min(k, 2 * r - 1)) for k in ks)))
    R = turns(np.array([down_to(-d) for d in D]))
    length = np.array([grown(k) for k in ks])
    for wide, much, tint in ((.10, 2., np.ones(3)), (.24, 1.5, PALE), (.5, .8, BLUE)):
        b.lights.append(Piece(L.edge, ks[0], len(ks) + 8, p=fx.thin(ks - ks[0], P, .02), r=fx.thin(ks - ks[0], R, 1.), s=[(i, (wide * (.35 + .65 * l / 6.2), l, wide * (.35 + .65 * l / 6.2))) for i, l in enumerate(length) if i % 3 == 0],
                              c=[(0, (*tint, 0)), (6, (*tint, much)), (len(ks) - 1, (*tint, much)), (len(ks) + 8, (*tint, 0))]))
    for far, wide in ((1.2, .8), (2.3, .9), (3.4, 1.), (4.5, 1.), (5.6, .8)):
        b.lights += L.wake(lambda k: (lambda o, d: o + d * far)(*blade(min(max(k, 2 * c2 - 2), 2 * r - 1))), 2 * c2 + 1, 2 * r - 1, 1, wide, PALE, 18, 1.)
    hilt = b.at(grip, 2 * a + 30, point[1])
    b.lights += [Piece(L.star, 2 * a + 12, 38, p=[(k, blade(2 * a + 12 + k)[0]) for k in (0, 10, 20, 30, 36)], s=[(0, .4), (10, 2.6), (20, 1.8), (30, 2.6), (38, 1.2)], c=[(0, (*PALE, 0)), (8, (1, 1, 1, 1.7)), (34, (*PALE, 1.5)), (38, (*PALE, 0))], face=1, near=.5),
                 Piece(L.glow, 2 * a + 12, 38, p=[(0, hilt)], s=[(0, .6), (12, 2.2), (38, 3.)], c=[(0, (*BLUE, 0)), (10, (*BLUE, 1.)), (38, (*BLUE, .4))], face=1)]
    for j in range(5):
        b.lights += L.orbit(2 * a + 12 + 6 * j, hilt, .9 + .25 * j, ((20, 60), (-50, 10), (70, -20), (-15, -65), (40, 35))[j], 80 * j, 320, 24, BLUE, 1.2)
    for j in range(16):                                                                    # light gathers in it
        g_ = np.random.default_rng(160 + j)
        o = unit(g_.normal(size=3)) * g_.uniform(1.4, 2.6)
        b.lights.append(Piece(L.shard, 2 * a + 8 + 2 * j, 16, p=[(0, hilt + o), (16, hilt)], s=[(0, .09), (16, .03)], r=[(0, 360 * g_.uniform(size=3)), (16, 360 * g_.uniform(size=3))], c=[(0, (1, 1.3, 1.6, 0)), (5, (1.4, 1.7, 2, 1.4)), (16, (1.6, 1.8, 2, 1))]))
    b.sound(2 * a, 1800042), b.sound(2 * a + 12, 1800043), b.sound(2 * a + 16, 1800081), b.sound(2 * a + 30, 1800043)

    # the blow: all turns white, and as it clears the foe is thrown off and breaks up in light; he rises alone
    T, open_ = 2 * r, 2 * r + 38
    past, on = np.array((-.55, 0, 2.3)), way(-13)
    b.play(r, r + 9, '720C', 21, .3, [(r, ground)], yaw, ('great',)).play(r + 9, n, '463A', 4, .45, [(r + 9, past)], -13, ('sword',))
    b.camera(r, r + 9, [(r, over + right * 4. + back * 1.9 + (0, .3, 0))], [(r, (.3, .5, -.4))], [(r, 70)], [(r, .25)])
    b.camera(r + 9, n, [(r + 9, past + on * 2.6 + (1.25, .1, 0)), (n, past + on * 1.9 + (.5, .42, 0))], [(r + 9, past + (.7, .55, 0)), (n, past + (.3, .42, 0))], [(r + 9, 66), (n, 54)], [(r + 13, .07)])
    b.hit(T, 'LIMIT_ATK10')
    b.lights += L.screen(b, T - 3, 16, 1.6) + L.blind(b, T - 1, 4, 24, 4, (r + 4, r + 8)) + L.blind(b, T + 12, 4, 14, 34, (r + 10, n - 1)) + L.flash(T, chest, 3., PALE, 24, 2.) + L.hoop(T, fire, 7.5, 44) + L.hoop(T + 6, fire, 5., 44, BLUE)
    b.lights += L.hoop(open_ - 4, chest, 6., 34, PALE, False) + [x for i in range(9) for x in L.line(open_ - 4 + i % 3, chest, 40. * i, 4., .6, BLUE, 12, 0)]
    b.lights.append(Piece(L.beam, T, 66, p=[(0, fire + (0, 7.2, 0))], s=[(0, (.4, 7.6, 1)), (8, (2.4, 7.6, 1)), (34, (1.5, 7.6, 1)), (66, (.1, 7.6, 1))], c=[(0, (1, 1, 1, 1.8)), (20, (*PALE, 1.4)), (40, (*BLUE, .7)), (66, (*BLUE, 0))], face=2))
    b.lights += L.shards(T + 4, chest, 24 if full else 12, 6., .11, 180, (0, 1., 0), 70) + L.shards(open_, chest, 34 if full else 16, 5., .10, 181, way(yaw, .9), 60)
    b.lights += [x for j in range(5) for x in L.shards(open_ + 8 * j, past + way(80. * j, 0) * 1.1 + (0, 1.7, 0), 10 if full else 5, .7, .085, 190 + j, (0, -.8, 0), 96)]
    b.ranged += [{'start': hits[12] + 8, 'end': T, 'op': 'slow_foe_exburst', 'speed': {'f': .4}}, {'start': T + 1, 'end': open_, 'op': 'slow_foe_exburst', 'speed': {'f': .12}}, {'start': open_, 'end': open_ + 6, 'op': 'hit_window', 'hit': 'NCT_BURST_Z', 'group': 7}, {'start': open_, 'end': 65535, 'op': 'exburst_free_victim'}]
    b.keyed += [{'frame': open_ + 34, 'op': 'fade_foe_out', 'ticks': 20, 'floor_percent': 0}, {'frame': 2, 'op': 'caption', 'image': 1, 'args': [0]}]
    for k, x in ((T - 8, 1800001), (T, 1800003), (T, 1800025), (T + 1, 1800027), (T + 2, 1800029), (open_, 1800003), (open_, 1800025)):
        b.sound(k, x)
    b.lights += L.flash(0, q + (0, .3, -.6), 1.8, PALE, 26, 0.) + L.screen(b, 0, 12, 1.) + L.shards(0, q + (0, .4, -.3), 30, 2.6, .055, 200, None, 80)
    glow = b.at('r_hand', 10)
    b.lights += [Piece(L.star, 0, 2 * f('call') if not full else 2 * f('dive'), p=[(0, glow)], s=[(0, 1.4), (20, .8), (40, .5)], c=[(0, (*PALE, 1.4)), (30, (*BLUE, .9)), (2 * long['stand'] - 2, (*BLUE, .2))], face=1, near=.2)]
    for j, y in enumerate((.5, .1, .8)):
        b.lights += L.line(4 + 9 * j, q + (0, y, -1.2), 0, 6., .7, BLUE, 26, 0.)
    b.sound(0, 1800043), b.sound(2, 1800054)
    b.voice(8, 1810014), b.voice(2 * a + 10, 1810035), b.voice(2 * n - 60, 1810039)
    b.trails += ['sword', 'great']
    return b


def one_button(seq):
    """012's sprites of a burst's prompt have a box for a row of buttons: one that fits the hand and a single button"""
    at = lambda *v: struct.pack('<%dh' % len(v), *v)
    for old, new in (((-85, 0, -75, 35), (-38, 0, -28, 35)), ((-75, 0, 75, 35), (-28, 0, 28, 35)), ((75, 0, 85, 35), (28, 0, 38, 35)),       # the box, round x 240
                     ((175, 192), (205, 192)), ((179, 192), (209, 192)), ((225, 204), (258, 204))):                                           # the hand (it pushes 4 dots), the first button
        if at(*old) not in seq:
            raise ValueError('not the sprites of a burst prompt')
        seq = seq.replace(at(*old), at(*new))
    return seq


def number(script, after):
    """the motion of a script: Bartz's as far as they go, then behind the model's last"""
    scripts = [CALL, CAGE, *(x for k in range(ROUNDS) for x in (PROMPT + 2 * k, STRIKE + 2 * k)), PERFECT, NORMAL]
    old = [71, 72, 73, 74, 75, 76, 77]
    if script == PERFECT:
        return OLD[PERFECT]
    rest = [s for s in scripts if s != PERFECT]
    i = rest.index(script)
    return old[i] if i < len(old) else after + i - len(old)


def write(nt, disc, f, mod, built, fast=False):
    """mod: the fighter's source folder (its moveset is the one of the package), built: the package. Both get the burst"""
    import charmod_objx as co
    import nt_fighter
    import mess_text
    from dfx.retarget import with_motions
    from .body import Character
    code = f['code']
    mv, obj = os.path.join(mod, 'moveset', 'p_' + code), os.path.join(built, 'install', 'obj')
    rj, wj = lambda p: json.load(open(os.path.join(mv, p))), lambda p, v: co.wj(os.path.join(mv, p), v)
    S = Stage(nt, disc, f['recipe'], os.path.join(obj, 'p_%s_1p.gmo' % code))
    names = {}
    for r in rj('motion_map.json')['rows']:
        m = S.ch.motions[r['motion']] if r['motion'] < len(S.ch.motions) else None
        if m is not None and r['script'] >= 10000:
            names.setdefault(r['script'], r['motion'])
    from . import moves, poses
    M = moves.Moves.of(nt, f['nt'])
    pack = poses.clip_names(nt.read('character/p_%s/p_%s_mot_00.gapk' % (f['nt'], f['nt'])))
    heard = {pack[k]: rj('timelines/%03d.json' % names[s]) for s, k, _ in M.scripts if s in names}
    section = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_effe_' in x))
    data = open(section, 'rb').read()
    if b'NCT_BURST_' in data:                                             # (its sounds are of banks that are renamed at the end, and motions and effects would come twice)
        raise ValueError('%s has its burst: start from the state before it' % code)
    maker = fx.Maker(data)
    L = Lights(maker, nt, S, f['nt'])
    B = beats(S, L, heard, code)

    models = [x for x in ('1p', '2p', '3p')[:1 if fast else 3] if os.path.exists(os.path.join(obj, 'p_%s_%s.gmo' % (code, x)))]
    after = len(Character.load(open(os.path.join(obj, 'p_%s_1p.gmo' % code), 'rb').read()).motions)
    at = {s: number(s, after) for s in B}
    made = {at[s]: b.motion('_nb%d' % s) for s, b in B.items()}
    away = Beat(S, 41)                                                    # back in the arena he falls as NT has him fall; 012's own events for it stay
    away.play(0, 41, '021A', 0, .5, [(0, (0, 1.2, -.1)), (40, (0, 1.2, .05))], 0, ('sword',))
    away.cam[:] = np.eye(4)
    made[LEAVE] = away.motion('_809A')
    V, I = rj('motion_map.json'), rj('timelines/index.json')
    V['rows'] = sorted([r for r in V['rows'] if r['script'] not in {*OLD, *B}] + [{'script': s, 'motion': k, 'phase': 0} for s, k in at.items()], key=lambda r: r['script'])
    for s, k in at.items():
        wj('timelines/%03d.json' % k, B[s].timeline(k))
    back = rj('timelines/%03d.json' % LEAVE)
    back['keyed'] = [{'frame': 0, 'op': 'fade_foe_in', 'ticks': 0}] + [e for e in back['keyed'] if e['op'] != 'fade_foe_in']
    wj('timelines/%03d.json' % LEAVE, back)
    I['files'] = sorted({*I['files'], *('timelines/%03d.json' % k for k in at.values())})
    wj('motion_map.json', V), wj('timelines/index.json', I)
    H = rj('hits.json')
    like = next(h for h in H['hits'] if h['name'] == 'LIMIT_ATK02')
    end = {**next(h for h in H['hits'] if h['name'] == 'LIMIT_ATK11'), 'kb_forward': .4, 'kb_up': 1.}         # (thrown off, up and away)
    H['hits'] = [h for h in H['hits'] if not h['name'].startswith('NCT_BURST')] + [
        {**(end if n == 'Z' else like), 'id': '0x%04X' % (HIT + i), 'name': 'NCT_BURST_' + n, 'power': p, 'reaction': r} for i, (n, p, r) in enumerate((('A', 5, 0), ('B', 8, 4), ('C', 16, 4), ('S', 1, 0), ('T', 1, 4), ('N', 0, 4), ('Z', 0, 4)))]
    wj('hits.json', H)

    maker.unbind({'_80%dA' % k for k in range(1, 9)})
    bands = {}
    for w in WEAPONS:
        tip, foot = S.blade(w)
        bands[w] = maker.trail('NCT_TRAIL_' + w.upper(), tip, foot, (.55, .85, 1., .85), (.15, .4, 1., 0.), 10 if w != 'great' else 12, maker.picture(np.dstack([np.linspace(.15, 1, 32)[None, :, None] ** 1.5 * np.ones((32, 1, 3)), np.ones((32, 32))])) if w == 'sword' else None)
    count, blur = 0, next(e.name_index for e in maker.fep.effects() if e.name.endswith('_HP_BLUR_LEAF_0'))      # (012's own: the picture streams out from a place for a moment)
    for s, b in B.items():
        for i in range(0, len(b.lights), PIECES):                     # (a package holds 128 effects, whatever their size)
            maker.bind(maker.effect('NCT_BURST_%d_%d' % (s, i // PIECES), b.lights[i:i + PIECES]), '_nb%d' % s, 'trans_include')
        for tick, place in b.blurs:
            maker.bind(blur, '_nb%d' % s, 'trans_include', delay=int(tick), at=place)
        for w in b.trails:
            maker.bind(bands[w], '_nb%d' % s, WEAPONS[w][0])
        count += len(b.lights)
    maker.belong('p_%s_1p' % code)
    data = maker.to_bytes()
    open(section, 'wb').write(data)

    text = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_text_' in x))
    d = open(text, 'rb').read()
    n, = struct.unpack_from('<I', d, 4)
    tables = [mess_text.records(d[a:a + z]) for a, z in zip(struct.unpack_from('<%dI' % n, d, 8), struct.unpack_from('<%dI' % n, d, 8 + 4 * n))]
    texts = [mess_text.build([nt_fighter.glyphs(x) for x in (NAME, FINISH, HELP)] + t[3:10] + [nt_fighter.glyphs(EX_MODE)] + t[11:]) for t in tables]
    open(text, 'wb').write(b'mlng' + struct.pack('<%dI' % (1 + 2 * n), n, *(8 + 8 * n + sum(map(len, texts[:i])) for i in range(n)), *map(len, texts)) + b''.join(texts))

    sprites = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if x.endswith('_17.bin')))
    d = open(sprites, 'rb').read()
    open(sprites, 'wb').write(one_button(d))

    def put(path, data):                                                # (sets of mods share files by hard links)
        if os.path.exists(path):
            os.remove(path)
        open(path, 'wb').write(data)
    for x in models:
        path = os.path.join(obj, 'p_%s_%s.gmo' % (code, x))
        ch = Character.load(open(path, 'rb').read())
        Q = list(ch.motions)
        for k in sorted(made):
            Q[k:k + 1] = [made[k]]
        put(path, with_motions(ch, Q))
    path = os.path.join(obj, 'p_%s.objx' % code)
    from charmod_fep import package_id, rebase
    own = package_id(open(path, 'rb').read())                           # (the package's effects have a number of their own, charmod_fep.py)
    new = co.pack(mv)
    put(path, new if package_id(new) == own else rebase(new, own))
    print('EX Burst: %d pieces of light, effects %d KB, moveset %d KB, motions %s' % (count, len(data) >> 10, len(new) >> 10, at))
    return TOKEN


def main(argv):
    import charmod
    from . import fighters
    from .archive import NTArchive
    fast = '--fast' in argv
    nt_dir, disc_dir, mod, built = [a for a in argv if a != '--fast']
    f = fighters.FIGHTERS[os.path.basename(os.path.normpath(mod))]
    charmod.Disc.like = {f['code']: f['like'][0]}
    write(NTArchive(nt_dir), charmod.Disc(disc_dir), f, mod, built, fast)


if __name__ == '__main__':
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
    main(sys.argv[1:])
