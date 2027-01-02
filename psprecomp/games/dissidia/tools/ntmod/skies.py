"""NT's skies on 012's stages, from the player's own NT install: one mod, six stages (docs/nt-stages.md).

    python3 -m ntmod.skies NT_FOLDER WORK OUT_FOLDER

A sky that needs other picture coordinates brings the stage's own file, install/map/<stage>.gmo: 012's, with new coordinates and corner colours for the sky and
new small pictures in it; no corner that anything can touch moves. The large pictures go under the ids of those small ones.
"""
import hashlib
import os
import struct
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates

from . import body, g1t, gepk   # noqa: F401  (body puts dfx on the path)
from . import stages
from .stages import EARTH, EARTH_MAP, earth, packages, picture, tool, write_mod
from dfx import gim, gmo        # noqa: E402

VERSION = 6
# the stage files the skies were fitted to; another edition's would be bent out of shape, so it keeps its sky
FILES = {
    'vni00': '07b29cd04f43772cee2e14f5e08154e25f529e2b1b5ad3a7ab41d80d9843af42',
    'twe00': '29b8553ffc2d853ec7ffc1d03a26e06acc8f56e44fb8081b17230ea659db3eb2',
    'ten00': '2c6e5d3298aa68dec78208d46714c49f22920fea3784e2bb7f8398d5f55f26ff',
    'vtw00': 'cb959089ef2fa8a6d1c318f453ffcdcb554a4029870af86bb92bac648ee51a09',
    'for00': '2bf34a4926cedc64080aae0ac22a4f317f7c9f45bcaeff133f9ed1089e011535',
}
NEBULA, EVENING, BANK, STORM, WISPS = ('S05', 16), ('S09', 19), ('S03', 4), ('S31', 3), ('S09', 21)   # NT's pictures: effect/e_scmn<stage>.gepk, number
VP = 1 / 256                      # so far off a picture's upper and lower edge, or its other edge shows as a line


class Sky:
    """a stage file to change in place"""
    def __init__(self, name, disc, base):
        self.name, self.base = name, base
        self.orig = bytes(disc.read('map/%s.gmo' % name))
        if hashlib.sha256(self.orig).hexdigest() != FILES[name]:
            raise ValueError('the stage file of this disc is another one')
        self.raw = bytearray(self.orig)
        self.model = c = gmo.Character.load(self.orig)
        self.new = {}                                        # texture: (large picture, GIM, texels, palette, size)
        worlds, self.meshes = gmo.world_matrices(c.bones), []
        for pi, p in enumerate(c.parts):
            o = c.part_owner(pi)
            m = np.asarray(worlds[o]) if o >= 0 else np.eye(4)
            for mi, me in enumerate(p.meshes):
                t = c.materials[me.material].textures if me.material >= 0 else []
                for g in c.mesh_geometry(pi, mi):
                    xyz = np.c_[g['positions'], np.ones(len(g['positions']))] @ m
                    self.meshes.append(dict(bone=c.bones[o].name if o >= 0 else '', tex=t[0] if t else -1, P=xyz[:, :3], uv=np.array(g['uvs']),
                                            T=np.array(g['tris']).reshape(-1, 3), col=g['colors'], array=g['array']))

    def hd(self, key, size):
        return np.asarray(self.base.image(self.name, key).convert('RGB').resize(size, Image.LANCZOS)).astype(float) / 255

    def at(self, g):
        """-> (where its corners start in the file, bytes per corner, where the fields are in one)"""
        a = g['array']
        off, _ = a.fmt.layout()
        at = self.orig.find(a.raw)
        assert at > 0 and self.orig.find(a.raw, at + 1) < 0 and (a.fmt.tc, a.fmt.color) == (2, 6), (self.name, g['bone'])
        return at, a.fmt.stride, off

    def coordinates(self, g, corners, uv):
        at, stride, off = self.at(g)
        q = np.round((uv - self.model.uv_offset) / self.model.uv_scale * 32768)
        assert q[corners].min() >= 0 and q[corners].max() < 65536, (self.name, g['bone'])
        for i in corners:
            struct.pack_into('<2H', self.raw, at + i * stride + off['t'], *map(int, q[i]))

    def colours(self, g, corners, f):
        """f(corner, its colour as it is, 0-1 RGBA) -> the new one"""
        at, stride, off = self.at(g)
        for i in corners:
            o = at + i * stride + off['c']
            x = struct.unpack_from('<H', self.orig, o)[0]
            c = np.clip(np.round(f(i, np.array([(x >> k) & 15 for k in (0, 4, 8, 12)]) / 15) * 15), 0, 15).astype(int)
            struct.pack_into('<H', self.raw, o, int(c[0] | c[1] << 4 | c[2] << 8 | c[3] << 12))

    def paint(self, tex, large, size, rng):
        """a new picture without clear parts; the small one gets a little noise, or a dark sky shows steps"""
        im, (w, h) = picture(large), size
        q = np.asarray(im.resize(size, Image.BOX)).astype(float)
        q = np.clip(q + rng.uniform(-3, 3, (h, w, 1)), 0, 255).astype(np.uint8)
        g = gim.encode(np.dstack([q, np.full((h, w), 255, np.uint8)]), swizzle=True)
        b, p = (gim._read_image_block(g, gim._find(g, k)[0]) for k in (4, 5))
        self.new[tex] = im, g, gim._unswizzle(b['raw'], b['pitch'], b['rows']), p['raw'], size

    def save(self, install):
        import texpack_id
        ch = gmo.Character.load(bytes(self.raw))
        for d in ('map', 'textures'):
            os.makedirs(os.path.join(install, d), exist_ok=True)
        for tex, (im, g, texels, palette, (w, h)) in self.new.items():
            block, = [c for c in ch.textures[tex].chunk.children if c.type == 0x8013]
            block.payload = gim.wrap_for_gmo(g)
            im.save(os.path.join(install, 'textures', '%016x.png' % texpack_id.make_id(texels, 5, w, h, palette)))
        with open(os.path.join(install, 'map', self.name + '.gmo'), 'wb') as f:
            f.write(ch.gmo.to_bytes())


def azimuth(p):
    return np.degrees(np.arctan2(p[..., 2], p[..., 0]))


def elevation(p, eye=0.):
    return np.degrees(np.arctan2(p[..., 1] - eye, np.hypot(p[..., 0], p[..., 2])))


def look(a, rows, cols, mode='nearest'):
    """a picture's colours at these places"""
    return np.dstack([map_coordinates(a[..., k], [rows, cols], order=1, mode=mode) for k in range(a.shape[2])])


def screen(a, b):
    return 1 - (1 - np.clip(a, 0, 1)) * (1 - np.clip(b, 0, 1))


def stars(rng, w, h, n, shape, scale, faint, size, tones):
    """n stars, few of them bright, on a picture that repeats"""
    out = np.zeros((h, w, 3))
    yy, xx = np.mgrid[-6:7, -6:7]
    for _ in range(n):
        x, y = rng.uniform(0, w), rng.uniform(0, h)
        m = min(rng.pareto(shape) * scale + faint, 1)
        q, tone, ix, iy = .75 + size * m, np.array(tones[rng.integers(3)]), int(x), int(y)
        np.add.at(out, ((iy + yy) % h, (ix + xx) % w), np.exp(-((xx - (x - ix)) ** 2 + (yy - (y - iy)) ** 2) / (2 * q * q))[..., None] * tone * m)
    return out


# ---- M.S. Prima Vista: the evening sky of NT's Alexandria behind 012's city
RING = {24: 'eb3941582d6e764a', 25: 'e5b8dcdf8bc05a5f', 26: '11ad06702c4e6c7d', 27: 'd99fe79ef1fa5e69'}   # in the order they stand, from azimuth 0
DOME = 31
CITY = {28: '82dea670d046bc38', 29: '3970fc6495f132da', 30: '1ebd15e56a428f54', 23: '516caf695b06db7f'}
ROOFS = (22, 'c3164a89438877c8')
# the roofline of 012's four pictures, traced by hand (their towers are too faint to find by contrast): x, y in a picture of 1600 x 1600, y from 1190
LINE = [
    [0, 145, 30, 130, 70, 130, 110, 145, 150, 120, 190, 140, 230, 130, 300, 145, 330, 150, 370, 135, 405, 150, 440, 125, 498, 120, 502, 85, 570, 85,
     580, 135, 615, 110, 630, 85, 650, 130, 690, 145, 760, 125, 780, 90, 870, 90, 880, 85, 1005, 80, 1030, 130, 1045, 235, 1120, 240, 1350, 235, 1370,
     265, 1480, 270, 1600, 250],
    [0, 250, 60, 255, 300, 255, 480, 250, 540, 232, 580, 234, 640, 245, 700, 238, 790, 250, 960, 258, 1060, 245, 1110, 265, 1200, 280, 1350, 285,
     1450, 300, 1600, 360],
    [0, 370, 480, 370, 500, 345, 530, 345, 545, 375, 600, 370, 650, 345, 690, 330, 720, 365, 860, 360, 880, 350, 1000, 335, 1200, 335, 1600, 332],
    [0, 332, 225, 325, 232, 140, 262, 145, 268, 170, 295, 175, 300, 160, 385, 155, 392, 270, 435, 275, 440, 240, 500, 235, 505, 180, 520, 185, 528,
     215, 600, 205, 690, 205, 715, 155, 735, 165, 760, 220, 785, 220, 800, 155, 830, 150, 838, 200, 855, 130, 865, 120, 875, 200, 940, 205, 1055, 215,
     1070, 250, 1100, 275, 1130, 320, 1190, 315, 1400, 300, 1420, 280, 1540, 250, 1575, 215, 1600, 150],
]


def prima_vista(s, nt):
    n, gap, pad, eye = 512, 1 / 64, .02, 2.
    sky = [g for g in s.meshes if g['bone'] == 'A_sky01' and (g['tex'] in RING or g['tex'] == DOME)]
    heights = np.unique(np.concatenate([elevation(g['P'][np.unique(g['T'])], eye) for g in sky if g['tex'] != DOME]).round(2))
    lo, hi = heights.min(), heights.max()
    first = list(RING)
    for g in sky:
        P, T, uv = g['P'], g['T'], g['uv'].copy()
        az, v = azimuth(P) % 360, np.unique(T)
        if g['tex'] != DOME:                                 # each picture stands four times round: a new one with four parts side by side
            k = first.index(g['tex'])
            for i in v:
                part = int(((az[i] - k * 22.5 - 22.5 * round(uv[i, 0]) + 720 + 5) % 360) // 90)
                uv[i] = (part + gap + (1 - 2 * gap) * round(uv[i, 0])) / 4, VP + (1 - 2 * VP) * round(uv[i, 1])
        else:
            for t in T:
                q, off_pole, e = az[t].copy(), np.hypot(P[t, 0], P[t, 2]) > 1, elevation(P[t], eye)
                one = q[off_pole][0]
                q[off_pole] = one + (q[off_pole] - one + 180) % 360 - 180
                q[~off_pole], e[~off_pole] = q[off_pole].mean(), 90
                q = q - 360 * np.floor(q.mean() / 360)
                uv[t] = np.c_[q / 180, pad + (1 - 2 * pad) * (90 - e) / (90 - hi)]
        s.coordinates(g, v, uv)
        s.colours(g, v, lambda i, c: np.ones(4))

    f = nt[EVENING][..., :3].astype(np.float32)
    h, w = f.shape[:2]
    # the horizon's colour, smooth: below 4 degrees NT's last rows would be drawn out into streaks
    end, t = gaussian_filter(f[-40:].mean(0), (60, 0), mode='wrap'), np.linspace(0, 1, 46)[:, None, None] ** 1.5
    f[-46:] = f[-46:] * (1 - t) + end[None] * t
    light = gaussian_filter(f[-120:].mean((0, 2)), 60, mode='wrap')
    sun = (light.argmax() + .5) / w * 360
    round_ = np.concatenate([f, f[:, :4]], 1)

    def pano(az, e):
        """the stage is open to one side only (azimuth 0 to 180): NT's whole sky there, its sun in the middle, twice as small both ways"""
        az = 2 * (az - 90) + sun
        e = 90 * (1 - np.exp(-np.clip(e, 0, 90) / 35)) / (1 - np.exp(-90 / 35))
        return look(round_, np.clip((90 - e) / 90 * h - .5, 0, h - 1), (az / 360 * w - .5) % w)

    def top(az):
        return pano(np.array([[az]]), np.zeros((1, 1)))[0, 0]

    def far(az):
        """the far city: against the light, so darker than the sky behind it, a little violet, in its haze"""
        t = top(az)
        return t * [.50, .42, .42] + t.mean() * np.array([.10, .09, .13]) + np.array([.045, .03, .06])
    node = np.array([far(22.5 * k) for k in range(17)])

    def far_all(az):
        """straight between the dome's corners, as the game blends its corner colours"""
        return np.stack([np.interp(np.asarray(az) % 360, np.arange(17) * 22.5, node[:, q]) for q in range(3)], -1)

    rng = np.random.default_rng(1)
    y, x = (np.arange(2 * n) + .5) / (2 * n), (np.arange(n) + .5) / n
    e, u = hi + (lo - hi) * (y - VP) / (1 - 2 * VP), (x - gap) / (1 - 2 * gap)
    cols = np.clip(u * n - .5, 0, n - 1)
    up = np.clip((y - .72) / .21, 0, 1)[:, None, None]       # the higher, the more haze: far towers
    for k, (tex, key) in enumerate(RING.items()):
        g = s.hd(key, (n, 2 * n)).astype(np.float32).mean(-1)
        p = np.array(LINE[k], float).reshape(-1, 2)
        edge = (1190 + np.interp((np.arange(n) + .5) * 1600 / n, p[:, 0], p[:, 1])) / 1600 * 2 * n
        city = gaussian_filter(np.clip(np.arange(2 * n)[:, None] - edge[None] + .5, 0, 1), .7)
        fine = np.clip((g - gaussian_filter(g, (10, 10))) * 2.6, -.30, .45)
        city, fine = (np.stack([np.interp(cols, np.arange(n), r) for r in z]) for z in (city, fine))
        row = []
        for q in range(4):
            az = (k + u) * 22.5 + 90 * q
            a = pano(az[None, :] + 0 * e[:, None], e[:, None] + 0 * u[None, :])
            c = far_all(az)[None] * (1 + fine[..., None])
            c = c * up + (.45 * c + .55 * a) * (1 - up)
            row.append(a * (1 - city[..., None]) + c * city[..., None])
        s.paint(tex, np.concatenate(row, 1), (256, 64), rng)
    d, az = (np.arange(1024) + .5) / 1024, (np.arange(4096) + .5) / 4096 * 180
    e = np.clip(90 - (d - pad) / (1 - 2 * pad) * (90 - hi), 0, 90)
    s.paint(DOME, pano(az[None, :] + 0 * e[:, None], e[:, None] + 0 * az[None, :]), (512, 256), rng)

    for g in s.meshes:
        v, P, b = np.unique(g['T']), g['P'], g['bone']
        if b[1:5] == '_sky' and b[0] in 'BC':                # 012's drifting clouds: thin where NT's sky is, warm
            s.colours(g, v, lambda i, c: c * np.r_[np.array([1, .86, .74]) * (.72 if P[i, 1] <= 0 else 1), .2 if P[i, 1] <= 0 else .3])
        elif g['tex'] in CITY or g['tex'] == ROOFS[0]:       # the far roofs take the sky's colour and brightness, the near ones a little of it
            def roof(i, c):
                az = azimuth(P[i])
                if P[i, 1] > -20:
                    return np.r_[far_all(az) / .8, 1]
                near = np.clip((top(az).mean() - .3) / .4, 0, 1)
                return c * np.r_[np.array([.66, .55, .62]) * (1 - near) + np.array([.92, .74, .64]) * near, 1]
            s.colours(g, v, roof)

    def dusk(a):
        """a photo by day -> evening: less red, no burnt whites"""
        a = a.astype(np.float32)
        light = a.mean(-1, keepdims=True)
        a = light + (a - light) * .7
        return a * (1 - .12 * np.clip((light - .45) / .4, 0, 1))
    haze = (np.clip(1 - (np.arange(1024) / 1024) / .36, 0, 1) ** 1.4)[:, None, None]       # at the top only the detail is left, on the colour of the corners
    for tex, key in CITY.items():
        a = dusk(s.hd(key, (1024, 1024)))
        light = a.mean(-1, keepdims=True)
        fine = np.clip((light - gaussian_filter(light, (25, 25, 0))) * 2.4, -.38, .50)
        s.paint(tex, (a * 1.15 + .35 * fine) * (1 - haze) + .8 * (1 + fine) * haze, (128, 128), rng)
    s.paint(ROOFS[0], dusk(s.hd(ROOFS[1], (1024, 1024))) * 1.15, (128, 128), rng)


# ---- Sky Fortress Bahamut: NT's bank of clouds over 012's sea
def bahamut(s, nt):
    low, high = {34: '21ba47a5ce6504c7', 35: '58d815a07500d706'}, {36: 'e9b39d9a5ecfdb04', 37: '1536c85abacfb032'}
    gap, odd = 1 / 64, {}
    for g in s.meshes:
        if g['bone'] != 'A_sky01':
            continue
        P, uv, new = g['P'], g['uv'].copy(), {}
        az = azimuth(P) % 360
        for t in g['T']:
            if np.ptp(uv[t][:, 1]) < .5:                     # the plain blue above the clouds
                continue
            q = (az[t] - az[t][0] + 180) % 360 - 180 + az[t][0]
            part, left = int(q.mean() // 22.5) % 16, q.min()
            odd[g['tex']] = part % 2
            for i, x in zip(t, q):
                new[i] = (part // 2 % 4 + gap + (1 - 2 * gap) * round((x - left) / 22.5)) / 4, VP + (1 - 2 * VP) * round(uv[i, 1])
        for i, x in new.items():
            uv[i] = x
        if new:
            s.coordinates(g, np.array(sorted(new)), uv)
    w, h = 2048, 512
    light, alpha = nt[BANK][..., :3].mean(-1), nt[BANK][..., 3]
    blue = sum(s.hd(k, (512, h)) for k in high.values()) / 2
    top, horizon, rng = blue[:40].mean((0, 1)), np.array([.60, .84, .99]), np.random.default_rng(1)
    for keys, y1, y0 in ((high, 181, 49), (low, 49, -122)):
        for tex, key in keys.items():
            u = (np.arange(w) + .5) / w * 4
            k = np.floor(u)
            az = (k * 2 + odd[tex] + np.clip((u - k - 1 / 64) / (1 - 2 / 64), 0, 1)) * 22.5
            v = ((np.arange(h) + .5) / h - VP) / (1 - 2 * VP)
            e = np.degrees(np.arctan2(y1 + (y0 - y1) * v - 2, 490))
            t = np.clip(e / 19, 0, 1)[:, None] ** .75
            sky = np.repeat((horizon * (1 - t) + top * t)[:, None], w, 1)
            rows = np.repeat(np.clip(1010 - np.clip(e + 1.5, 0, None) / 19.5 * 690, 0, 1023)[:, None], w, 1)
            cols = np.repeat(((az / 180 * 4096 - .5) % 4096)[None], h, 0)
            li, al = (map_coordinates(np.concatenate([z, z[:, :4]], 1), [rows, cols], order=1, mode='nearest') for z in (light, alpha))
            fade = np.clip((19.5 - e) / 11, 0, 1)[:, None]    # the bank thins out upwards, no straight edge
            al = np.clip((al - .30 * (1 - fade) - .12) / .55, 0, 1) * fade ** .5
            shade = np.array([.47, .64, .88])
            cloud = shade + (1 - shade) * np.clip((li - .63) / .27, 0, 1)[..., None] ** .9
            haze = np.exp(-np.clip(e, 0, None) / 2.5)[:, None, None] * .5
            cloud = cloud * (1 - haze) + horizon * haze
            im = sky * (1 - al[..., None]) + cloud * al[..., None]
            if keys is low:                                  # below the horizon 012's own sea
                sea = np.clip((.4 - e) / 1.2, 0, 1)[:, None, None]
                im = im * (1 - sea) + np.tile(s.hd(key, (512, h)), (1, 4, 1)) * sea
            s.paint(tex, im, (256, 128), rng)


# ---- Dream's End: NT's nebula
def dreams_end(s, nt):
    for g in s.meshes:
        if g['tex'] == 18:
            v, uv = np.unique(g['T']), g['uv'].copy()
            uv[v] *= .4
            s.coordinates(g, v, uv)
    s.paint(18, nt[NEBULA][..., :3] + .012, (256, 256), np.random.default_rng(1))


# ---- Pandaemonium - Top Floor: one night sky over all panels (90 x 90 degrees, four times round); 012's galaxies cut out of their boxes and laid on it where they stood
def top_floor(s, nt):
    back, size, cell, inset = 8, 2048, 512, 1 / 64
    r, g_, b = np.moveaxis(nt[NEBULA][..., :3], -1, 0)
    night = np.dstack([.50 * r + .34 * b, .40 * g_, .30 * r + .72 * b]) * .68 + np.array([.010, .008, .018])
    night = screen(night, stars(np.random.default_rng(7), size, size, 1500, 2.2, .16, .10, .9, ([1, .86, .72], [1, 1, 1], [.75, .85, 1])))
    rng = np.random.default_rng(1)
    s.paint(back, night, (512, 512), rng)

    def tint(az, e):
        """the sky's own colour, different all round, so that the repeat does not show: blue, violet, dark"""
        z = np.radians(az)
        s1, s2 = .5 + .5 * np.cos(z - np.radians(205)), .5 + .5 * np.cos(2 * z - np.radians(70) + np.radians(e))
        k = .50 + .50 * np.clip(.25 + .55 * s2 + .35 * s1, 0, 1)
        return np.array([k * (.42 + .58 * s1), k * (1 - .25 * s1), min(1, k * 1.12)])

    def shade(az, e):
        return np.round(tint(az, e) * (.45 if abs(e) > 85 else .30 if abs(e) > 66 else 1) * 15) / 15
    old, cells, plan = {}, {}, []
    for g in s.meshes:
        if g['bone'] != '00A_sky_dome':
            continue
        P, T, uv, tex, seen = g['P'], g['T'], g['uv'], g['tex'], {}
        az, e = azimuth(P) % 360, elevation(P).round(0)
        for t in T:
            if (np.abs(e[t]) > 85).any():                    # the caps: flat
                places = [(P[i, 0] / 103 * 1.1, P[i, 2] / 103 * 1.1) for i in t] if tex == back else [('cap', *uv[i]) for i in t]
            else:
                q = (az[t] - az[t][0] + 180) % 360 - 180 + az[t][0]
                left = np.round(q.min() / 22.5) * 22.5
                key = left % 360, e[t].min().round(1), e[t].max().round(1)
                q = q - (left - left % 360)
                places = ([(a / 90, -c / 90) for a, c in zip(q, e[t])] if tex == back else
                          [(key, (a - key[0]) / 22.5, (key[2] - c) / (key[2] - key[1]), *uv[i]) for a, c, i in zip(q, e[t], t)])
            for i, x in zip(t, places):
                seen.setdefault(i, []).append(x)
        # a galaxy's panel has the tint in its picture, or its bright core would be cut to it
        s.colours(g, seen, (lambda i, c: np.r_[shade(az[i], e[i]), 1]) if tex == back else lambda i, c: np.ones(4))
        if tex != back:
            for i, x in seen.items():
                for y in x:
                    old.setdefault((tex, y[0]), []).append(np.asarray(g['col'][i][:3], float))
                    cells.setdefault(tex, {}).setdefault(y[0], []).append(y[1:])
        plan.append((g, tex, seen, uv.copy()))
    for g, tex, seen, uv in plan:
        if tex == back:
            for i, x in seen.items():
                uv[i] = x[0][0], x[0][1] + 1
            s.coordinates(g, np.array(sorted(seen)), uv)
    for tex, C in cells.items():
        K = sorted(C, key=str)
        nx, ny = 2 if len(K) <= 4 else 4, 1
        while nx * ny < len(K):
            ny *= 2
        sheet, h = np.zeros((ny * cell, nx * cell, 3)), s.hd(PANELS[tex], (cell, cell))
        edge = np.concatenate([h[:20].reshape(-1, 3), h[-20:].reshape(-1, 3), h[:, :20].reshape(-1, 3), h[:, -20:].reshape(-1, 3)])
        glow = np.clip(h - np.percentile(edge, 60, 0) - .02, 0, 1) * 1.08
        glow = glow * np.clip((gaussian_filter(glow.mean(-1), 14) - .012) / .035, 0, 1)[..., None]     # only the galaxy, without the panel's own stars
        if tex == 11:                                        # its core is a square in 012's picture
            w = np.clip(gaussian_filter((glow.min(-1) > .7).astype(float), 9)[..., None] * 2.2, 0, 1)
            glow = glow * (1 - w) + gaussian_filter(glow, (9, 9, 0)) * 1.05 * w
        x = ((np.arange(cell) + .5) / cell - inset) / (1 - 2 * inset)
        X, Y = np.meshgrid(x, x)
        for n, k in enumerate(K):
            if k == 'cap':
                u, v, sky = X, Y, np.zeros((cell, cell, 3)) + .012
                soft = np.clip((.5 - np.hypot(X - .5, Y - .5)) / .12, 0, 1)
            else:
                c = np.array(C[k], float)
                u, v = np.moveaxis(np.dstack([X, Y, np.ones_like(X)]) @ np.linalg.lstsq(np.c_[c[:, :2], np.ones(len(c))], c[:, 2:], rcond=None)[0], -1, 0)
                sky = look(night, ((k[2] - (k[2] - k[1]) * Y) / -90 * size - .5) % size, ((k[0] + 22.5 * X) / 90 * size - .5) % size, 'grid-wrap')
                soft = np.clip(np.minimum(np.minimum(X, 1 - X), np.minimum(Y, 1 - Y)) / .16, 0, 1)
            soft = soft * soft * (3 - 2 * soft)
            light = look(glow, v * cell - .5, u * cell - .5) * soft[..., None] * np.mean(old[tex, k], 0)
            if k != 'cap':
                c4, X_, Y_ = [shade(k[0] + a, c) for c in (k[2], k[1]) for a in (0, 22.5)], X[..., None], Y[..., None]
                sky = sky * ((c4[0] * (1 - X_) + c4[1] * X_) * (1 - Y_) + (c4[2] * (1 - X_) + c4[3] * X_) * Y_)
            y0, x0 = n // nx * cell, n % nx * cell
            sheet[y0:y0 + cell, x0:x0 + cell] = 1 - (1 - sky) * (1 - light)
        s.paint(tex, sheet, (nx * 128, ny * 128), rng)
        for g, t, seen, uv in plan:
            if t != tex:
                continue
            for i, x in seen.items():
                n = K.index(x[0][0])
                uv[i] = [round((o + inset + (1 - 2 * inset) * p) / m, 3) for o, p, m in ((n % nx, x[0][1], nx), (n // nx, x[0][2], ny))]
            s.coordinates(g, np.array(sorted(seen)), uv)


PANELS = {
    0: 'bae420dab239f808', 1: '103c3babfcbdf561', 2: 'f963b3175ce3c7fe', 3: 'aae8daa33aff4b63', 4: '243354c957222227',
    5: '8ddb69d006a9f90d', 6: '3fa5796ffac51935', 7: '4216b11ad52aa4b9', 8: 'b4f2cb9766edbaa5', 9: 'ffa80d882736127f',
    10: '6f3fd92973180361', 11: 'b6592aad9a2dc83e', 12: '33d9aacb8c4edff4', 13: 'd321cf89a8bfea6d', 14: '38e1e67061e54424',
    15: '7bebc0e43abfbb5b', 16: '42f11048c387c48e',
}


# ---- Lunar Subterrane: NT's nebula, new stars, and the sun as it looks from the moon
def lunar(s, nt):
    h, w, rng = 2048, 4096, np.random.default_rng(11)
    neb = nt[NEBULA][..., :3]

    def slow(seed, n=(3, 6)):
        q = np.random.default_rng(seed).uniform(0, 1, n)
        q = gaussian_filter(np.kron(q, np.ones((h // n[0] + 1, w // n[1] + 1)))[:h, :w], 260, mode='wrap')
        return (q - q.min()) / np.ptp(q)
    # two of them without seams; a slow mask over 180 degrees makes the halves differ
    m = np.clip((slow(3)[..., None] - .35) / .3, 0, 1)
    sky = np.tile(neb, (1, 2, 1)) * m + np.tile(np.roll(neb.transpose(1, 0, 2), (400, 900), (0, 1)), (1, 2, 1)) * (1 - m)
    r, g_, b = np.moveaxis(sky * (.55 + 1.0 * slow(8))[..., None], -1, 0)
    sky = np.dstack([.42 * r + .20 * b, .40 * g_ + .12 * b, .25 * r + .72 * b]) * 1.15 + np.array([.045, .050, .110])
    sky = sky / (1 + .55 * np.clip(sky.max(-1, keepdims=True) - .35, 0, None))
    sky = screen(sky, stars(rng, w, h, 3400, 2.1, .18, .14, .95, ([1, .88, .76], [1, 1, 1], [.78, .87, 1])))
    for g in s.meshes:
        if g['tex'] not in (0, 1) or not g['bone'].startswith('00A_sky_dome'):
            continue
        P, v, uv = g['P'], np.unique(g['T']), g['uv'].copy()
        az, e, off_pole = azimuth(P), elevation(P), np.hypot(P[:, 0], P[:, 2]) > 5
        mid = np.degrees(np.angle(np.exp(1j * np.radians(az[v[off_pole[v]]])).mean()))
        a = np.where(off_pole, (az - mid + 180) % 360 - 180 + mid, mid)
        uv[v] = np.c_[a[v] / 180, -e[v] / 90]
        s.coordinates(g, v, uv)
    noise = np.random.default_rng(1)
    for tex in (1, 0):
        s.paint(tex, sky, (512, 256), noise)
    sun(s, nt)


def sun(s, nt):
    """012's sun is a 16-sided fan that fades from white to nothing, on Earth's material: Earth's picture becomes Earth | sun, side by side"""
    tex, wide, n = 3, 1.7, 1024
    for g in s.meshes:
        if g['tex'] != tex:
            continue
        v, uv = np.unique(g['T']), g['uv'].copy()
        if g['bone'] != '00B_earth_flare1':
            uv[:, 0] *= .5
            uv[v, 0] = np.clip(uv[v, 0], .0, .5 - 1 / 512)
            s.coordinates(g, v, uv)
            continue
        mid = v[np.asarray(g['col'])[v, 3] > .9][0]
        d = g['P'] - g['P'][mid]
        r = np.hypot(d[v, 0], d[v, 1]).max()
        s.coordinates(g, v, np.c_[.75 + d[:, 0] / r * .25, .5 - d[:, 1] / r * .5])
        s.colours(g, v, lambda i, c: np.ones(4))
        at, stride, off = s.at(g)
        place = lambda i: struct.unpack_from('<3h', s.orig, at + i * stride + off['p'])
        for i in v:
            struct.pack_into('<3h', s.raw, at + i * stride + off['p'], *[round(c + wide * (x - c)) for x, c in zip(place(i), place(mid))])
    y, x = (np.mgrid[:n, :n] + .5) / n * 2 - 1
    r, t = np.hypot(x, y), np.arctan2(y, x)
    disc = 17.6 / 3.67 / 40.2                                # from the moon Earth is 3.67 times as wide as the sun (17.6 and 40.2: half the width of either's board)
    out, rng, ray = np.clip(r - disc, 0, None), np.random.default_rng(5), np.zeros_like(r)
    glare = .80 * np.exp(-out / .028) + .16 * np.exp(-out / .10)       # no air: white, a hard edge, only the eye's own glare
    for k in range(14):
        d = np.angle(np.exp(1j * (t - (k + rng.uniform(-.25, .25)) * 2 * np.pi / 14)))
        ray = np.maximum(ray, rng.uniform(.16, .42) * np.exp(-(d * r / .0065) ** 2) * np.exp(-out / rng.uniform(.07, .17)))
    a = (1 - (1 - np.clip((disc - r) * n / 3 + .5, 0, 1)) * (1 - glare) * (1 - ray)) * np.clip((.9 - r) / .5, 0, 1)
    ball = picture(np.dstack([np.ones((n, n, 3)), a]))
    old = s.base.image(s.name, EARTH)
    both = lambda left: Image.fromarray(np.concatenate([np.asarray(left.resize((n, n), Image.LANCZOS)), np.asarray(ball)], 1), 'RGBA')
    # the small one keeps 012's Earth. 128 colours for Earth, 128 steps of light for the sun, or its glare shows rings
    small = np.asarray(both(old).resize((256, 128), Image.BOX))
    left = Image.fromarray(small[:, :128].copy(), 'RGBA').quantize(128, Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    colours = np.array(left.getpalette('RGBA'), np.uint8).reshape(-1, 4)
    palette = np.zeros((256, 4), np.uint8)
    palette[:len(colours)] = colours
    palette[129:, :3], palette[128:, 3] = 255, np.round(np.linspace(0, 1, 128) * 255)      # 128: clear, as in the picture
    al = small[:, 128:, 3] / 255
    steps = np.clip(np.floor(al * 127 + np.random.default_rng(1).uniform(0, 1, al.shape) * (al > 0)), 0, 127).astype(np.uint8) + 128
    texels = np.concatenate([np.asarray(left), steps], 1)
    s.new[tex] = both(picture(earth(old, nt[EARTH_MAP]))), gim.encode_indexed(texels, palette), texels.tobytes(), palette.tobytes(), (256, 128)


# ---- Old Chaos Shrine: NT's storm in the hole of the roof, by pictures alone
def shrine(nt, install):
    def light(key, gamma):
        x = nt[key][..., :3].mean(-1) * nt[key][..., 3]
        lo, hi = np.percentile(x, [1, 99.5])
        return np.clip((x - lo) / (hi - lo), 0, 1) ** gamma
    pink = np.array([(.05, .05, .13), (.24, .20, .32), (.62, .48, .62), (.96, .80, .92)])     # 012's own colours from dark to light; its mean light stays
    x = light(STORM, .95)[..., None] * 3
    k = np.clip(x.astype(int), 0, 2)[..., 0]
    a = pink[k] * (1 - (x - k[..., None])) + pink[k + 1] * (x - k[..., None])
    os.makedirs(os.path.join(install, 'textures'), exist_ok=True)
    for key, p in (('a92cfe73368ea55a', a * (.283 / a.mean())), ('8c54fa5adb239dd5', np.repeat(np.clip(.18 + light(WISPS, .6) * .95, 0, 1)[..., None], 3, -1))):
        picture(p).save(os.path.join(install, 'textures', key + '.png'))


STAGES = {'vni00': prima_vista, 'twe00': bahamut, 'ten00': dreams_end, 'vtw00': top_floor, 'for00': lunar}


def complete(folder):
    return stages.complete(folder, VERSION)


def write(nt, base, folder, source='Dissidia NT install', progress=lambda part: None):
    """the mod `folder` -> how many stages have a new sky. mod.json is written last: it says that all is there"""
    install, pictures = os.path.join(folder, 'install'), {}
    for stage, n in (NEBULA, EVENING, BANK, STORM, WISPS):
        book = gepk.parts(nt.read('effect/e_scmn%s.gepk' % stage))[1]
        pictures[stage, n] = np.asarray(Image.fromarray(g1t.decode(book, n)).convert('RGBA')).astype(float) / 255
    pictures.update(packages(nt, {EARTH_MAP}))
    shrine(pictures, install)
    done = 1
    for k, (name, make) in enumerate(STAGES.items()):
        progress((k + 1) / (len(STAGES) + 1))
        try:
            s = Sky(name, base.disc, base)
        except ValueError as e:                              # another edition
            print('NOTE: %s keeps its sky: %s' % (name, e), flush=True)
            continue
        make(s, pictures)
        s.save(install)
        done += 1
    write_mod(folder, 'Dissidia NT skies', VERSION, source, "NT's skies over %d stages. The stages' shape and collision stay as they are." % done)
    return done


if __name__ == '__main__':
    tool(sys.argv[1:], write)
