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
from dataclasses import replace

import numpy as np

from . import effect_maker as fx
from . import glass
from .effect_maker import Piece

ROUNDS, FIRST, LAST = 4, 8, 64                                      # the presses, the ticks of a prompt in which one counts (runtime/nt_burst.cpp: 6 fewer each round)
TOKEN = 'ringburst=%d,%d,%d' % (ROUNDS, FIRST, LAST)
VOICES = 1810000                                                           # the voice bank of the fighter he is like (nt_fighter.own_banks gives him his own at the end)
CALL, CAGE, PROMPT, STRIKE, PERFECT, NORMAL = 8000, 8101, 8102, 8103, 8500, 8501
OLD = {8000: 71, 8101: 72, 8102: 73, 8103: 74, 8104: 75, 8105: 76, 8106: 77, 8500: 78}      # the motions of Bartz's burst, used again
LEAVE = 79                                                                                # its motion back in the arena (script 8600)
BLAST = 42                                                                                # frames of the end's burst of light before the picture goes to him
HOLD = 40                                                                                 # frames that last there, as every fighter's of 012
POSE, REST, SHOW = 165, 225, 50                                                           # the frames of NT's victory clip the finisher and then HOLD end at; how many frames of the finisher show it
DOWN = 16                                                                                 # ticks he falls there: a burst leaves him 1 m over where he stood, a landing would end the pose
NAME, FINISH, HELP = 'Armiger Unleashed', 'Legacy of the Lucii', "Press the lit weapon's direction!"
EX_MODE = 'Armiger!'                                                 # text 10, shown when EX Mode starts
ARMS, ARM_TRIANGLES = range(111, 136, 2), 1100                     # NT's meshes in e_fit100.gepk, how many triangles each keeps
FINAL = 45                                                          # what he says over the pose at the end ("Your reign is over!")
FIRST_CUT = {'sword': ('600A', 4, 22), 'lance': ('610A', 2, 22), 'great': ('620A', 9, 27), 'dagger': ('751A', 2, 24)}      # the blow before the one of a round: (clip, from, to)
WEAPONS = {'sword': ('r_wep6', 'wep7'), 'great': ('r_wep', 'wep0'), 'lance': ('r_wep1', 'wep1'), 'dagger': ('r_wep5', 'wep5'), 'dagger_l': ('l_wep4', 'wep14')}
HIT = 0x7F00                                                       # its hits' first number
LAG = 3                                                            # the body is seen so many ticks after the lights of the same moment
HEAD, TAIL = .75, .25                                               # where in the picture of a ribbon its young end lies, how much of it the fading rest takes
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


def flight(keys):
    """a smooth curve through [(tick, place)], quicker and slower as the ticks say -> way(tick) -> place"""
    from scipy.interpolate import CubicSpline, PchipInterpolator
    t, P = np.array([k for k, _ in keys], float), np.array([p for _, p in keys], float)
    s = np.r_[0, np.cumsum(np.sqrt(np.linalg.norm(np.diff(P, axis=0), axis=1)))]                     # (centripetal: no loops where two places are near each other)
    curve = CubicSpline(s, P, bc_type='natural')
    fine = np.linspace(0, s[-1], 60 * len(s))
    far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(curve(fine), axis=0), axis=1))]
    when = PchipInterpolator(t, np.interp(s, fine, far))
    return lambda k: curve(np.interp(float(when(np.clip(k, t[0], t[-1]))), far, fine))


def steered(way, k, roll=0., rest=None, since=0., soft=8.):
    """the turn of an arm whose point leads along its way; rest: how it stood before, left within `soft` ticks from `since` on"""
    from scipy.spatial.transform import Rotation
    d = way(k + .4) - way(k - .4)
    if np.linalg.norm(d) < 1e-6:
        return rest
    R = down_to(d, roll)
    if rest is None or k >= since + soft:
        return R
    A, B = Rotation.from_matrix(rest), Rotation.from_matrix(R)
    return (Rotation.from_rotvec((B * A.inv()).as_rotvec() * float(ease(k, since, since + soft))) * A).as_matrix()


class Stage:
    """the fighter's model with NT's clips on it"""

    def __init__(self, nt, disc, f, body):
        from . import moves, poses
        from .body import Character
        self.r = poses.retarget(nt, disc, f['recipe'], body)
        self.ch = self.r.ch
        self.N = {b.name: i for i, b in enumerate(self.ch.bones)}
        self.nt = moves.clips(nt, f)
        self.moves, self.clips, self.like = moves, {}, self.ch.motions[OLD[CALL]]
        self.clips['victory'] = next(m for m in Character.load(open(body, 'rb').read()).motions if m.name == 'NT__910A')      # (NT's own, scenes.py)

    def poses(self, clip, frames):
        from . import motion
        if clip not in self.clips:
            c, stand = self.nt[clip], self.nt['000A']
            h = [float(x._value(*x.bones[1]['pos'], 0)[1]) for x in (c, stand)]
            self.clips[clip] = self.moves.motion(self.r, c, self.ch.motions[0], h[1] if h[0] < .3 * h[1] and clip not in ('710A', '890A', '892A') else 0.)
        m = self.clips[clip]
        W = motion.poses(self.ch, m, np.clip(frames, 0, m.frame_end))
        if clip == 'victory':                                             # (there his hand is empty: the sword lies in it as ever)
            hand, sword = self.N['r_hand'], self.N[WEAPONS['sword'][0]]
            as_ever = self.poses('463A', [10])[0]
            W[:, sword] = W[:, hand] @ np.linalg.inv(as_ever[hand]) @ as_ever[sword]
        return W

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
        self.free, self.keyed, self.ranged, self.lights, self.blurs, self.later = {}, [], [], [], [], ()        # later: the ticks from which the lights are an effect of their own
        self.plain = []                                                   # (weapon, first frame, last + 1) without the trail of the blade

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

    def blend(self, k, n=4):
        """frames k..k+n-1 go over from the pose before k: where one clip follows another. Bone by bone, each in its parent (mixed in the world, limbs that turn far would fold up)"""
        from scipy.spatial.transform import Rotation, Slerp
        up = [b.parent for b in self.stage.ch.bones]
        local = lambda W: np.stack([np.linalg.inv(W[u]) @ W[i] if u >= 0 else W[i] for i, u in enumerate(up)])
        turn = lambda L: Rotation.from_matrix(L[:, :3, :3] / np.linalg.norm(L[:, :3, :3], axis=1)[:, None])
        A = local(self.W[k - 1])
        for j in range(n):
            x, B = (j + 1) / (n + 1), local(self.W[k + j])
            (ra, rb), L = (turn(A), turn(B)), (1 - x) * A + x * B
            for i, u in enumerate(up):                                      # (a parent comes before its children)
                L[i, :3, :3] = Slerp([0, 1], Rotation.concatenate([ra[i], rb[i]]))(x).as_matrix() * ((1 - x) * np.linalg.norm(A[i, :3, :3], axis=0) + x * np.linalg.norm(B[i, :3, :3], axis=0))
                self.W[k + j, i] = self.W[k + j, u] @ L[i] if u >= 0 else L[i]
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

    def line(self, tick, number):
        """a line of NT's, one of its recordings"""
        self.keyed.append({'frame': int(tick), 'op': '0x0243', 'args': list(self.stage.lines[number])})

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
        self.m, self.stage, self.sketch, self.double = maker, stage, False, None                    # sketch: no ribbons, whose meshes would stay in the package
        part = gepk.parts(nt.read('effect/e_%s.gepk' % code))
        pic = lambda n, w, h: small(g1t.decode(part[1], n), w, h)
        y, x = np.mgrid[-1:1:256j, -1:1:256j]
        d = np.hypot(x, y)
        grey = lambda v, tint=(1, 1, 1): np.dstack([np.clip(v, 0, 1)[..., None] * tint, np.ones(v.shape)])
        crystal, arms = royal_arms(nt, code)
        self.crystal = maker.picture(np.dstack([crystal, np.ones((256, 256))]).reshape(128, 2, 128, 2, 4).mean((1, 3)))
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
        F, self.clouds = np.array([(0, 1, 2), (0, 2, 3), (0, 3, 1), (4, 2, 1), (4, 3, 2), (4, 1, 3)]), []          # splinters fly off by the handful: each its own piece filled the package
        for k in range(4):
            from scipy.spatial.transform import Rotation
            g = np.random.default_rng(70 + k)
            to = np.array([unit(v) for v in g.normal(size=(6, 3))]) * g.uniform(.45, 1., (6, 1))
            P = np.concatenate([v + Rotation.random(random_state=10 * k + i).apply(s) * g.uniform(.05, .13) for i, v in enumerate(to)])
            self.clouds.append(self._solid(P, np.concatenate([F + 5 * i for i in range(6)]), 1.1, 1))
        self.arms = [(self._solid(P, T, .7, 1), np.ptp(P[:, 1])) for P, T in arms]
        self.white = maker.card(maker.picture(np.ones((8, 8, 4))))
        up, u = np.array((0., 1, 0)), np.linspace(-1, 1, 9)
        line = self.line_pic = maker.picture(grey(np.exp(-(y[::8, ::8] / .3) ** 2) + .5 * np.exp(-(y[::8, ::8] / .08) ** 2)))
        self.ray = self._strip(up * u[:, None] / 2, np.ones(9), 1 - abs(u), line)                               # (half over the next one, a row of them is an even line)
        v = np.linspace(0, 1, 41)                                                # (in one piece: between two ticks each piece is moved on by itself, and a quick one came apart)
        self.edge = self._strip(up * v[:, None], np.sqrt(np.clip(1.02 - v ** 3, 0, 1)), np.minimum(1, (1.04 - v) * 6), line)
        # a ribbon's picture runs along it: nothing before HEAD, then bright, narrower and in threads towards its old end. One ramp from blue to white (a picture has 256 colours)
        v, u = np.mgrid[-1:1:64j, 0:1:256j]
        old = np.clip((u - HEAD) / TAIL, 0, 1)
        on = np.clip((u - HEAD + .02) / .04, 0, 1) * (u < 1) * (1 - old) ** 1.3
        g, threads = np.random.default_rng(7), 0
        for _ in range(9):
            threads = threads + g.uniform(.35, .8) * np.exp(-((v - g.uniform(-.8, .8) * (1 - .55 * old)) / g.uniform(.025, .06)) ** 2) * np.clip(1.2 * np.sin(old * g.uniform(3, 9) + g.uniform(0, 6)) + .7, 0, 1)
        ramp = lambda x: np.dstack([np.clip(x, 0, 1) ** 2.2, np.clip(x, 0, 1) ** 1.35, np.clip(x, 0, 1), np.ones(x.shape)])
        rim = np.clip((1 - np.abs(v)) / .15, 0, 1)
        self.comet = maker.picture(ramp(on * rim * (1.15 * np.exp(-(v / (.05 + .30 * (1 - old))) ** 2) + .40 * np.exp(-(v / (.15 + .5 * (1 - old))) ** 2) + .5 * threads)))
        w = (v + 1) / 2                                                   # (a blade's: brightest at its point)
        self.cut = maker.picture(ramp(on * np.clip((1 - w) / .04, 0, 1) * np.clip((w - .25 * old) / .35, 0, 1) * (.12 + .55 * w ** 2 + 1.0 * np.exp(-((w - .93) / (.02 + .07 * (1 - old))) ** 2) + .45 * threads * w)))
        self.fans = []
        for k in range(3):
            g, P, C = np.random.default_rng(90 + k), [], []
            for j in range(11):
                a, near, much = 2 * np.pi * (j + g.uniform(-.4, .4)) / 11, g.uniform(.7, 1.), g.uniform(.4, 1)
                on, side = np.array((np.cos(a), .62 * np.sin(a), 0)), np.array((-np.sin(a), np.cos(a), 0)) * .006
                P += [on * near - .3 * side, on * near + .3 * side, on * (near + .45) - side, on * (near + .45) + side]
                C += [0, 0, much, much]
            T = np.concatenate([np.array([(0, 1, 2), (1, 3, 2)]) + 4 * j for j in range(11)])
            U, C = np.tile([(.5, 0), (.5, 1)], (22, 1)), np.c_[np.full((44, 3), 8 / 15), np.array(C) * 8 / 15]
            self.fans.append(maker.mesh(P, T, U[T], C[T], line))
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
        rays = [] if size < .5 else [Piece(self.star, t, life * .8, p=[(0, at)], s=[(0, 1.2 * size), (3, 3. * size), (life * .8, 3.4 * size)], c=[(0, c(1.6, .7)), (3, c(1.4, .5)), (life * .8, c(0))], face=1, near=near)]
        return rays + [Piece(self.glow, t, life, p=[(0, at)], s=[(0, .5 * size), (4, 1.5 * size), (life, 2. * size)], c=[(0, c(1.6, .8)), (3, c(1.3, .3)), (life, c(0))], face=1, near=near)]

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

    def ribbon(self, beat, way, t0, t1, wide=.13, tail=20, tint=(1, 1, 1), strength=1.6, light=None, rows=1, behind=0):
        """the light something leaves on its way, one band that follows the whole curve, `behind` ticks after it. way(tick) -> its place, or (blade) its foot and its point.
        light(tick) -> how bright it was there"""
        t0, t1, out = int(round(t0)), int(round(t1)), []
        if self.sketch:
            return out
        most = int(HEAD / TAIL * tail) - 1                                # (what the picture has room for before its young end)
        many = max(1, -(-(t1 - t0) // most))
        blade = np.shape(way(t0))[0] == 2
        for a, z in zip(*(lambda e: (e[:-1], e[1:]))(np.linspace(t0, t1, many + 1).round().astype(int))):
            ks = np.linspace(a, z, max(2, (6 if blade else 2) * (z - a)) + 1)
            Q = np.array([way(k) for k in ks], float)
            if not blade:                                                 # (points only where it bends)
                on = sorted({int(k) for k, _ in fx.thin(np.arange(len(ks)), Q, .006)} | set(range(0, len(ks), 6)) | {len(ks) - 1})
                ks, Q = ks[on], Q[on]
            mid = Q.mean(1) if blade else Q
            eye = np.array([beat.eye(min(k + tail / 4, 2 * beat.n - 1)) for k in ks])
            if not blade:                                                 # its broad side to the camera, without a flip
                near = np.array([way(k + .5) - way(k - .5) for k in ks])
                side = np.cross(near, eye - mid)
                for i in range(1, len(side)):
                    side[i] = side[i] if side[i] @ side[i - 1] >= 0 else -side[i]
                size = np.linalg.norm(side, axis=1)
                if size.max() < 1e-6:
                    continue
                side = np.array([side[i] if size[i] > 1e-6 else side[size.argmax()] for i in range(len(side))])
                side /= np.linalg.norm(side, axis=1, keepdims=True)
                soft = np.array([(side * np.exp(-((ks - k) / 2.) ** 2)[:, None]).sum(0) for k in ks])
                side = soft / np.linalg.norm(soft, axis=1, keepdims=True)
                Q = np.stack([mid - side * wide, mid + side * wide], 1)
            shine = np.array([light(k) if light else 1. for k in ks]) * np.clip((np.linalg.norm(eye - mid, axis=1) - 1.) / 1.2, 0, 1)
            shine = shine * np.clip((ks - t0) / 3, 0, 1)
            if shine.max() < .02:
                continue
            across = np.linspace(0, 1, rows + 1)
            P = (Q[:, :1] + (Q[:, 1:] - Q[:, :1]) * across[None, :, None]).reshape(-1, 3)
            U = np.stack(np.broadcast_arrays(HEAD - (ks - a)[:, None] * TAIL / tail, across[None]), -1).reshape(-1, 2)
            C = np.repeat(np.c_[np.full((len(ks), 3), 8 / 15), shine.clip(0, 1) * 8 / 15], rows + 1, 0)
            i = (np.arange(len(ks) - 1)[:, None] * (rows + 1) + np.arange(rows)).ravel()
            T = np.concatenate([np.c_[i, i + 1, i + rows + 1], np.c_[i + 1, i + rows + 2, i + rows + 1]])
            mesh = self.m.mesh(P, T, U[T], C[T], self.cut if blade else self.comet, pieces=int(np.ptp(P, axis=0).max() / (.4 if rows > 2 else 1.2)) + 1)
            out.append(Piece(mesh, a + behind, z - a + tail, c=[(0, (*tint, strength))], run=(TAIL / tail, 0)))
        return out

    def slashes(self, beat, weapon, a, z, tail, strength, grown, behind=LAG):
        """the band the light of the grown sword leaves between two frames. grown(tick) -> how long it is"""
        from scipy.interpolate import CubicSpline
        (tip, foot), f = self.stage.blade(weapon), np.arange(a, z)
        M = beat.W[a:z, self.stage.N[WEAPONS[weapon][0]]]
        lo, hi = ((M @ np.r_[x, 1])[:, :3] for x in (foot, tip))
        foot_, on = CubicSpline(2. * f, lo), CubicSpline(2. * f, (hi - lo) / np.linalg.norm(hi - lo, axis=1, keepdims=True))
        quick = lambda k: float(ease(np.linalg.norm(on(k, 1)) * 60, 1., 4.))
        return self.ribbon(beat, lambda k: np.array([foot_(k) + .15 * grown(k) * on(k), foot_(k) + grown(k) * on(k)]), 2 * a, 2 * (z - 1), tail=tail, strength=strength, light=quick, rows=12, behind=behind)

    def ghost(self, beat, frame, to=None, start=None, life=34):
        """where he leaves with a warp: he once more, in the threads of light of his other warps (move_lights.Doubles), in the pose he goes in. to: where he comes out; two fainter ones hang on the way"""
        if self.sketch or not self.double:
            return []
        from scipy.spatial.transform import Rotation
        at, start = beat.at('hip', 2 * frame), 2 * frame if start is None else start
        eye = beat.eye(start + 6) - at
        yaw = np.degrees(np.arctan2(eye[0], eye[2]))                      # (what shines on it are the rims the camera sees: it is made facing the camera and turned back)
        M = np.eye(4)
        M[:3, :3], M[:3, 3] = Rotation.from_euler('Y', yaw, degrees=True).as_matrix(), at
        mesh = self.double(np.linalg.inv(M) @ beat.W[frame])
        out = [Piece(mesh, start, life, p=[(0, at)], r=[(0, (0, yaw, 0))], s=[(0, 1.), (life // 2, (1, 1.03, 1)), (life, (.9, 1.2, .9))], c=[(0, (1.7, 1.7, 1.7, 1.8)), (6, (1, 1, 1, 1.4)), (life // 2, (1, 1, 1, 1.)), (life, (.8, .8, 1, 0))])]
        for x, much, k in ((.4, 1.1, 2), (.75, .75, 4)) if to is not None else ():
            p = at + x * (np.asarray(to) - at)
            out.append(Piece(mesh, start + k, 20, p=[(0, p), (20, p + .12 * (np.asarray(to) - at))], r=[(0, (0, yaw, 0))], c=[(0, (1.4, 1.4, 1.7, 0)), (3, (1.2, 1.2, 1.4, much)), (10, (1, 1, 1, .7 * much)), (20, (.8, .8, 1, 0))]))
        return out + self.shards(start + 8, at, 12, 1.2, int(frame), (0, 1., 0), 40)

    def crescent(self, beat, t, at, angle, size=1.4, tint=(1, 1, 1), strength=1.8, tail=13):
        """a cut through a place that no blade is seen to make: a curved band, quick"""
        M = beat.cam[min(int(t / 2), beat.n - 1), :3, :3]
        x, y = (unit(M[:, 0]) * c + unit(M[:, 1]) * s for c, s in ((np.cos(np.radians(angle)), np.sin(np.radians(angle))), (-np.sin(np.radians(angle)), np.cos(np.radians(angle)))))
        way = lambda k: np.asarray(at) + size * (x * np.sin((k - t) * .36) + y * .55 * (np.cos((k - t) * .36) - .75) - unit(M[:, 2]) * -.3)
        return self.ribbon(beat, way, t - 4, t + 5, .16 * size, tail, tint, strength)

    def rush(self, beat, t, many=18, life=9, tint=BLUE, seed=0, strength=.8):
        """the picture's rim streams past: lines from its middle outwards, before the camera, `many` in two fans"""
        out = []
        for j in range(2):
            t0, much = t + 2 * j, strength * (1, .75)[j] * many / 18
            cam = lambda k: beat.cam[min(int((t0 + k) / 2), beat.n - 1)]
            wide = 1.3 * np.tan(np.radians(np.linalg.norm(cam(0)[:3, 2]) / 2)) * 1.3
            out.append(Piece(self.fans[(seed + j) % 3], t0, life, p=[(k, cam(k)[:3, 3] - unit(cam(k)[:3, 2]) * 1.3) for k in range(0, life + 1, 3)], s=[(0, .9 * wide), (life, 1.35 * wide)],
                             c=[(0, (*tint, 0)), (2, (*tint, much)), (life, (*tint, 0))], face=1))
        return out

    def shards(self, t, at, many=8, speed=2.5, seed=0, toward=None, life=26):
        """splinters, six to a piece: they burst out from `at`, slow down and sink"""
        g, out = np.random.default_rng(seed), []
        for j in range(-(-many // 6)):
            n, far = int(life * g.uniform(.75, 1)), speed * life / 60 * g.uniform(.55, .85)
            on = np.zeros(3) if toward is None else unit(toward) * .7 * far
            a, w = g.uniform(0, 360, 3), g.uniform(-2.5, 2.5, 3)
            out.append(Piece(self.clouds[(seed + j) % 4], t, n, p=[(0, at), (n // 3, at + .6 * on), (n, at + on - (0, .00045 * n * n, 0))], r=[(0, a), (n, a + w * n)],
                             s=[(0, .12 * far), (n // 3, .65 * far), (n, far)], c=[(0, (1.6, 1.8, 1.98, 1.7)), (n // 2, (1.2, 1.5, 1.7, 1.3)), (n, (.7, 1, 1.3, 0))]))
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

    def explosion(self, beat, t, at, side, life):
        """light and crystal burst out of a place seen along -`side`, in three goes; the thirteen fly off in all directions, their light behind them"""
        out, g, side = [], np.random.default_rng(40), unit(side)
        x = unit(np.cross((0, 1., 0), side))
        for j, (k, off, size) in enumerate(((0, (0, 0, 0), 1.5), (12, x * 1.1 + (0, .7, 0), 1.), (24, -x * 1.2 + (0, .4, 0), 1.1))):
            q = at + off
            out += self.flash(t + k, q, 2.2 * size, PALE, 30, 1.5) + self.hoop(t + k, q, 7. * size, 30, (PALE, BLUE, PALE)[j], False) + self.shards(t + k, q, 30, 7. * size, 300 + 7 * j, (0, .5, 0), 60) + self.rush(beat, t + k, 26, 12, (PALE, BLUE)[j % 2], j)
            out.append(Piece(self.glow, t + k, 44, p=[(0, q)], s=[(0, .6 * size), (6, 3.4 * size), (44, 4.6 * size)], c=[(0, (1, 1, 1, 1.6)), (10, (*PALE, 1.1)), (26, (*BLUE, .55)), (44, (*BLUE, 0))], face=1, near=1.))
        for j in range(16):                                                                    # spikes of light, long and short
            a, k = 2 * np.pi * (j + g.uniform(-.3, .3)) / 16, 2 * (j % 5)
            d = x * np.cos(a) + np.array((0, np.sin(a), 0)) + side * g.uniform(-.25, .25)
            out.append(self.between(self.ray, t + k, at + .3 * d, at + g.uniform(2.6, 5.2) * d, g.uniform(.07, .16), (PALE, BLUE)[j % 2], 22 + j % 9, 1.9))
        ways = []
        for i in range(13):
            a = 2 * np.pi * i / 13 + .2
            d = unit(x * np.cos(a) + np.array((0, .85 * np.sin(a) + .25, 0)) + side * .35 * (-1) ** i)
            ways.append(flight([(t, at + .2 * d), (t + 10, at + 2.2 * d), (t + 30, at + 4.6 * d + (0, .3, 0)), (t + 62, at + 7. * d - (0, .2, 0))]))
        shown = lambda i, k: float(ease(k, t, t + 3) * (1 - ease(k, t + 36, t + 60))) * 1.7
        out += self.standing(beat, lambda i, k: (ways[i](k), steered(ways[i], k, .16 * k + i)), shown, size=1.2, glow=.4, upright=False, ticks=np.arange(t, t + 62, 2))
        for i in range(13):
            out += self.ribbon(beat, ways[i], t + 1, t + 40, .15, 18, light=lambda k: 1 - float(ease(k, t + 26, t + 40)), strength=1.3, behind=2)
        return [p for p in out if p.start < t + life - 8]

    def warp(self, t, at, way=None, size=1., seed=0):
        """he comes out of the light, or goes into it"""
        out = self.flash(t, at, .8 * size, BLUE, 14) + self.shards(t, at, 7, 2.2, seed, way)
        for k, (dy, l) in enumerate(((.5, 1.7), (.1, 2.4), (-.35, 1.9), (-.7, 1.2))):
            out += self.line(t + k, np.asarray(at) + (0, dy, 0), 0, l * size, .5, BLUE, 12)
        return out

    def strike(self, t, at, angle, size=1., seed=0, tint=PALE):
        return self.flash(t, at, .62 * size, tint, 13) + self.line(t, at, angle, 2.3 * size, 1.2, tint, 11) + self.shards(t, at, 6, 3.4 * size, seed, None, 20)

    def ready(self, at):
        """he takes the light while a press counts (the ring that closes is in the HUD: runtime/tagteam_hud.cpp `command`)"""
        mid, out = (FIRST + LAST) // 2, []
        out += [Piece(self.glow, FIRST - 2, LAST - FIRST + 4, p=[(0, at)], s=[(0, 1.0), (8, 1.6), (LAST - FIRST + 4, 1.)], c=[(0, (*GOLD, 0)), (7, (*GOLD, .75)), (LAST - FIRST + 4, (*GOLD, 0))], face=1, near=.9),
                Piece(self.star, mid - 6, 16, p=[(0, at)], s=[(0, 1.), (6, 3.2), (16, 1.6)], c=[(0, (*GOLD, 0)), (6, (1, 1, 1, 1.5)), (16, (*GOLD, 0))], face=1, near=1.1)]
        return out

    def standing(self, beat, way, shine=None, glow=.5, ticks=None, size=1.25, upright=True):
        """the 13 arms: way(i, tick) -> (place, turn), shine(i, tick) -> their light, 1 as they are. One that stands before the camera is left out"""
        t = np.arange(0, 2 * beat.n + 1, 2) if ticks is None else np.asarray(ticks)
        out = []
        for i, (mesh, tall) in enumerate(self.arms):
            P, R = map(np.array, zip(*(way(i, k) for k in t)))
            a = np.array([shine(i, k) if shine else 1. for k in t], float)
            E, V = np.array([beat.eye(k) for k in t]), np.array([-unit(beat.cam[min(int(k / 2), beat.n - 1), :3, 2]) for k in t])
            deep = ((P - E) * V).sum(1)
            aside = np.linalg.norm(P - E - deep[:, None] * V, axis=1)
            a = a * np.clip((aside / np.maximum(deep, .1) + np.maximum(deep - 4.2, 0) * .5 - .12) / .22, .0, 1) ** 2 * np.clip((deep - .9) / .8, 0, 1)
            on = np.flatnonzero(a > .01)
            if not len(on):
                continue
            j0, j1 = max(on[0] - 1, 0), min(on[-1] + 1, len(t) - 1)
            k, T0 = slice(j0, j1 + 1), t[j0]
            if j1 - j0 < 1:
                continue
            way_, turn, c = fx.thin(t[k] - T0, P[k], .02 if upright else .035), fx.thin(t[k] - T0, turns(R[k]), 2. if upright else 4.), fx.thin(t[k] - T0, a[k], .09)
            life = t[j1] - T0 + 1
            out.append(Piece(mesh, T0, life, p=way_, r=turn, s=[(0, size)], c=[(q, (*np.minimum(v[0] * np.array((1, 1.05, 1.1)), 1.98), 1)) if v[0] >= 1 else (q, (1, 1.05, 1.1, max(v[0], 0))) for q, v in c]))
            if glow:
                out.append(Piece(self.glow, T0, life, p=fx.thin(t[k] - T0, P[k], .08), s=[(0, (.42, .62 * tall * size, 1) if upright else .55)], c=[(q, (*BLUE, glow * max(v[0], 0))) for q, v in fx.thin(t[k] - T0, a[k], .25)], face=1))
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

    # the lead-in, all black but for the two: three cuts through the foe, each lets the light in through a slit; back in his place the sword goes up and thirteen blades of light come
    # through the black round him; it breaks, and they are there. The wall hangs in the world where the camera first looks (glass.py): until it is gone the camera keeps its heading
    points, over = 56, 78                                                                  # frames: he points; the lead-in ends, and with it the game's help for the presses (it comes 125 ticks before): the first press follows at once
    b = out[CALL] = Beat(S, over)
    b.W[:] = S.poses('000A', [0])[0]
    b.W[:, :, :3, 3] += AWAY
    u0, tip = 66, S.blade('sword')[0]                                                      # (the tick the sword goes up at)
    eye, aim, fov = np.array((-6.9, .3, -2.65)), np.array((0, .3, -2.65)), 53
    b.camera(0, points, [(0, eye), (points, eye + (.5, 0, -.25))], [(0, aim), (points, aim + (0, 0, -.25))], [(0, fov), (points, fov)],
             [(10.5, .05), (19, .05), (27, .09), (45, .1)])
    b.play(0, 7, '600A', 0, [(0, 0), (7, 4)], [(0, home)], 0, ('sword',))
    cuts = ((8, 14, (0, 0, 1.), 0., 21, 18), (16, 22, (0, 0, -1.), .1, 37, -31))
    for i, (fa, fz, u, up, k, turn) in enumerate(cuts):                                       # past him, there and back
        u, side = np.array(u), np.array((-.5, up, 0))
        b.play(fa, fz, '630A', 0, [(fa, 5), (fz, 14)], [(fa, chest + side - 2.1 * u), (fz, chest + side + 2.1 * u)], 0 if u[2] > 0 else 180, ('sword',))
        b.lights += L.warp(2 * fa, chest + side - 2.1 * u, u, .8, 10 + i) + L.ghost(b, fz - 1, start=2 * fz, life=22)
    b.play(24, 28, '650A', 0, [(24, 10.8), (28, 12)], [(24, (-.35, 1.7, -1.1)), (28, (-.35, .1, -1.1))], 0, ('sword',)).play(28, 32, '650C', 0, [(28, 0), (32, 4)], [(28, (-.35, 0, -1.1))], 0, ('sword',))
    b.lights += L.ghost(b, 6, start=14) + L.warp(14, home, (0, 0, 1.), 1., 9) + L.warp(48, (-.35, 1.7, -1.1), None, .9, 12) + L.ghost(b, 31, start=64, life=24)
    for i, (k, turn) in enumerate(((21, 18), (37, -31), (55, 82))):
        far = 2.6 * np.array((0, np.sin(np.radians(turn)), np.cos(np.radians(turn))))
        b.lights += L.strike(k, chest + (-.3, 0, 0), turn, 1.1 + .3 * (i == 2), 14 + i) + [L.between(L.ray, k, chest - far * 1.3 + (.6, 0, 0), chest + far * 1.3 + (.6, 0, 0), .12, PALE, 14, 1.8)]
        b.hit(k, 'NCT_BURST_T' if i == 2 else 'NCT_BURST_S')
        for n in (1800003, 1800006, *((1800025,) if i == 2 else ())):
            b.sound(k, n)
    for k in (14, 32, 48, u0):
        b.sound(k, 1800042)

    b.play(33, points, '890A', 0, [(33, 1), (45, 10), (points, 13)], [(33, home)], 0, ('sword',))
    b.lights += L.warp(u0, home, None, 1.2, 17)

    def rise(i, k):
        x = ease(k, 24 + 1.2 * i, 42 + 1.2 * i)
        p, a = spin(i, .25 + .010 * k - 1.5 * (1 - x), 1.75 - .9 * (1 - x))                      # (they come up round him in a spiral)
        return home + p + (0, -2.6 * (1 - x) + .3 + .08 * np.sin(k / 20 + i), 0), Rotation.from_euler('Y', a).as_matrix()
    came = lambda i, k: rise(i, k - u0)
    top = b.at(WEAPONS['sword'][0], u0 + 26, tip)
    goes = u0 + 30                                                                         # the wall breaks
    blades = [(u0 + 2 + 2 * ((5 * i) % 13), 2 * np.pi * (2 * i + .5) / 26) for i in range(13)]
    for k, a in blades:
        at = home + (0, .1, 0) + np.array((0, np.sin(a), np.cos(a))) * 2.2 + (.4, 0, 0)
        b.lights += L.flash(k, at, .42, PALE, 14) + [L.between(L.ray, k, at - .28 * (at - home), at + .4 * (at - home), .07, BLUE, 16, 1.5)]
        b.sound(k, 1800037 + (k // 2) % 2)
    b.lights += L.flash(goes - 6, top, 1.5, BLUE, 26) + L.screen(b, goes - 1, 18, 1., PALE) + L.shards(goes, home + (0, .3, 0), 20, 3.6, 1, (0, .6, 0), 50) + L.hoop(goes - 1, home + (0, .1, 0), 6., 26, PALE, False)
    b.lights += L.hoop(goes, home + (0, -.9, 0), 4.5, 34) + L.hoop(goes + 6, home + (0, -.9, 0), 3., 34, BLUE)
    for i in range(13):
        b.lights += L.flash(u0 + 31 + 1.2 * i, came(i, u0 + 31 + 1.2 * i)[0], .3, BLUE, 12)
    b.lights.append(Piece(L.beam, goes - 2, 60, p=[(0, home + (0, 2.6, 0))], s=[(0, (.3, 4, 1)), (8, (1.5, 4, 1)), (60, (.7, 4, 1))], c=[(0, (*PALE, 0)), (5, (*PALE, 1.)), (30, (*BLUE, .45)), (60, (*BLUE, 0))], face=2))
    b.line(u0 + 4, 70), b.sound(goes, 1800043), b.sound(goes, 1800003), b.sound(goes, 1800025), b.sound(goes + 12, 1800054)
    b.later = (u0,)

    # the wall itself: the places as the first picture shows them
    on = lambda p: glass.DISTANCE * np.array((p[2] - eye[2], p[1] - eye[1])) / (p[0] - eye[0])
    foe, him = on(chest), on(home + (0, .1, 0))
    b.wall = glass.wall((28, 16), him, [(21, glass.slit(foe + (-1., 0), 18, 24, .55)), (37, glass.slit(foe + (-1.5, .2), -31, 22, .6)), (55, glass.slit(foe, 82, 17, .7))]
                        + [(k, glass.slit(him + 5.6 * np.array((np.cos(a), np.sin(a))), np.degrees(a), 4.6, .5)) for k, a in blades], goes, goes + 68)                                             # (gone when the first weapon lights up)

    # he points: they cross over and stand round the foe. All but its end is part of the lead-in
    ends = (eye + (.5, 0, -.25), (-6.4, 1.2, -4.4)), (aim + (0, 0, -.25), (0, .1, -1.3)), (fov, 58)
    last = Beat(S, 29)                                                                     # (as one piece, cut in two below)
    last.play(0, 3, '890A', 0, [(0, 13), (3, 14)], [(0, home)], 0, ('sword',)).play(3, 29, '892A', 0, [(3, 9), (10, 19), (20, 26), (29, 29)], [(3, home)], 0, ('sword',)).blend(3, 4)
    last.camera(0, 29, *([(0, x), (29, y)] for x, y in ends))
    cut = over - points
    b.W[points:], b.cam[points:], b.held[points:] = last.W[:cut], last.cam[:cut], last.held[:cut]
    turn0 = .35

    def cross(i, k):
        """the way over: k ticks after he begins to point"""
        x = float(ease(k, 12 + 1.3 * i, 36 + 1.3 * i))
        (p, R), (q, Q) = came(i, 2 * points + k), round_foe(i, k, turn0 + .006 * k)
        lean = Rotation.from_matrix(down_to((0, -.35, 1), .0))
        w = np.sin(np.pi * x)
        base = Rotation.from_matrix(R) if x < .5 else Rotation.from_matrix(Q)
        tilt = (lean * base.inv()).as_rotvec() * min(1, 1.25 * w)
        return near(p, q, x) + (1.5 * w * (-1) ** i, 1.1 * w * (1 if i % 2 else .3), 0), (Rotation.from_rotvec(tilt) * base).as_matrix()
    bright = lambda i, k: 1 + 1.3 * np.exp(-((k - 24 - 1.3 * i) / 7) ** 2)
    p0 = 2 * points
    b.lights += L.standing(b, lambda i, k: cross(i, k - p0), lambda i, k: float(ease(k - u0, 24 + 1.2 * i, 34 + 1.2 * i)) * (bright(i, k - p0) + 1.2 * np.exp(-((k - u0 - 37 - 1.2 * i) / 5) ** 2)))
    for i in range(13):
        k = p0 + 15 + 1.3 * i
        b.lights += L.ribbon(b, lambda k: cross(i, k - p0)[0], k - 3, k + 22, .10, 18, light=lambda x: float(ease(x, k - 3, k + 6) * (1 - ease(x, k + 14, k + 22))))
    b.lights += L.flash(p0 + 16, b.at(WEAPONS['sword'][0], p0 + 18, S.blade('sword')[0]), .8, PALE, 16)
    b.line(p0 + 14, 40), b.sound(p0 + 14, 1800001), b.sound(p0 + 18, 1800037), b.sound(p0 + 30, 1800038)

    b = out[CAGE] = Beat(S, 29 - cut)
    b.W[:], b.cam[:], b.held[:] = last.W[cut:], last.cam[cut:], last.held[cut:]
    b.lights += L.standing(b, lambda i, k: cross(i, k + 2 * cut), lambda i, k: bright(i, k + 2 * cut)) + L.hoop(0, chest + (0, -1, 0), 4.6, 18)
    b.lights += [x for i in range(13) for x in L.flash(max(0, 37 + 1.3 * i - 2 * cut), round_foe(i, 0, turn0 + .2)[0], .28, BLUE, 12)]
    b.sound(0, 1800054)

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

        b = out[PROMPT + 2 * n] = Beat(S, 37)                                # he is never still: out of the warp he turns over into his place, the arm comes to his hand in a cut, he winds up
        gate, spot, cut = p * (far + .8) + (0, up + 2.3, 0), p * far + (0, up, 0), FIRST_CUT[w]
        b.play(0, 11, '850C', 0, [(0, 2), (11, 15)], [(0, gate), (6, near(gate, spot, .6)), (11, spot)], yaw)
        b.play(11, 25, cut[0], 0, [(11, cut[1]), (25, cut[2])], [(11, spot), (25, p * (far - .06) + (0, up, 0))], yaw, held)
        b.play(25, 37, clip, 0, [(25, c0), (37, c1)], [(25, p * (far - .06) + (0, up, 0)), (37, p * (far - .12) + (0, up, 0))], yaw, held)
        b.blend(11, 3).blend(25, 4)
        for x in held:                                                    # (until it is drawn it waits in his hand, too small to see: from where the hidden ones are it would fly through the picture)
            b.free[x] = lambda i, b=b, hand=S.N[WEAPONS[x][0][0] + '_hand']: b.W[i, hand] @ np.diag((.001, .001, .001, 1.)) if i < 11 else None
        drawn = b.at(WEAPONS[w][0], 24, .5 * (S.blade(w)[0] + S.blade(w)[1]))
        b.lights += L.flash(22, drawn, .7, BLUE, 12) + L.shards(22, drawn, 6, 1.8, 20 + n, None, 30)
        b.sound(22, 1800037)
        b.camera(0, 37, [(0, world(far + 2.9, 2.5, .55 + .5 * cam['low'])), (37, world(far + 2.5, 2.2, .45 + .45 * cam['low']))], [(0, world(far - .9, .1, -.3)), (37, world(far - .8, .1, -.3))], [(0, 58), (37, 55)])
        hip = b.at('hip', 52) + (0, .12, 0)
        b.lights += L.standing(b, lambda i, k: round_foe(i, k, turn + .006 * k), glow=.4) + L.warp(0, gate, -p, 1., 10 + n) + L.ready(hip)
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
        b.lights += L.ghost(b, 0, b.at('hip', 12))

    for script, full in ((PERFECT, True), (NORMAL, False)):
        L.sketch = True
        first = legacy(S, L, heard, full)
        L.sketch = False
        out[script] = legacy(S, L, heard, full, first)
        L.sketch = False
    return out


def legacy(S, L, heard, full, seen=None):
    """the end, after FFXV's Legacy of the Lucii: he stands before the thirteen, they dive at the foe and he after them; a cut from above; bands of light round the foe; he calls the arms
    together, they strike as one; the sword grows to a pillar of light and comes down. full: all of it (every round hit); else without what lies between the first dive and the call, and no
    Bravery hits. seen: the same from a first go, for lights that need the camera of a later part"""
    from scipy.spatial.transform import Rotation
    names = ('stand', 'dive', 'dash', 'above', 'land', 'light', 'call', 'strike', 'glow', 'raise', 'fall', 'rest')
    long = dict(zip(names, (46, 30, 10, 12, 18, 48, 18, 20, 12, 24, 11, BLAST + SHOW) if full else (22, 0, 0, 0, 0, 0, 18, 20, 12, 24, 11, BLAST + SHOW)))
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
    b.play(a, z, '460A', 0, [(a, 16 if full else 28), (z - 16, 36), (z - 6, 46), (z, 54)], [(a, q)], 0)        # his arms fly open as they light up (he in the left third: the numbers of the last blow still hang in the middle)
    b.camera(a, z, [(a, q + (.5, .22, 1.75)), (z, q + (.45, .85, 3.3))], [(a, q + (.45, .32, 0)), (z, q + (.8, .42, 0))], [(a, 50), (z, 58)], [(a, .06)])

    def lying(i, k):
        turn = 27.7 * i + 20 + .35 * k
        p = q + way(turn) * [2.1, 2.7, 2.35, 3.0][i % 4] + (0, [.15, .95, .5, 1.45, -.25][i % 5] + .05 * np.sin(k / 17 + i), 0)
        return p, down_to(way(turn, .12 * np.sin(i * 2.)), np.radians(.9 * k + 50 * i))
    lit = lambda i, k: 1 + .8 * np.exp(-((k - 6 - 5 * i) / 6) ** 2)

    order = lambda i: (i * 5) % 13

    def dive(i, start):
        """from where they lie up and out, round in a curve, through the foe and on, up behind him. -> its way, the tick it is in him"""
        p0, s = lying(i, start)[0], (-1) ** i
        out_, aim = unit((p0 - q) * (1, 0, 1)), np.array((.22 * np.sin(i * 2.4), [-.1, .3, .65][i % 3], 0))
        side = np.array((s * (1.5 + .35 * (i % 4)), .9 + .5 * (i % 3), 0))
        return flight([(start, p0), (start + 9, p0 + .8 * out_ + (0, .9 + .2 * (i % 3), -.3)), (start + 16, .55 * p0 + .45 * aim + side), (start + 20, .2 * p0 + .8 * aim + .75 * side), (start + 24, aim),
                       (start + 30, aim + (-1.7 * s, -.35 + .3 * (i % 3), 1.1)), (start + 44, aim + (-3.4 * s, 1.1 + .6 * (i % 3), 1.2))]), start + 24
    if full:
        # over his shoulder: they rise, tip over and dive at the foe in streaks; he goes after them as light
        a, z = f('dive'), end('dive')
        b.play(a, z, '892A', 0, [(a, 8), (a + 12, 19), (z, 30)], [(a, q)], 0)                 # he sends them: the arm goes out as they tip over
        b.camera(a, z, [(a, q + (-1.7, .55, -3.1)), (z, q + (-1.25, .35, -2.1))], [(a, (1.3, .55, 0)), (z, (.9, .3, 0))], [(a, 56), (z, 52)])
        go = lambda i: t('dive', 2 + 2 * order(i))
        ways = [dive(i, go(i)) for i in range(13)]
        dark = lambda i, k: lit(i, k) * (1 - float(ease(k, go(i) + 34, go(i) + 44)))
        b.lights += L.standing(b, lambda i, k: lying(i, k) if k <= go(i) else (ways[i][0](k), steered(ways[i][0], k, .10 * (k - go(i)) + i, lying(i, go(i))[1], go(i), 12)), dark, glow=.35, upright=False,
                               ticks=np.r_[np.arange(0, t('dive'), 2), np.arange(t('dive'), t('dash', 20))])
        for i, (path, k) in enumerate(ways):
            b.lights += L.ribbon(b, path, go(i) + 3, go(i) + 43, .17, 20, light=lambda k: float(ease(k, go(i) + 3, go(i) + 14) * (1 - ease(k, go(i) + 34, go(i) + 43))), strength=1.3, behind=2)
            b.lights += L.flash(k, path(k), .24, PALE, 9) + L.shards(k, path(k), 3, 3., 20 + i, path(k + 1) - path(k), 26)
            b.sound(go(i) + 6, (1800037, 1800017, 1800038)[i % 3]), b.sound(k, 1800006)
            if order(i) in (1, 5, 9):
                b.hit(k, 'NCT_BURST_N')
        b.lights += L.warp(t('dash', -5), q, (0, 0, 1), 1.5, 21) + L.screen(b, t('dash', -4), 10, .7, PALE)

        a, z = f('dash'), end('dash')
        b.play(a, a + 6, '850B', 1, .8, [(a, q), (a + 6, (0, .1, -1.0))], 0, ('sword',))
        b.camera(a, z, [(a, (-1.15, .5, -6.6)), (z, (-1.3, .65, -3.4))], [(a, (.5, .3, 0)), (z, (.2, .3, 0))], [(a, 64), (z, 74)], [(a + 4, .08), (a + 7, .08)])
        crystal(2 * a, 2 * a + 12)
        b.lights += L.ghost(b, a, (0, .1, -1.0))
        for j in range(5):                                                                # (the light he goes as)
            s = (-1) ** j * (.35 + .12 * j)
            b.lights += L.ribbon(b, flight([(2 * a - 4 + j, q + (.1 * s, .5 - .25 * j, 0)), (2 * a + 3 + j, .5 * q + (s, .3 - .1 * j, 0)), (2 * a + 9 + j, (.1 * s, .5 - .25 * j, .4))]), 2 * a - 4 + j, 2 * a + 9 + j, .08, 12)
        b.lights += L.rush(b, 2 * a, 22, 12, BLUE, 3) + L.rush(b, 2 * a + 8, 18, 12, PALE, 4)
        for j, (k, turn) in enumerate(((7, 24), (13, -38))):
            b.lights += L.strike(2 * a + k, chest + (0, .1 * j, -.25), turn, 1.1, 40 + j) + L.crescent(b, 2 * a + k, chest, turn, 1.5)
            b.hit(2 * a + k, 'NCT_BURST_S'), b.blurs.append((2 * a + k, chest))
        b.heard(heard['850B'], 2 * a, 0, 30)

        # high over the foe the sword takes the light, and he comes down with it
        a, z = f('above'), end('above')
        p, yaw = np.array((.35, .45, -1.25)), -15
        b.play(a, z, '650A', 0, [(a, 10.6), (a + 5, 11.7), (z, 12)], [(a, p), (a + 5, p + (0, .75, 0)), (z, p + (0, .9, 0))], yaw, ('sword',))
        b.camera(a, z, [(a, (-1.5, 5.2, -4.3)), (z, (-1.3, 4.9, -3.9))], [(a, (.15, 1.7, -.5)), (z, (.15, 1.6, -.45))], [(a, 58), (z, 56)])
        crystal(2 * a, 2 * a + 60)
        b.lights += L.ghost(b, a - 1, start=2 * a)
        top = b.at(WEAPONS['sword'][0], 2 * a + 11, tip)
        b.lights += L.warp(2 * a, b.at('hip', 2 * a), None, 1., 22) + L.flash(2 * a + 9, top, 1.3, BLUE, 18) + L.hoop(2 * a + 7, top, 1.5, 16) + L.hoop(2 * a + 11, top - (0, .3, 0), 1.1, 14, BLUE) + L.line(2 * a + 10, top, 0, 5., .8, BLUE, 16)
        b.sound(2 * a, 1800042), b.sound(2 * a + 8, 1800043)
        b.heard(heard['650A'], 2 * a + 8, 0, 20)

        a, z = f('land'), end('land')
        p = np.array((.28, 0, -1.05))
        b.play(a, a + 2, '650A', 12, .5, [(a, p + (0, .1, 0)), (a + 2, p)], yaw, ('sword',)).play(a + 2, z, '650C', 0, [(a + 2, 0), (a + 8, 2), (z, 8)], [(a + 2, p)], yaw, ('sword',))
        b.camera(a, z, [(a, (-2.9, -.25, -2.3)), (z, (-2.6, -.35, -2.05))], [(a, (.1, .3, -.55)), (z, (.1, -.05, -.6))], [(a, 60), (z, 54)], [(a + 1, .2), (a + 4, .08)])
        cut = np.array((.1, 0, -.35))
        b.lights += L.ghost(b, a - 1, p, start=2 * a)
        for j, (much, wide) in enumerate(((1.9, .22), (1.5, .6))):
            b.lights += beam(L.ray, 2 * a, cut + (.55, 4.2, -.3), cut + (-.35, -2.6, .15), wide, PALE, 26 + 6 * j, much)
        b.lights += L.screen(b, 2 * a + 1, 8, .55, PALE) + L.strike(2 * a + 2, chest + (0, .1, -.2), 80, 1.6, 60) + L.shards(2 * a + 2, cut + (0, -.7, 0), 18, 4.4, 61, (0, .8, 0), 44)
        b.lights += L.rush(b, 2 * a + 2, 20, 12, BLUE, 5)
        for j, (k, y) in enumerate(((9, -.35), (15, .35), (20, .02), (24, .65))):
            b.lights += L.line(2 * a + k, cut + (0, y, 0), 0, 9., .55, BLUE, 16)
        b.hit(2 * a + 2, 'NCT_BURST_T'), b.blurs.append((2 * a + 2, cut))
        b.heard(heard['650C'], 2 * a, 0, 30), b.sound(2 * a + 1, 1800003), b.sound(2 * a + 2, 1800006), b.sound(2 * a + 2, 1800025)
        b.ranged.append({'start': 2 * a + 4, 'end': 2 * a + 26, 'op': 'slow_foe_exburst', 'speed': {'f': .25}})
        b.lights += L.warp(2 * z - 7, p + (0, -.4, 0), None, 1.3, 62) + L.ghost(b, z - 1, start=2 * z - 3, life=44)

        # the arms themselves circle the foe, each with its light behind it; five of them on ways that lead through him
        a, z = f('light'), end('light')
        b.camera(a, z, [(a + k, 6.0 * way(200 + 62 * float(ease(k, 0, 48))) * (1 - .08 * k / 48) + (0, .15 + .9 * k / 48, 0)) for k in range(0, 49, 2)], [(a, chest)], [(a, 52), (z, 58)],
                 [(a + k, .09) for k in (6, 14, 21, 28, 35)])
        blows = ((12, 20), (28, -50), (42, 65), (56, -15), (70, 35))
        tilts = ((8, 62), (24, -14), (-18, -48), (-30, 22), (58, 10), (12, 34), (-62, -12), (38, -30), (-10, 14), (70, 30), (-42, -52), (16, -70), (-24, 40))

        def circling(i):
            T, s, size = Rotation.from_euler('XZ', tilts[i], degrees=True).as_matrix(), (-1) ** i, 1.75 + .22 * (i % 5)
            if i < len(blows):
                x = lambda k: s * (k - 2 * a - blows[i][0]) * 2 * np.pi / 58
                return lambda k: chest + T @ np.array((2.7 * np.sin(x(k)), .25 * np.sin(x(k)), 1.5 * np.sin(2 * x(k))))
            x = lambda k: 2.4 * i + s * (k - 2 * a) * 2 * np.pi / (44 + 3 * (i % 4))
            return lambda k: chest + T @ np.array((size * np.cos(x(k)), 0, size * np.sin(x(k))))
        ways = [circling(i) for i in range(13)]
        shown = lambda i, k: float(ease(k, 2 * a - 1 + i, 2 * a + 8 + i) * (1 - ease(k, 2 * z - 7, 2 * z - 1)))
        b.lights += L.standing(b, lambda i, k: (ways[i](k), steered(ways[i], k, .06 * k + i)), lambda i, k: 1.8 * shown(i, k), size=1.4, glow=.35, upright=False, ticks=np.arange(2 * a, 2 * z))
        for i in range(13):
            b.lights += L.ribbon(b, ways[i], 2 * a + i, 2 * z - 2, .15, 19, light=lambda k: shown(i, k), strength=1.2, behind=2)
            b.sound(2 * a + 2 + 6 * i, (1800042, 1800001, 1800038)[i % 3])
        for j, (k, turn) in enumerate(blows):
            d = ways[j](2 * a + k + 1) - ways[j](2 * a + k)
            b.lights += L.strike(2 * a + k, chest, turn, 1.1, 70 + j) + [L.between(L.bolts[j % 3], 2 * a + k, chest - 2.4 * unit(d), chest + 2.4 * unit(d), .035, BLUE, 26, 1.7)]
            b.lights += L.rush(b, 2 * a + k, 16, 10, BLUE if j % 2 else PALE, 80 + j) + L.shards(2 * a + k, chest, 7, 4.2, 90 + j, d, 30)
            b.blurs += [(2 * a + k, chest)] * (j % 2)
            u, fa = unit(d), a + (k - 5) // 2                                               # he is in every one of the five blows: out of the light, a cut past the foe, gone again
            aside = .55 * unit(np.cross((0, 1., 0), u)) + (0, .1, 0)
            b.play(fa, fa + 6, '630A', 0, [(fa, 5), (fa + 6, 14)], [(fa, chest + aside - 2.2 * u), (fa + 6, chest + aside + 2.2 * u)], np.degrees(np.arctan2(u[0], u[2])), ('sword',),
                   float(np.clip(-np.degrees(np.arcsin(u[1])), -35, 35)))
            b.lights += L.warp(2 * fa, chest + aside - 2.2 * u, None, .8, 160 + j) + (L.ghost(b, fa + 5, start=2 * fa + 12, life=22) if j % 2 == 0 else [])
            b.hit(2 * a + k, 'NCT_BURST_T' if j in (1, 4) else 'NCT_BURST_S'), b.sound(2 * a + k, 1800006), b.sound(2 * a + k, 1800003)

    # from above: he is gone, the thirteen lie round the foe, all points at him
    a, m, z, g = f('call'), f('strike'), end('strike'), f('glow')
    if not full:
        b.lights += L.standing(b, lying, lambda i, k: lit(i, k) * (1 - float(ease(k, 2 * a - 1, 2 * a))), glow=.35, upright=False, ticks=np.arange(0, 2 * a + 1, 2)) + L.ghost(b, a - 1, start=2 * a - 4) + L.warp(2 * a - 6, q, None, 1.2, 100)
    b.camera(a, z, [(a, (.35, 4.6, -6.0)), (m, (.2, 3.8, -5.3)), (z, (.2, 3.4, -4.9))], [(a, (0, .1, 0)), (z, (0, .15, 0))], [(a, 60), (z, 55)], [(m + 10 + k, .05) for k in (0, 2, 4, 6)])
    b.sound(2 * a + 3, 1800042), b.sound(2 * a + 12, 1800043), b.sound(2 * a + 24, 1800054)
    if full:                                                                              # (what is left of the light he was)
        b.lights += L.shards(2 * a, chest, 20, 3., 110, None, 60)

    fly = lambda i: 2 * m + 5 + [0, 7, 3, 10, 5, 12, 1, 8, 4, 11, 2, 9, 6][i]
    struck = [chest + .16 * way(27.7 * i, 1.5 * np.sin(i * 1.9)) for i in range(13)]

    def waiting(i, k):
        s = k - 2 * a
        turn = 27.7 * i + .22 * s
        out_ = 2.45 + .9 * (1 - float(ease(s, 0, 20))) + L.arms[i][1] * 1.25 / 2 * .35
        p0 = chest + way(turn) * out_ + (0, [.05, .55, .3, .8][i % 4] + .06 * np.sin(k / 15 + i), 0)
        return p0, down_to(unit(struck[i] - p0), np.radians(2.2 * s + 40 * i))
    into = 15                                                                             # (ticks from its place into the foe)

    def strike(i):
        """back and aside, round in a curve, through the foe and out on his other side"""
        k, s = fly(i), (-1) ** i
        p0 = waiting(i, k)[0]
        out_ = unit((p0 - chest) * (1, 0, 1))
        side = s * np.cross((0, 1., 0), out_)
        return flight([(k, p0), (k + 6, p0 + .45 * out_ + .75 * side + (0, .25, 0)), (k + 11, chest + 1.35 * out_ + 1.15 * side + (0, .35, 0)), (k + into, struck[i]),
                       (k + 20, chest - 1.5 * out_ - .75 * side + (0, .1, 0)), (k + 35, chest - 2.9 * out_ - 2.3 * side + (0, .9 + .3 * (i % 3), 0))])
    ways = [strike(i) for i in range(13)]
    shown = lambda i, k: float(ease(k, 2 * a + 1 + .7 * i, 2 * a + 11 + .7 * i)) * (1 + 1.2 * np.exp(-((k - 2 * a - 10 - 1.8 * i) / 6) ** 2)) * (1 - float(ease(k, fly(i) + 27, fly(i) + 35)))
    b.lights += L.standing(b, lambda i, k: waiting(i, k) if k <= fly(i) else (ways[i](k), steered(ways[i], k, .12 * (k - fly(i)), waiting(i, fly(i))[1], fly(i), 8)), shown, glow=.35, upright=False,
                           ticks=np.arange(2 * a, fly(3) + 40))
    hits = sorted(fly(i) + into for i in range(13))
    for i in range(13):
        k, d = fly(i) + into, ways[i](fly(i) + into + 1) - ways[i](fly(i) + into)
        b.lights += L.ribbon(b, ways[i], fly(i) + 2, fly(i) + 33, .19, 18, light=lambda k: float(ease(k, fly(i) + 2, fly(i) + 10) * (1 - ease(k, fly(i) + 25, fly(i) + 33))), strength=1.3, behind=2)
        b.lights += L.flash(k, struck[i], .45, PALE, 12) + L.shards(k, struck[i], 3, 3.2, 120 + i, d, 24)
        b.sound(fly(i) + 4, (1800037, 1800017, 1800038)[i % 3]), b.sound(k, 1800006)
    for j, k in enumerate((hits[2], hits[5], hits[8], hits[12])):
        b.hit(k, ('NCT_BURST_T' if j == 3 else 'NCT_BURST_S') if full else 'NCT_BURST_N')
    b.lights += L.rush(b, hits[0], 22, 14, BLUE, 130) + L.rush(b, hits[7], 22, 14, PALE, 131) + L.screen(b, hits[12], 8, .45, PALE) + L.strike(hits[12], chest, 15, 1.8, 132) + L.hoop(hits[12], chest, 4.5, 24, PALE, False)
    b.blurs += [(hits[2], chest), (hits[12], chest), (2 * f('rest') - 1, chest)]
    b.ranged.append({'start': 2 * a, 'end': hits[0], 'op': 'slow_foe_exburst', 'speed': {'f': .3}})

    # cold fire under the foe
    fire = np.array((0, floor + .05, 0))
    rise = f('raise')
    for j in range(20):
        d = way(51 * j + 9 * (j % 3)) * (.25 + .11 * (j % 5))
        b.lights += [L.between(L.bolts[j % 3], 2 * g - 2 + (j * 5) % 26, fire + d * .5, fire + d * 1.5 + (0, .7 + .35 * (j % 4), 0), .12, BLUE if j % 2 else PALE, 22, 2.)]
    b.lights += [Piece(L.floor_ring, 2 * g, 56, p=[(0, fire)], s=[(0, .3), (20, 1.7), (56, 2.1)], c=[(0, (*BLUE, 0)), (8, (*BLUE, 1.6)), (56, (*BLUE, 0))]),
                 Piece(L.glow, 2 * g, 60, p=[(0, fire + (0, .15, 0))], s=[(0, (.6, .3, 1)), (14, (2.2, 1., 1)), (60, (2.6, .7, 1))], c=[(0, (*BLUE, 0)), (10, (*BLUE, 1.2)), (60, (*BLUE, 0))], face=1)]
    b.sound(2 * g, 1800029)

    # over the foe with the great sword up: it grows to a pillar of light
    a, c2, r = rise, f('fall'), f('rest')
    over, yaw = np.array((1.05, .75, -1.45)), -36
    ground = over * (1, 0, 1) + (0, .42, 0)
    back, right = -way(yaw), way(yaw + 90)
    b.play(a, c2, '720C', 0, [(a, 8), (a + 7, 11.5), (c2 - 3, 13.4), (c2, 14)], [(a, over)], yaw, ('great',)).play(c2, r, '720C', 14, .43, [(c2, over), (r, ground)], yaw, ('great',))
    L.sketch = L.sketch or not full                                                     # (both ends share the lights from here on, write())
    b.camera(g, a, [(g, (.2, 3.4, -4.9)), (a, (.5, 3.9, -5.2))], [(g, (0, .15, 0)), (a, (.4, .9, -.6))], [(g, 55), (a, 56)])
    high = over + right * 4.3 + back * 1.5 + (0, 1.3, 0)                              # (from the side: the pillar goes back over him and never through the camera)
    b.camera(a, c2, [(a, high + right * .5), (c2, high + right * 1.6)], [(a, over + (0, .35, 0) - back * .5), (c2, over + (0, .9, 0) + back * .3)], [(a, 58), (c2, 64)], [(c2 - 6, .02), (c2 - 3, .03)])
    b.camera(c2, r, [(c2, high + right * 1.6), (r, over + right * 7. + back * .4 + (0, .5, 0))], [(c2, over + (0, .9, 0) + back * .3), (r, (.3, .9, .3))], [(c2, 64), (r, 62)], [(r - 2, .15)])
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
    late = LAG + 1                                                                        # (in the effect an event starts a light is seen a tick sooner than in the motion's own)
    for wide, much, tint in ((.10, 2., np.ones(3)), (.24, 1.5, PALE), (.5, .8, BLUE)):
        b.lights.append(Piece(L.edge, ks[0] + late, len(ks) + 8, p=fx.thin(ks - ks[0], P, .02), r=fx.thin(ks - ks[0], R, 1.), s=[(i, (wide * (.35 + .65 * l / 6.2), l, wide * (.35 + .65 * l / 6.2))) for i, l in enumerate(length) if i % 3 == 0],
                              c=[(0, (*tint, 0)), (6, (*tint, much)), (len(ks) - 1, (*tint, much)), (len(ks) + 8, (*tint, 0))]))
    b.lights += L.slashes(b, 'great', c2 - 1, r, 16, 1.6, grown, late)
    b.plain.append(('great', a, n))                                                       # (the pillar has its band: the blade's own small one would lie beside it)
    hilt = b.at(grip, 2 * a + 30, point[1])
    b.lights += [Piece(L.star, 2 * a + 12, 38, p=[(k, blade(2 * a + 12 + k)[0]) for k in (0, 10, 20, 30, 36)], s=[(0, .4), (10, 2.6), (20, 1.8), (30, 2.6), (38, 1.2)], c=[(0, (*PALE, 0)), (8, (1, 1, 1, 1.7)), (34, (*PALE, 1.5)), (38, (*PALE, 0))], face=1, near=.5),
                 Piece(L.glow, 2 * a + 12, 38, p=[(0, hilt)], s=[(0, .6), (12, 2.2), (38, 3.)], c=[(0, (*BLUE, 0)), (10, (*BLUE, 1.)), (38, (*BLUE, .4))], face=1)]

    def joining(i):
        """round the sword and into it"""
        T, k0 = Rotation.from_euler('XZ', (70 * np.sin(i * 1.7), 60 * np.cos(i * 2.3)), degrees=True).as_matrix(), 2 * a + 1 + i
        x = lambda k: float(np.clip((k - k0) / 25, 0, 1))
        return k0, lambda k: hilt + T @ np.array((np.cos(2.4 * i + 7. * x(k) ** 1.5), 0, np.sin(2.4 * i + 7. * x(k) ** 1.5))) * (.12 + (2.3 + .15 * (i % 4)) * (1 - x(k) ** 1.7))
    ways = [joining(i) for i in range(13)]
    shown = lambda i, k: float(ease(k, ways[i][0], ways[i][0] + 7) * (1 - ease(k, ways[i][0] + 20, ways[i][0] + 25)))
    b.lights += L.standing(b, lambda i, k: (ways[i][1](k), steered(ways[i][1], np.clip(k, ways[i][0] + 2, ways[i][0] + 24), i)), shown, glow=.35, upright=False, ticks=np.arange(2 * a, 2 * a + 40))
    for i, (k0, path) in enumerate(ways):
        b.lights += L.ribbon(b, path, k0 + 1, k0 + 24, .08, 15, light=lambda k: float(ease(k, k0, k0 + 7)), strength=1.1, behind=1) + L.flash(k0 + 24, hilt, .3, BLUE, 9)
    for j in range(16):                                                                    # light gathers in it
        g_ = np.random.default_rng(160 + j)
        o = unit(g_.normal(size=3)) * g_.uniform(1.4, 2.6)
        b.lights.append(Piece(L.shard, 2 * a + 8 + 2 * j, 16, p=[(0, hilt + o), (16, hilt)], s=[(0, .09), (16, .03)], r=[(0, 360 * g_.uniform(size=3)), (16, 360 * g_.uniform(size=3))], c=[(0, (1, 1.3, 1.6, 0)), (5, (1.4, 1.7, 2, 1.4)), (16, (1.6, 1.8, 2, 1))]))
    b.sound(2 * a, 1800042), b.sound(2 * a + 12, 1800043), b.sound(2 * a + 16, 1800081), b.sound(2 * a + 30, 1800043)

    # the blow throws the foe off at once and all the light he took breaks out of the place he was in, after the end of FFXV's Armiger Unleashed; he rises alone when it is over
    T, e = 2 * r, r + BLAST
    past, on = np.array((-.55, 0, 2.3)), way(-13)
    b.play(r, e, '720C', 0, [(r, 18.7), (r + 8, 21), (e, 23)], [(r, ground)], yaw, ('great',)).play(e, e + 8, 'victory', 113, .4, [(e, past)], -48).play(e + 8, e + 10, 'victory', 116.2, .4, [(e + 8, past)], -48, ('sword',))
    gone = e + 24                                                                          # his victory: the arm sweeps out and the sword goes from it as light, then the hand on his hip
    b.play(e + 10, gone, 'victory', 117, 1., [(e + 10, past)], -48, ('sword',)).play(gone, n, 'victory', 0, [(gone, 131), (n, POSE)], [(gone, past)], -48)
    b.plain.append(('sword', gone - 10, n))                                               # (a band still fading when the blade goes would be drawn out to where the blade is hidden)
    b.lights += beam(L.ray, 2 * gone - 2, b.at(WEAPONS['sword'][0], 2 * gone - 2, S.blade('sword')[1]), b.at(WEAPONS['sword'][0], 2 * gone - 2, tip), .22, PALE, 18, 1.8)
    for j in range(6):
        b.lights += L.shards(2 * gone - 2, b.at(WEAPONS['sword'][0], 2 * gone - 2, tip * (j + .5) / 6), 5, .9, 220 + j, (-.5, .5, 0), 48)
    b.sound(2 * gone - 3, 1800042)
    see, mid = over + right * 7. + back * .4 + (0, .5, 0), np.array((.3, .9, .3))
    b.camera(r, e, [(r, see), (r + 7, see + right * .3), (e, see + right * 1.9 + (0, .5, 0))], [(r, mid), (e, mid + (0, .45, 0))], [(r, 62), (e, 66)], [(r, .3), (r + 5, .12), (r + 11, .14), (r + 18, .08)])
    b.camera(e, n, [(e, past + on * 3.1 + (1.3, -.35, 0)), (e + 18, past + on * 2.9 + (1.1, -.1, 0)), (e + 36, past + on * 2.5 + (.5, .1, 0)), (n, past + on * 2.35 + (.4, .12, 0))], [(e, past + (.6, .3, 0)), (e + 18, past + (.5, .2, 0)), (e + 36, past + (.1, .12, 0)), (n, past + (.08, .14, 0))], [(e, 62), (e + 36, 52), (n, 51)])
    b.hit(T, 'LIMIT_ATK10')
    b.lights += L.screen(b, T - 3, 14, 1.6) + L.blind(b, T - 1, 3, 5, 9, (r, r + 8)) + L.flash(T, chest, 3.4, PALE, 30, 2.) + L.hoop(T, fire, 9., 44) + L.hoop(T + 6, fire, 6., 44, BLUE)
    b.lights.append(Piece(L.beam, T, 80, p=[(0, fire + (0, 7.2, 0))], s=[(0, (.4, 7.6, 1)), (8, (2.8, 7.6, 1)), (44, (1.7, 7.6, 1)), (80, (.1, 7.6, 1))], c=[(0, (1, 1, 1, 1.8)), (24, (*PALE, 1.4)), (50, (*BLUE, .7)), (80, (*BLUE, 0))], face=2))
    b.lights += L.explosion(b, T + 4, chest, right, 2 * e - T - 4)
    b.lights += L.blind(b, 2 * e - 7, 5, 1, 1, (e - 4, e - 1)) + L.blind(b, 2 * e, 1, 6, 26, (e, n - 1))
    b.lights += [x for j in range(5) for x in L.shards(2 * e + 6 * j, past + way(80. * j, 0) * 1.1 + (0, 1.7, 0), 10, .7, 190 + j, (0, -.8, 0), 68)]
    b.ranged += [{'start': hits[12] + 8, 'end': T, 'op': 'slow_foe_exburst', 'speed': {'f': .4}}, {'start': T + 1, 'end': T + 7, 'op': 'hit_window', 'hit': 'NCT_BURST_Z', 'group': 7}, {'start': T + 1, 'end': 65535, 'op': 'exburst_free_victim'}]
    b.keyed += [{'frame': 2 * e - 14, 'op': 'fade_foe_out', 'ticks': 12, 'floor_percent': 0}, {'frame': 2, 'op': 'caption', 'image': 1, 'args': [0]}]
    for k, x in ((T - 8, 1800001), (T, 1800003), (T, 1800025), (T + 1, 1800027), (T + 2, 1800029), (T + 10, 1800025), (T + 22, 1800003), (T + 34, 1800029)):
        b.sound(k, x)
    b.lights += L.flash(0, q + (0, .3, -.6), 1.8, PALE, 26, 0.) + L.screen(b, 0, 12, 1.) + L.shards(0, q + (0, .4, -.3), 30, 2.6, 200, None, 80)
    glow = [(k, b.at('r_hand', k)) for k in range(0, 2 * (f('call') if not full else f('dive')), 4)]
    b.lights += [Piece(L.star, 0, 2 * f('call') if not full else 2 * f('dive'), p=glow, s=[(0, 1.4), (20, .8), (40, .5)], c=[(0, (*PALE, 1.4)), (30, (*BLUE, .9)), (2 * long['stand'] - 2, (*BLUE, .2))], face=1, near=.2)]
    for j, y in enumerate((.5, .1, .8)):
        b.lights += L.line(4 + 9 * j, q + (0, y, -1.2), 0, 6., .7, BLUE, 26, 0.)
    b.later = (2 * rise, 2 * e)
    b.sound(0, 1800043), b.sound(2, 1800054)
    b.line(8, 42), b.line(2 * a + 10, 43), b.line(2 * e + 24, FINAL)
    return b


def bands(beat, bits):
    """the trails a blade in his hand leaves (move_lights.py made them; bits: slot -> number), while it is quick; begun anew where he warps or the picture cuts"""
    S, out = beat.stage, []
    hip = beat.W[:, S.N['hip'], :3, 3]
    cut = np.r_[True, np.linalg.norm(np.diff(hip, axis=0), axis=1) > .4] | np.r_[True, np.linalg.norm(np.diff(beat.cam[:, :3, 3], axis=0), axis=1) > 1.]
    for i, (w, (bone, _)) in enumerate(WEAPONS.items()):
        tip = (beat.W[:, S.N[bone]] @ np.r_[S.blade(w)[0], 1])[:, :3]
        there = np.array([w in h for h in beat.held])
        fast = np.r_[0, np.linalg.norm(np.diff(tip, axis=0), axis=1)] * 30 > 5
        on = there & (np.convolve(fast, np.ones(7), 'same') > 0)          # (from three frames before to three after)
        for _, a, z in (x for x in beat.plain if x[0] == w):
            on[a:z] = False
        new = np.r_[True, there[1:] != there[:-1]] | cut
        for part in np.split(np.arange(beat.n), np.flatnonzero(new)[1:]):
            on[part[:3 if part[0] == 0 else 1]] = False                                           # (a band begun in the frame he arrives in would reach across the whole way)
            on[part[-2:]] = False                                         # (nor one that runs up to the frame he leaves in: between the two the blade is drawn half way there, and a band lasts a tick longer)
            k = part[on[part]]
            for run in np.split(k, np.flatnonzero(np.diff(k) > 1) + 1):
                run = run[run < beat.n - 7]                               # (what is left of it would hang in the next script's picture)
                if len(run) > 2:
                    out += [{'start': int(2 * run[0]), 'end': int(2 * run[-1] + 2), 'op': 'bone_effect', 'slot': 2 * i + j, 'record': 9999, 'record_bit': bits[2 * i + j], 'scale': 0} for j in (0, 1) if 2 * i + j in bits]
    return out


def doubles(maker, S, built, code, sides=1200):
    """-> f(the worlds of his bones) -> the mesh of him in threads of light"""
    from types import SimpleNamespace
    from scipy.spatial import cKDTree
    from .crystal import DRAW
    from .move_lights import Doubles
    from .thin import thinned
    D = Doubles(maker, S, built, code, S.N[DRAW])
    P, T = thinned(D.P, D.T, sides)                                       # (there are many in the burst, and the effects of a fighter have 8 MB)
    D.P, D.T, D.W = P, T, D.W[cKDTree(D.P).query(P)[1]]

    def mesh(W):
        D.S = SimpleNamespace(poses=lambda *_: W[None])
        return D.mesh(None, 0)
    return mesh


def without_burst(motions):
    """a model's motions less what an earlier build of the burst put after them"""
    motions = list(motions)
    while motions and motions[-1].name.startswith('_nb'):
        motions.pop()
    return motions


def with_burst(motions, made):
    """a model's motions with those of the burst (made: number -> motion) in their places"""
    Q = without_burst(motions)
    for k in sorted(made):
        if k > len(Q):
            raise ValueError('motion %d would come after only %d' % (k, len(Q)))
        Q[k:k + 1] = [made[k]]
    names = [m.name for m in Q]
    twice = {m.name for m in made.values() if names.count(m.name) > 1}
    if twice:
        raise ValueError('motions twice in a model, the game would start none of their effects: %s' % sorted(twice))
    return Q


def lines(slots):
    """slots: 'lines' of nt_contacts.json, [slot of the voice bank, NT's bank, line + recording * TAKE, ..] -> {line: (the first recording's number, how many)}"""
    from .move_sounds import TAKE
    at, out = {i: x for i, _, x, *_ in slots}, {}
    for i, x in sorted(at.items()):
        if x < TAKE and x not in out:
            n = 1
            while at.get(i + n) == x + n * TAKE:
                n += 1
            out[x] = VOICES + i, n
    return out


def at_centre(maker, number, place=(0, 0, 0)):
    """an effect that an event starts by its number: it plays at a place seen from where the burst has its middle, not on the fighter -> the number"""
    r = maker.pack.fepa.records[maker.pack.fepa.records_for_id(number)[0]]
    struct.pack_into('<3f', r, 0, *place)
    struct.pack_into('<I', r, 0x7C, 0x100)                             # (as Maker.bind has it: the bone's place and turn)
    r[0x88:0xC8] = b'own'.ljust(32, b'\0') + b'trans_include'.ljust(32, b'\0')      # (without a model's name it is on no bone; belong() puts in his)
    return number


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
    S = Stage(nt, disc, f, os.path.join(obj, 'p_%s_1p.gmo' % code))
    names = {}
    for r in rj('motion_map.json')['rows']:
        m = S.ch.motions[r['motion']] if r['motion'] < len(S.ch.motions) else None
        if m is not None and r['script'] >= 10000:
            names.setdefault(r['script'], r['motion'])
    from . import moves
    M = moves.Moves.of(nt, f['nt'], f.get('own', ()))
    pack = list(S.nt)
    heard = {pack[k]: rj('timelines/%03d.json' % names[s]) for s, k, _ in M.scripts if s in names}
    section = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_effe_' in x))
    data = open(section, 'rb').read()
    if b'NCT_BURST_' in data:                                             # (its sounds are of banks that are renamed at the end, and motions and effects would come twice)
        raise ValueError('%s has its burst: start from the state before it' % code)
    maker = fx.Maker(data)
    F, used = maker.fep, {maker.pack.fepa.rec_effect(i) for i in range(len(maker.pack.fepa.records))}
    blocks = {e.index: {id(x) for x in F.effect_blocks(e.index)} for e in F.effects()}
    maker.spare += [e.index for e in F.effects() if e.name_index not in used and e.index not in (maker.like, maker.trails)
                    and not any(blocks[e.index] & b for i, b in blocks.items() if i != e.index)]                         # (places nothing plays any more and that share nothing)
    print('places free: %d of 128 and %d nothing plays' % (128 - len(blocks), len(maker.spare)))
    S.lines = lines(json.load(open(os.path.join(mod, 'nt_contacts.json')))['lines'])
    L = Lights(maker, nt, S, f['nt'])
    L.double = doubles(maker, S, built, code)
    B = beats(S, L, heard, code)

    bits = {e['slot']: e['record_bit'] for x in rj('timelines/index.json')['files'] for e in rj(x)['ranged'] if e['op'] == 'bone_effect' and e.get('record') == 9999}
    for b in B.values():
        b.ranged += bands(b, bits)
    models = [x for x in ('1p', '2p', '3p')[:1 if fast else 3] if os.path.exists(os.path.join(obj, 'p_%s_%s.gmo' % (code, x)))]
    after = len(without_burst(Character.load(open(os.path.join(obj, 'p_%s_1p.gmo' % code), 'rb').read()).motions))
    at = {s: number(s, after) for s in B}
    made = {at[s]: b.motion('_nb%d' % s) for s, b in B.items()}
    away = Beat(S, HOLD)                                                  # back in the arena the pose he ended in goes on, his feet on the ground
    away.play(0, HOLD, 'victory', 0, [(0, POSE), (HOLD, REST)], [(0, (0, .88, 0))], 0)                                                            # (he stops 7 cm over the ground)
    away.cam[:] = np.eye(4)
    made[LEAVE] = away.motion('_809A')
    H = rj('hits.json')
    like = next(h for h in H['hits'] if h['name'] == 'LIMIT_ATK02')
    end = {**next(h for h in H['hits'] if h['name'] == 'LIMIT_ATK11'), 'kb_forward': .4, 'kb_up': 1.}         # (thrown off, up and away)
    H['hits'] = [h for h in H['hits'] if not h['name'].startswith('NCT_BURST')] + [
        {**(end if n == 'Z' else like), 'id': '0x%04X' % (HIT + i), 'name': 'NCT_BURST_' + n, 'power': p, 'reaction': r} for i, (n, p, r) in enumerate((('A', 5, 0), ('B', 8, 4), ('C', 16, 4), ('S', 1, 0), ('T', 1, 4), ('N', 0, 4), ('Z', 0, 4)))]
    wj('hits.json', H)

    maker.unbind({'_80%dA' % k for k in range(1, 9)})
    again, count, blur = {}, 0, next(e.name_index for e in maker.fep.effects() if e.name.endswith('_HP_BLUR_LEAF_0'))      # (012's own: the picture streams out from a place for a moment)
    for s, b in B.items():
        cut = [0, *b.later, 1 << 30]                                      # (hits hold the motion, not its lights: an event of the motion brings the two together again)
        for i, (a, z) in enumerate(zip(cut, cut[1:])):
            part = [replace(x, start=x.start - a) for x in b.lights if a <= x.start < z]
            if not i:
                maker.bind(maker.effect('NCT_BURST_%d' % s, part), '_nb%d' % s, 'trans_include')
                count += len(part)
                continue
            key = (s if s not in (PERFECT, NORMAL) else 'end', i)               # (the last parts of both ends are one)
            if key not in again:
                again[key], count = maker.loose(maker.effect('NCT_BURST_%s_%d' % key, part)), count + len(part)
                at_centre(maker, again[key])
            b.keyed.append({'frame': int(a), 'op': 'effect', 'effect': again[key], 'args': [0]})
        for tick, place in b.blurs:
            b.keyed.append({'frame': int(tick), 'op': 'effect', 'effect': at_centre(maker, maker.loose(blur), place), 'args': [0]})
    maker.belong('p_%s_1p' % code)
    data = maker.to_bytes()
    V, I = rj('motion_map.json'), rj('timelines/index.json')
    V['rows'] = sorted([r for r in V['rows'] if r['script'] not in {*OLD, *B}] + [{'script': s, 'motion': k, 'phase': 0} for s, k in at.items()], key=lambda r: r['script'])
    for s, k in at.items():
        wj('timelines/%03d.json' % k, B[s].timeline(k))
    back = rj('timelines/%03d.json' % LEAVE)
    back['keyed'] = [{'frame': 0, 'op': 'fade_foe_in', 'ticks': 0}] + [e for e in back['keyed'] if e['op'] != 'fade_foe_in']
    back['ranged'] = [e for e in back['ranged'] if e['op'] not in ('air_motion', 'show_part', 'keep_motion_when_falling', 'invincible')] + [    # (the sword went as light; he comes down in the pose)
        {'start': 0, 'end': DOWN, 'op': 'keep_motion_when_falling'}, {'start': DOWN, 'end': 65535, 'op': 'air_motion'}, {'start': 0, 'end': 65535, 'op': 'invincible'}]
    wj('timelines/%03d.json' % LEAVE, back)
    I['files'] = sorted({*I['files'], *('timelines/%03d.json' % k for k in at.values())})
    wj('motion_map.json', V), wj('timelines/index.json', I)
    open(section, 'wb').write(data)
    open(next(p for p in (os.path.join(mv, 'sections', x) for x in os.listdir(os.path.join(mv, 'sections'))) if open(p, 'rb').read(4) == b'hibg'), 'wb').write(B[CALL].wall)

    text = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_text_' in x))
    d = open(text, 'rb').read()
    n, = struct.unpack_from('<I', d, 4)
    tables = [mess_text.records(d[a:a + z]) for a, z in zip(struct.unpack_from('<%dI' % n, d, 8), struct.unpack_from('<%dI' % n, d, 8 + 4 * n))]
    texts = [mess_text.build([nt_fighter.glyphs(x) for x in (NAME, FINISH, HELP)] + t[3:10] + [nt_fighter.glyphs(EX_MODE)] + t[11:]) for t in tables]
    open(text, 'wb').write(b'mlng' + struct.pack('<%dI' % (1 + 2 * n), n, *(8 + 8 * n + sum(map(len, texts[:i])) for i in range(n)), *map(len, texts)) + b''.join(texts))

    def put(path, data):                                                # (sets of mods share files by hard links)
        if os.path.exists(path):
            os.remove(path)
        open(path, 'wb').write(data)
    for x in models:
        path = os.path.join(obj, 'p_%s_%s.gmo' % (code, x))
        ch = Character.load(open(path, 'rb').read())
        put(path, with_motions(ch, with_burst(ch.motions, made)))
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
