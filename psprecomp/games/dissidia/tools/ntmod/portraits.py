"""NT's menu pictures of a fighter in place of 012's portraits: in a fight, on the character select screen, VS faces, name bars.

    python3 -m ntmod.portraits NT_FOLDER DISC OUT_FOLDER [CODE ...]      # OUT_FOLDER/<012 code>/<picture id>.png
    NTMOD_JOBS=N           how many fighters at once (6)

NT's pictures (screenlayout/<menu>/*.kslt, one file per outfit in D02_FORM_p_<code>):
    icon_chr_p_<code>_<outfit>1c   360 x 676, in colour, cut off at the sides and often the top, with a drop shadow; every fighter at one size
    load_stl_p_<code>[_<outfit>1c] 760 x 968, the same picture whole, in one colour with a dot screen and a white rim
whole() gives the cut-off picture its sides and top back: the shape and light of load_stl, the colours carried on from icon_chr.
(img_form_p_<code>_NN is another pose, further away: tried and thrown out by the user, 30 Dec. So was an AI upscaler.)

What 012 shows of its slots (test cards, 30 Dec): the fight portrait's columns 29.. on the left side and ..104 on the right, rows 0-109; of the select
picture columns 0-220, the first 48 fading, rows 0-235. The grid tile's rows from 50 are no picture: the game takes the frame's colours from there.

KSLT: "TLSK3100", u32 count at +8; from 0x40 0x38 bytes per picture, then 0x14 per picture (first u32: where it is), then the names. A picture: u32 kind
(0 = BGRA, 1 / 2 / 3 = DXT1 / 3 / 5), u16 width, u16 height, u32 size at +0x1C, data from +0x48.
"""
import io
import os
import struct
import sys

import numpy as np
from PIL import Image

LUMA = np.array([.299, .587, .114])
SCALE, FIGURE = .29, .44                      # icon_chr -> 012's fight portrait and select picture
SMALL = {'ele100': .36}                       # her whole body fits the select picture
HORNS = {'one200', 'thr100', 'thr200', 'for101', 'for200', 'eht200', 'six200', 'fiv200', 'dlc120'}      # as wide as the fight slot
HUD, SELECT, SHARP, WIDE = 8, 6, 8, 4         # times 012's size
RIM, DARK = 150, 80                           # load_stl: as bright as its white rim, and the top of a head that surely is not (the median): light hair looks like the rim
HEROES = 'one100 two100 thr100 for100 fiv100 six100 sev100 eht100 nin100 ten100 gst100 for110 sev110 eht110 ten110 gst120 gst130'.split()
# where the face is in icon_chr (px), by NT code and outfit; all are drawn at one size
OPAQUE = 14, 338                              # its columns that are not half see-through
FACE = {
    'dlc110': [(172, 185), (158, 185)], 'dlc120': [(165, 175), (200, 180)], 'eht100': [(175, 180), (165, 185), (168, 185)], 'eht200': [(172, 185), (188, 185)], 'eht110': [(176, 180), (180, 178), (138, 180)],
    'ele100': [(155, 175), (180, 185), (155, 180)], 'fiv100': [(172, 180), (195, 185), (172, 185)], 'fiv200': [(160, 160), (155, 160)],
    'fit100': [(199, 180), (145, 180), (185, 170)], 'for100': [(190, 180), (170, 180)], 'for101': [(135, 175), (165, 185)], 'for110': [(150, 170), (200, 180), (180, 180)], 'for200': [(168, 175), (165, 165)],
    'nin100': [(185, 180), (180, 185), (195, 185)], 'nin200': [(168, 180), (190, 180)], 'one100': [(178, 180), (180, 180), (150, 180)], 'one200': [(170, 180), (180, 180)],
    'sev100': [(195, 180), (160, 180), (155, 175)], 'sev200': [(172, 180), (180, 180), (175, 180)], 'six100': [(195, 180), (175, 180), (160, 180)],
    'six200': [(172, 165), (185, 165), (180, 170)], 'ten100': [(175, 180), (178, 180)], 'ten110': [(178, 180), (165, 180), (160, 180)], 'ten200': [(172, 175), (170, 175)],
    'thr100': [(180, 185), (182, 180)], 'thr200': [(180, 180), (135, 170), (145, 175)], 'tht100': [(180, 180), (180, 185), (175, 185), (172, 180)],
    'twe100': [(182, 185), (165, 175), (158, 180)], 'two100': [(180, 180), (195, 180)], 'two200': [(178, 175), (180, 175), (190, 165)]}
NT_CODE = {'gst130': 'tht100', 'sev110': 'dlc110', 'gst100': 'ele100', 'gst120': 'twe100', 'gst200': 'dlc120'}
ID = {'one100': 1, 'one200': 2, 'two100': 3, 'two200': 4, 'thr100': 5, 'thr200': 6, 'for100': 7, 'for200': 8, 'fiv100': 9, 'fiv200': 10, 'six100': 11, 'six200': 12,
      'sev100': 13, 'sev200': 14, 'eht100': 15, 'eht200': 16, 'nin100': 17, 'nin200': 18, 'ten100': 19, 'ten200': 20, 'gst100': 21, 'gst200': 22, 'for110': 24,
      'sev110': 26, 'ten110': 28, 'gst120': 30, 'gst130': 31}      # 012's fighter ids
FIGHT = {'for100': 'for101'}                  # Cecil starts a fight as the Dark Knight, and his fight portrait is that one


def kslt(d):
    """{name: RGBA picture}"""
    n, = struct.unpack_from('<I', d, 8)
    at = 0x40 + 0x38 * n
    end, out = at + 0x14 * n - 1, {}
    for i in range(n):
        o, = struct.unpack_from('<I', d, at + 0x14 * i)
        start, end = end + 1, d.index(b'\0', end + 1)
        kind, w, h = struct.unpack_from('<IHH', d, o)
        size, = struct.unpack_from('<I', d, o + 0x1C)
        out[d[start:end].decode('latin1')] = (kind, w, h, d[o + 0x48:o + 0x48 + size])
    return out


def picture(kind, w, h, data):
    if kind == 0:
        return Image.frombytes('RGBA', (w, h), data, 'raw', 'BGRA')
    head = struct.pack('<7I44x', 124, 0x1007, h, w, 0, 0, 0) + struct.pack('<2I4s5I', 32, 4, {1: b'DXT1', 2: b'DXT3', 3: b'DXT5'}[kind], 0, 0, 0, 0, 0)
    return Image.open(io.BytesIO(b'DDS ' + head + struct.pack('<5I', 0x1000, 0, 0, 0, 0) + data)).convert('RGBA')


class Pictures:
    def __init__(self, nt):
        self.nt, self.raw = nt, {}
        self.files = [p for p in nt.by_path if p.endswith('.kslt')]

    def get(self, code, name):
        if code not in self.raw:
            self.raw[code] = {}
            for p in self.files:
                if ('/D02_FORM_p_%s' % code[:5]) in p:
                    for n, v in kslt(self.nt.read(p)).items():
                        if v[1] > 16:
                            self.raw[code].setdefault(n, v)
        v = self.raw[code].get(name)
        return None if v is None else np.array(picture(*v)).astype(np.float32)


def _premultiplied(p, size, matrix):
    """the picture through an affine map (output px -> picture px), without dark rims"""
    q = p.copy()
    q[..., :3] *= q[..., 3:] / 255
    q = np.stack([np.array(Image.fromarray(q[..., k]).transform(size, Image.AFFINE, matrix, Image.BICUBIC)) for k in range(4)], 2)
    a = np.clip(q[..., 3:], 0, 255)
    return np.concatenate([np.clip(q[..., :3] * 255 / np.maximum(a, 1), 0, 255), a], 2)


def place(p, size, scale, at, to):
    """picture point `at` lands on `to`"""
    w, h = size
    s = scale
    if s < .5:      # (bicubic skips pixels below half size)
        half = np.array(Image.fromarray(np.clip(p, 0, 255).astype(np.uint8)).convert('RGBa').resize((p.shape[1] // 2, p.shape[0] // 2), Image.BOX).convert('RGBA')).astype(np.float32)
        return place(half, size, scale * 2, (at[0] / 2, at[1] / 2), to)
    return _premultiplied(p, (w, h), (1 / s, 0, at[0] - to[0] / s, 0, 1 / s, at[1] - to[1] / s))


def no_shadow(p):
    p[..., 3] = np.clip((p[..., 3] - 90) / 165, 0, 1) * 255
    return p


def align(a, b, scales):
    """(match, scale, x, y): where picture a lies in b"""
    from scipy.fft import irfft2, rfft2
    from scipy.ndimage import gaussian_filter

    def edges(x):
        v = gaussian_filter((x[..., :3].mean(2) - 128) * (x[..., 3] / 255), 2)
        return np.hypot(v - np.roll(v, 1, 0), v - np.roll(v, 1, 1))
    B, best, m = edges(b), (-1,), 16
    for s in scales:
        w, h = int(a.shape[1] * s), int(a.shape[0] * s)
        A = edges(np.array(Image.fromarray(a.astype(np.uint8)).resize((w, h), Image.BILINEAR)).astype(np.float32))
        A[:m] = A[-m:] = 0
        A[:, :m] = A[:, -m:] = 0
        H, W = B.shape[0] + h, B.shape[1] + w
        c = irfft2(rfft2(B, (H, W)) * np.conj(rfft2(A, (H, W))), (H, W)) / np.linalg.norm(A)
        i = int(c.argmax())
        y, x = divmod(i, W)
        if c.flat[i] > best[0]:
            best = (float(c.flat[i]), s, x - W if x > W - w else x, y - H if y > H - h else y)
    return best


def clean(b):
    """load_stl without its dot screen (a grid of 9 px) and without its fades: over the first 130 rows"""
    b = b.copy()
    light = b[..., :3].mean(2)
    f = np.fft.fft2(light)
    fy, fx = np.fft.fftfreq(b.shape[0])[:, None] * 9, np.fft.fftfreq(b.shape[1]) * 9
    near = np.hypot(fy - np.round(fy), fx - np.round(fx))
    keep = 1 - np.exp(-(near / .16) ** 2) * (np.hypot(np.round(fy), np.round(fx)) > 0)
    b[..., :3] = np.clip(np.fft.ifft2(f * keep).real, 0, 255)[..., None]
    fade = np.interp(np.arange(b.shape[0]), np.arange(0, 137, 8), [6, 18, 33, 50, 67, 86, 106, 125, 144, 163, 180, 196, 211, 222, 234, 245, 253, 255][:18])
    b[..., 3] = np.clip(b[..., 3] * 255 / fade[:, None], 0, 255)
    b[:10, :, 3] = 0
    # most fade at the sides too, all alike
    fade = np.interp(np.arange(b.shape[1]), np.arange(0, 163, 6), [1, 3, 4, 6, 10, 15, 22, 30, 40, 54, 67, 83, 100, 120, 137, 156, 172, 189, 203, 217, 228, 237, 244, 249, 252, 254, 255, 255])
    for side in (fade, fade[::-1]):
        edge = slice(30, 110) if side is fade else slice(-110, -30)
        if (b[200:800, edge, 3] <= side[edge] * 1.1 + 6).mean() > .995:
            b[..., 3] = np.clip(b[..., 3] * 255 / side, 0, 255)
    return b


def whole(a, b, big=None):
    """(the picture with its sides and top, where a's corner is in it): a = icon_chr, b = load_stl, big = img_p (whole and in colour; eight fighters)"""
    from scipy.ndimage import binary_erosion, binary_propagation, gaussian_filter, gaussian_filter1d
    from scipy.sparse import csr_matrix
    from scipy.sparse.linalg import spsolve
    _, s, x, y = align(a, b, np.arange(1.1, 1.42, .02))
    _, s, x, y = align(a, b, np.arange(s - .015, s + .016, .005))
    a, b = no_shadow(a.copy()), clean(b)
    pad, top = int(np.ceil(max(x / s, 0))) + 4, int(np.ceil(max(y / s, 0))) + 4
    W, H = max(int(b.shape[1] / s) + 8, pad + a.shape[1]), max(int(b.shape[0] / s) + 8, top + a.shape[0])
    q = _premultiplied(b, (W, H), (s, 0, x - pad * s, 0, s, y - top * s))
    alpha = q[..., 3]
    light = gaussian_filter(q[..., :3].mean(2), .7)
    C = np.zeros((H, W, 4), np.float32)
    C[top:top + a.shape[0], pad:pad + a.shape[1]] = a
    left, right = pad + OPAQUE[0], pad + OPAQUE[1]
    solid = np.zeros((H, W), bool)
    solid[top + OPAQUE[0]:top + a.shape[0] - 4, left:right] = True
    solid &= (C[..., 3] > 250) & (alpha > 250)
    Y = gaussian_filter(C[..., :3] @ LUMA, 1)
    # load_stl's tone -> icon_chr's, from what both show; it darkens downwards
    v, u = light / 128 - 1, np.linspace(-1, 1, H)[:, None] * np.ones(W)
    F = np.stack([v ** i * u ** j for i in range(4) for j in range(4)], 2)
    fit, *_ = np.linalg.lstsq(F[solid], Y[solid], rcond=None)
    tone = np.clip(F @ fit, 0, 255)
    L = tone / 255                                                                    # (one source on both sides of a cut)
    for edge, side in ((left, slice(0, left)), (right, slice(right, W))):              # ... and the rest of the step at each cut, row by row
        band = slice(edge, edge + 24) if edge == left else slice(edge - 24, edge)
        w = solid[:, band].sum(1).astype(float)
        step = np.where(solid[:, band], Y[:, band] - tone[:, band], 0).sum(1)
        tone[:, side] += (gaussian_filter1d(step, 6) / np.maximum(gaussian_filter1d(w, 6), 1))[:, None]
    tone = np.clip(tone, 0, 255)
    real = np.zeros((H, W), np.float32)                                               # how much of img_p is there
    if big is not None:
        _, bs, bx, by = align(a, big, np.arange(.5, 1.05, .02))
        _, bs, bx, by = align(a, big, np.arange(bs - .015, bs + .016, .005))
        g = place(no_shadow(big.copy()), (W, H), 1 / bs, (bx, by), (pad, top))
        real = gaussian_filter(binary_erosion(g[..., 3] > 235, iterations=3).astype(np.float32), 2)
        inside = np.zeros((H, W), bool)
        inside[top + OPAQUE[0]:top + a.shape[0] - 4, left:right] = True
        put = (real > .9) & ~inside
        C[put] = g[put]
        solid |= put
    # colour: every pixel takes its neighbours', the more the closer they are in brightness (Levin's colorization)
    shape = alpha > 40
    free = shape & ~solid
    index = np.full((H, W), -1)
    index[free] = np.arange(free.sum())
    n = int(free.sum())
    own = C[..., :3] @ LUMA                                                           # (not the blurred Y: edges would turn magenta)
    U = np.stack([C[..., 0] - own, C[..., 2] - own], 2) / (own + 30)[..., None]
    ys, xs = np.nonzero(free)
    rows, cols, vals, rhs, diag = [], [], [], np.zeros((n, 2)), np.full(n, 1e-6)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            if dy or dx:
                y2, x2 = np.clip(ys + dy, 0, H - 1), np.clip(xs + dx, 0, W - 1)
                w = np.where(shape[y2, x2], np.exp(-(L[ys, xs] - L[y2, x2]) ** 2 / .00125) + 1e-4, 0)
                diag += w
                j, known = index[y2, x2], solid[y2, x2]
                m = shape[y2, x2] & (j >= 0)
                rows.append(np.nonzero(m)[0])
                cols.append(j[m])
                vals.append(-w[m])
                rhs[known] += w[known, None] * U[y2[known], x2[known]]
    A = csr_matrix((np.concatenate(vals + [diag]), (np.concatenate(rows + [np.arange(n)]), np.concatenate(cols + [np.arange(n)]))), (n, n)).tocsc()
    uv = np.zeros((H, W, 2))
    uv[free] = np.stack([spsolve(A, rhs[:, k]) for k in (0, 1)], 1)
    uv *= (tone + 30)[..., None]
    r, bl = tone + uv[..., 0], tone + uv[..., 1]
    # the white rim: 4 px of it all round, and what of it reaches in between two locks of dark hair
    inner = alpha > 235
    deep = binary_erosion(inner, iterations=10)
    head = np.nonzero(deep.any(1))[0][0]
    head = slice(head, head + 80)
    rim = ~inner
    if np.median(light[head][deep[head]]) < DARK:
        rim = binary_propagation(rim, mask=rim | (light > RIM))
    body = binary_erosion(inner, iterations=4) & binary_erosion(~rim)
    ext = np.stack([r, (tone - LUMA[0] * r - LUMA[2] * bl) / LUMA[1], bl, gaussian_filter(body.astype(np.float32), 1.2) * 255], 2)
    if big is not None:
        ext[..., :3] += (g[..., :3] - ext[..., :3]) * real[..., None]
        ext[..., 3] = np.maximum(ext[..., 3], real * 255)
    # a where there is a, over 24 px at the cuts where the figure goes on beyond them
    d = np.zeros((H, W), np.float32)
    d[top:top + a.shape[0], left:right] = 1
    d *= np.clip(np.minimum(np.minimum(np.arange(W) - left, right - np.arange(W)), np.arange(H)[:, None] - top - OPAQUE[0]) / 24, 0, 1)
    out = ext * (1 - d[..., None]) + C * d[..., None]
    yy, xx = np.mgrid[:H, :W]
    end = top + a.shape[0] - 8
    x0, x1 = pad + (20 - x) / s, pad + (b.shape[1] - 20 - x) / s                      # load_stl runs out softly at its sides
    low = np.where((xx < left) | (xx > right - 24), top + (b.shape[0] * .84 - y) / s, end)      # ... and at 84 % of its height
    out[..., 3] *= np.clip((low - yy) / 60, 0, 1) 
    out[..., 3] *= np.clip((y + (yy - top) * s - 14) / 60, 0, 1)                      # what goes on above load_stl runs out
    out[..., 3] *= np.where((xx >= left) & (xx < right - 24), 1, np.clip(np.minimum(xx - x0, x1 - xx) / 40, 0, 1))
    return np.clip(out, 0, 255), (pad, top)


def one_piece(q, at):
    """without what hangs loose beside the head (a far shoulder, a blade behind)"""
    from scipy.ndimage import label
    n = label(q[..., 3] > 60)[0]
    x, y = at
    q[..., 3] *= n == np.bincount(n[y - 20:y + 20, x - 20:x + 20].ravel()).argmax()
    return q


def fight(p, face, horns=False):
    """012's cut-out: head and neck, the lower end round, what stands off the head free above it. p: whole()"""
    m, n = HUD, 128 * HUD
    q = place(p, (n, n), SCALE * m, face, (66.5 * m, 78 * m))
    y, x = (np.mgrid[:n, :n] + .5) / m
    wide = 62 if horns else 38
    up = np.clip((84 - y) / 14, 0, 1)
    ring = 26 * np.sqrt(np.clip(1 - (np.maximum(y - 78, 0) / 24) ** 2, 0, 1))
    width = np.where(y > 102, -9, ring + (wide - 26) * up * up * (3 - 2 * up))
    q[..., 3] *= np.clip((width - abs(x - 66.5)) * m / 2 + .5, 0, 1) * np.clip((wide - abs(x - 66.5)) / 5, 0, 1) * np.clip(y / 4, 0, 1)
    return one_piece(q, (int(66.5 * m), 78 * m))


def select(p, face, scale):
    """012's figure: as large as the slot; it goes on to the slot's edges and has no edge of its own in sight.
    The face is where 012's are: the battle setup screen shows columns 87.. of it on the left side and ..197 on the right"""
    n = 256 * SELECT
    near = p[:, max(int(face[0]) - 60, 0):int(face[0]) + 60, 3] > 128
    top = np.nonzero(near.any(1))[0][0]
    return place(p, (n, n), scale * SELECT, face, (142 * SELECT, np.clip((face[1] - top) * scale + 24, 84, 122) * SELECT))


def tile(p, face, old):
    """Quick Battle's grid: 32 x 64, the head in the upper 45 rows, round below; old: 012's, for the frame's colours"""
    w, h = 32 * HUD, 64 * HUD
    q = place(p, (w, h), .2 * HUD, face, (16 * HUD, 25 * HUD))
    y, x = (np.mgrid[:h, :w] + .5) / HUD
    q[..., 3] *= np.clip((1 - np.hypot((x - 16) / 17.5, np.maximum(y - 25, 0) / 20)) * 17 * HUD / 2 + .5, 0, 1)
    q[50 * HUD:] = np.repeat(np.repeat(np.asarray(old.convert('RGBA'), np.float32)[50:], HUD, 0), HUD, 1)
    return q


def strip(p, scale, face, right):
    """012's name bar: the eyes at one end, the rest runs out towards the other"""
    q = place(p, (128 * SHARP, 32 * SHARP), scale * SHARP, face, ((98 if right else 30) * SHARP, 20 * SHARP))
    x = (np.arange(128 * SHARP) + .5) / SHARP
    q[..., 3] *= np.clip(((x - 44) if right else (84 - x)) / 20, 0, 1)
    n = (4 if right else 3) * SHARP                          # the grey corners of the retail ones: the menus stretch them into the dark band behind face and name
    for c in (slice(0, n), slice(-n, None))[:1 if right else 2]:
        q[-n:, c] = (128, 128, 128, 255)
    return q


def common(retail, path, box):
    """what 012's heroes have in common in their pictures at `path` (%s: the code) -> (picture, how sure it is 0..1, all of them)"""
    import gim_encode
    v = np.stack([np.asarray(gim_encode.decode(bytes(retail.read(path % c))).convert('RGBA').crop((0, 0, *box)), np.float32) for c in HEROES])
    far = np.sort(np.abs(v[:, None] - v[None]).sum(-1), 1)[:, 3]                       # the value with the closest three others: the ground of the picture
    same = np.take_along_axis(v, far.argmin(0)[None, ..., None], 0)[0]
    return same, np.clip(2 - far.min(0) / 12, 0, 1)[..., None], v


def over(ground, q, much=1.):
    a = q[..., 3:] / 255 * much
    return np.concatenate([ground[..., :3] * (1 - a) + q[..., :3] * a, np.maximum(ground[..., 3:], q[..., 3:] * much)], 2)


def larger(p, m):
    return np.stack([np.array(Image.fromarray(p[..., k]).resize((p.shape[1] * m, p.shape[0] * m), Image.BICUBIC)) for k in range(p.shape[2])], 2)


def last(p, face, retail):
    """Arcade's last opponent: 480 x 272 of a 512 square, the figure at the left with its shadow, the face large and pale at the right"""
    from scipy.ndimage import gaussian_filter, shift
    m, box = WIDE, (480, 272)
    ground, sure, _ = common(retail, 'menu/jp/arcademode/arcade_last_chara_tim2/arcade_last_%s.gim', box)
    around = gaussian_filter(ground * sure, (9, 9, 0)) / (gaussian_filter(sure, (9, 9, 0)) + 1e-3)
    ground, size = larger(gaussian_filter(ground * sure + around * (1 - sure), (1.5, 1.5, 0)), m), (box[0] * m, box[1] * m)
    q = over(ground, place(p, size, 1.15 * m, face, (372 * m, 128 * m)), .5)
    figure = place(p, size, .5 * m, face, (104 * m, 68 * m))
    shade = np.zeros_like(figure)
    shade[..., :3], shade[..., 3] = (70, 55, 50), gaussian_filter(shift(figure[..., 3], (6 * m, 16 * m), order=0), 5 * m)
    out = np.zeros((512 * m, 512 * m, 4), np.float32)
    out[:size[1], :size[0]] = over(over(q, shade, .45), figure)
    out[:size[1], :size[0], 3] = 255
    return out


def talk(p, face, retail, which):
    """the framed face in a talk of the story, which: 't' or 'b' (012's frame and panel)"""
    from scipy.ndimage import binary_closing, binary_fill_holes, binary_opening, gaussian_filter
    m = SHARP
    frame, _, v = common(retail, 'menu/jp/talkevent/tim2/chara/%s_talk_%%s.gim' % which, (128, 128))
    differ = np.abs(v - np.median(v, 0)).mean((0, 3)) > 6
    panel = binary_opening(binary_fill_holes(binary_closing(differ, iterations=2)), iterations=2)
    blue = np.argsort(v[..., 0] + v[..., 1] / 2 - v[..., 2], 0)[:4]                    # (the panel is the bluest thing there)
    blue = np.take_along_axis(v, blue[..., None], 0).mean(0)
    w = gaussian_filter(panel.astype(np.float32), 2)[..., None] + 1e-3
    frame = np.where(panel[..., None], np.concatenate([gaussian_filter(blue[..., :3] * panel[..., None], (2, 2, 0)) / w, np.full((128, 128, 1), 255)], 2), frame).astype(np.float32)
    q = place(p, (128 * m, 128 * m), .33 * m, face, (62 * m, (54 if which == 't' else 76) * m))
    q[..., 3] *= np.clip(larger(gaussian_filter(panel.astype(np.float32), .5)[..., None], m)[..., 0], 0, 1)
    return over(larger(frame, m), q)


def outfit(recipe_code, costume):
    """(NT code, outfit 0..3) an NT model of the 012 costume wears"""
    from .cast import COSTUMES
    code = NT_CODE.get(recipe_code, FIGHT.get(recipe_code, recipe_code))
    v = COSTUMES.get(recipe_code, {}).get(costume, {}).get(0)
    if v is None:
        return code, 0
    name = v if isinstance(v, str) else v[0]
    return name.split('_')[0], int(name.split('_')[1][0]) - 1


def make(pics, disc, code, put=None, retail=None):
    """{picture id: picture} for one fighter; retail: 012's own disc if `disc` is not it, for the frames. put(asset, picture) takes them itself. An added fighter's grid tile and select picture are files of the mod (menu_add/)."""
    import gim_encode
    import menu_pack
    import texpack_id
    main, out = NT_CODE.get(code, code), {}

    def old(asset):
        try:
            gim = bytes(disc.read(asset) if isinstance(asset, str) else menu_pack.entry(menu_pack.parse(disc.read(asset[0])), asset[1]))
            return '%016x' % texpack_id.gim_id(gim)[0], gim
        except (KeyError, OSError, ValueError):
            return None, None

    def replace(asset, p):
        if (key := old(asset)[0]) is not None:
            out[key] = Image.fromarray(np.clip(p, 0, 255).astype(np.uint8))

    put = put or replace

    def complete(c, o):
        """(whole picture, the face in it) of an outfit"""
        a, b = pics.get(c, 'icon_chr_p_%s_%dp1c' % (c, o + 1)), pics.get(c, 'load_stl_p_' + c + ('_%dp1c' % (o + 1) if o else ''))
        if a is None:
            return None
        q, corner = (no_shadow(a), (0, 0)) if b is None else whole(a, b, None if o else pics.get(c, 'img_p_' + c))
        return q, (FACE[c][o][0] + corner[0], FACE[c][o][1] + corner[1])
    wear = {c: outfit(code, c) for c in ('1p', '2p', '3p')}
    pictures = {w: complete(*w) for w in {*wear.values(), (main, 0)}}
    for costume, w in wear.items():
        if pictures[w]:
            put('menu/jp/battle/chara_image/p_%s_%s.gim' % (code, costume), fight(*pictures[w], w[0] in HORNS))
    if pictures[main, 0]:
        p, face = pictures[main, 0]
        figure = select(p, face, SMALL.get(main, FIGURE))
        put('menu/jp/character_select/chara2/p_%s_1p.gim' % code, figure)
        if code not in ID:
            put('menu_add/%s/art.gim' % code, figure)
            put('menu/jp/arcademode/arcade_last_chara_tim2/arcade_last_%s.gim' % code, last(p, face, retail or disc))
            for x in 'tb':
                put('menu/jp/talkevent/tim2/chara/%s_talk_%s.gim' % (x, code), talk(p, face, retail or disc, x))
        at = ('menu/menu_pk_free_battle_gim_2.bin', 11 + ID[code]) if code in ID else 'menu_add/%s/tile.gim' % code
        if (gim := old(at)[1]) is not None:
            put(at, tile(p, face, gim_encode.decode(gim)))
        put('menu/jp/story_mode/chara2/p_%s_1p.gim' % code, place(p, (64 * SHARP, 64 * SHARP), .28 * SHARP, face, (20 * SHARP, 38 * SHARP)))      # (the VS screen shows the left 40 x 59)
        put('menu/jp/common/chara_face_in_name/p_%s_face_in_name.gim' % code, strip(p, .33, face, False))
        put('menu/jp/common/chara_face_in_name_r/p_%s_face_in_name_r.gim' % code, strip(p, .33, face, True))
    return out


def main(argv):
    from concurrent.futures import ProcessPoolExecutor
    nt, disc, out = argv[:3]
    from .cast import CAST
    codes = argv[3:] or sorted(set(CAST) | {'gst130', 'sev100', 'eht100'})
    with ProcessPoolExecutor(int(os.environ.get('NTMOD_JOBS', 6))) as pool:
        for code, n in zip(codes, pool.map(_one, [(nt, disc, out, c) for c in codes])):
            print(code, n, 'pictures', flush=True)


def _one(job):
    nt, disc, out, code = job
    import charmod
    from .archive import NTArchive
    folder = os.path.join(out, code)
    os.makedirs(folder, exist_ok=True)
    got = make(Pictures(NTArchive(nt)), charmod.Disc(disc), code)
    for k, im in got.items():
        im.save(os.path.join(folder, k + '.png'))
    return len(got)


if __name__ == '__main__':
    main(sys.argv[1:])
