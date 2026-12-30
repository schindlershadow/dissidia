"""NT's menu pictures of a fighter in place of 012's portraits: in a fight, on the character select screen, VS faces, name bars.

    python3 -m ntmod.portraits NT_FOLDER DISC OUT_FOLDER [CODE ...]      # OUT_FOLDER/<012 code>/<picture id>.png

NT's pictures (screenlayout/<menu>/*.kslt, one file per outfit in D02_FORM_p_<code>):
    icon_chr_p_<code>_<outfit>1c   360 x 676, in colour, cut off at the sides, with a drop shadow; every fighter at one size
    load_stl_p_<code>[_<outfit>1c] 760 x 968, the same picture whole, in one colour with a dot screen and a white rim
    img_p_<code>                   800 x 800, whole and in colour; eight fighters only
whole() gives the cut-off picture its sides back: the shape and light of load_stl, the colours carried on from icon_chr.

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
SCALE = 0.24                                  # icon_chr -> 012's fight portrait: heads as big as 012's
HUD, SELECT, SHARP = 4, 3, 4                  # times 012's size
# where the face is in icon_chr (px), by NT code and outfit; all are drawn at one size
OPAQUE = 14, 338                              # its columns that are not half see-through
FACE = {
    'dlc110': [(172, 185), (158, 185)], 'dlc120': [(165, 175), (200, 180)], 'eht100': [(175, 180), (165, 185), (168, 185)], 'eht200': [(172, 185), (188, 185)],
    'ele100': [(155, 175), (180, 185), (155, 180)], 'fiv100': [(172, 180), (195, 185), (172, 185)], 'fiv200': [(160, 160), (155, 160)],
    'for100': [(190, 180), (170, 180)], 'for101': [(135, 175), (165, 185)], 'for110': [(150, 170), (200, 180), (180, 180)], 'for200': [(168, 175), (165, 165)],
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


def whole(a, b):
    """(the picture with its sides, where a's corner is in it): a = icon_chr, b = load_stl"""
    from scipy.ndimage import binary_erosion, gaussian_filter, gaussian_filter1d
    from scipy.sparse import csr_matrix
    from scipy.sparse.linalg import spsolve
    _, s, x, y = align(a, b, np.arange(1.1, 1.42, .02))
    _, s, x, y = align(a, b, np.arange(s - .015, s + .016, .005))
    a = no_shadow(a.copy())
    pad, top = int(np.ceil(max(x / s, 0))) + 4, int(np.ceil(max(y / s, 0))) + 4
    W, H = max(int(b.shape[1] / s) + 8, pad + a.shape[1]), max(int(b.shape[0] / s) + 8, top + a.shape[0])
    q = _premultiplied(b, (W, H), (s, 0, x - pad * s, 0, s, y - top * s))
    alpha = q[..., 3]
    light = gaussian_filter(q[..., :3].mean(2), 1.2)
    screen = np.clip((np.arange(H)[:, None] / H - .5) / .1, 0, 1)                      # the dot screen is in the lower half
    light = light * (1 - screen) + gaussian_filter(light, 2) * screen
    C = np.zeros((H, W, 4), np.float32)
    C[top:top + a.shape[0], pad:pad + a.shape[1]] = a
    left, right = pad + OPAQUE[0], pad + OPAQUE[1]
    solid = np.zeros((H, W), bool)
    solid[top + 4:top + a.shape[0] - 4, left:right] = True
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
    ext = np.stack([r, (tone - LUMA[0] * r - LUMA[2] * bl) / LUMA[1], bl, gaussian_filter(binary_erosion(alpha > 235, iterations=4).astype(np.float32), 1.2) * 255], 2)
    # a where there is a, over 24 px at the cuts where the figure goes on beyond them
    d = np.zeros((H, W), np.float32)
    d[top:top + a.shape[0], left:right] = 1
    d *= np.clip(np.minimum(np.arange(W) - left, right - np.arange(W)) / 24, 0, 1)
    out = ext * (1 - d[..., None]) + C * d[..., None]
    yy, xx = np.mgrid[:H, :W]
    end = top + a.shape[0] - 8
    x0, x1 = pad + (84 - x) / s, pad + (b.shape[1] - 84 - x) / s                      # load_stl runs out softly 84 px from its sides
    low = np.where((xx < left) | (xx > right - 24), top + (b.shape[0] * .84 - y) / s, end)      # ... and at 84 % of its height
    out[..., 3] *= np.clip((low - yy) / 60, 0, 1) * np.clip((yy - top - 4) / 24, 0, 1)
    out[..., 3] *= np.where((xx >= left) & (xx < right - 24), 1, np.clip(np.minimum(xx - x0, x1 - xx) / 40, 0, 1))
    return np.clip(out, 0, 255), (pad, top), end


def one_piece(q, at):
    """without what hangs loose beside the head (a far shoulder, a blade behind)"""
    from scipy.ndimage import label
    n = label(q[..., 3] > 60)[0]
    x, y = at
    q[..., 3] *= n == np.bincount(n[y - 20:y + 20, x - 20:x + 20].ravel()).argmax()
    return q


def fight(p, face):
    """012's cut-out: the lower end an ellipse, the hair free above it"""
    m, n = HUD, 128 * HUD
    yy, xx = np.mgrid[:p.shape[0], :p.shape[1]]
    p[..., 3] *= np.clip(np.minimum(np.minimum(xx - OPAQUE[0], OPAQUE[1] - xx), yy - 4) / 24, 0, 1)      # soft where NT's picture is cut
    q = place(p, (n, n), SCALE * m, face, (66.5 * m, 78 * m))
    y, x = (np.mgrid[:n, :n] + .5) / m
    down = np.clip((79.6 - y) / 9, 0, 1)
    width = np.where(y > 101, -9, np.where(y > 79.6, 18 * np.sqrt(np.clip(1 - ((y - 79.6) / 21.4) ** 2, 0, 1)), 18 + 30 * down * down * (3 - 2 * down)))
    q[..., 3] *= np.clip((width - abs(x - 66.5)) * m / 2 + .5, 0, 1)
    return one_piece(q, (int(66.5 * m), 78 * m))


def tile(p, face):
    """Quick Battle's grid: 32 x 64, the head in the upper 45 rows, round below"""
    w, h = 32 * HUD, 64 * HUD
    q = place(p, (w, h), .2 * HUD, face, (16 * HUD, 25 * HUD))
    y, x = (np.mgrid[:h, :w] + .5) / HUD
    q[..., 3] *= np.clip((1 - np.hypot((x - 16) / 17.5, np.maximum(y - 25, 0) / 20)) * 17 * HUD / 2 + .5, 0, 1)
    return q


def strip(p, scale, face, right):
    """012's name bar: the eyes at one end, the rest runs out towards the other"""
    q = place(p, (128 * SHARP, 32 * SHARP), scale * SHARP, face, ((98 if right else 30) * SHARP, 20 * SHARP))
    x = (np.arange(128 * SHARP) + .5) / SHARP
    q[..., 3] *= np.clip(((x - 20) if right else (108 - x)) / 24, 0, 1)
    return q


def outfit(recipe_code, costume):
    """(NT code, outfit 0..3) an NT model of the 012 costume wears"""
    from .cast import COSTUMES
    code = NT_CODE.get(recipe_code, FIGHT.get(recipe_code, recipe_code))
    v = COSTUMES.get(recipe_code, {}).get(costume, {}).get(0)
    if v is None:
        return code, 0
    name = v if isinstance(v, str) else v[0]
    return name.split('_')[0], int(name.split('_')[1][0]) - 1


def make(pics, disc, code):
    """{picture id: RGBA} for one fighter"""
    import menu_pack
    import texpack_id
    out = {}

    def put(asset, p):
        try:
            gim = bytes(disc.read(asset) if isinstance(asset, str) else menu_pack.entry(menu_pack.parse(disc.read(asset[0])), asset[1]))
        except (KeyError, OSError, ValueError):
            return
        out['%016x' % texpack_id.gim_id(gim)[0]] = Image.fromarray(np.clip(p, 0, 255).astype(np.uint8))
    icon = lambda c, o: pics.get(c, 'icon_chr_p_%s_%dp1c' % (c, o + 1))
    for costume in ('1p', '2p', '3p'):
        c, o = outfit(code, costume)
        if (p := icon(c, o)) is not None:
            put('menu/jp/battle/chara_image/p_%s_%s.gim' % (code, costume), fight(no_shadow(p), FACE[c][o]))
    c = NT_CODE.get(code, code)
    a, b, big = icon(c, 0), pics.get(c, 'load_stl_p_' + c), pics.get(c, 'img_p_' + c)
    face = FACE[c][0]
    if a is None or b is None:
        return out
    put(('menu/menu_pk_free_battle_gim_2.bin', 11 + ID[code]), tile(no_shadow(a.copy()), face))
    n = 256 * SELECT
    if big is not None:                       # (img_p is icon_chr's picture too, smaller)
        _, s, x, y = align(a, big, np.arange(.5, 1.05, .02))
        q, at, end = no_shadow(big), (face[0] * s + x, face[1] * s + y), big.shape[0]
    else:
        q, (px, py), end = whole(a, b)
        at, s = (face[0] + px, face[1] + py), 1
        q = one_piece(q, at)
    top = 84                                  # the face as high as 012's, the figure down to the picture's end
    scale = (258 - top) / (end - at[1])
    put('menu/jp/character_select/chara2/p_%s_1p.gim' % code, place(q, (n, n), scale * SELECT, at, (128 * SELECT, top * SELECT)))
    put('menu/jp/story_mode/chara2/p_%s_1p.gim' % code, place(q, (64 * SHARP, 64 * SHARP), .28 / s * SHARP, at, (20 * SHARP, 38 * SHARP)))      # (the VS screen shows the left 40 x 59)
    put('menu/jp/common/chara_face_in_name/p_%s_face_in_name.gim' % code, strip(q, .33 / s, at, False))
    put('menu/jp/common/chara_face_in_name_r/p_%s_face_in_name_r.gim' % code, strip(q, .33 / s, at, True))
    return out


def main(argv):
    from concurrent.futures import ProcessPoolExecutor
    nt, disc, out = argv[:3]
    from .cast import CAST
    codes = argv[3:] or sorted(set(CAST) | {'gst130', 'sev100', 'eht100'})
    with ProcessPoolExecutor(min(6, os.cpu_count() or 1)) as pool:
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
