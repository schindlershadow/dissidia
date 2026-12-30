"""NT's menu pictures of a fighter in place of 012's portraits: in a fight, on the character select screen, VS faces, name bars.

    python3 -m ntmod.portraits NT_FOLDER DISC OUT_FOLDER [CODE ...]      # OUT_FOLDER/<012 code>/<picture id>.png
    NTMOD_JOBS=N           how many fighters at once (6)
    NTMOD_ESRGAN=FOLDER    where realesrgan-ncnn-vulkan is: NT's pictures are smaller than a big screen shows them; without it they come out softer

NT's pictures (screenlayout/<menu>/*.kslt, one file per outfit in D02_FORM_p_<code>):
    img_form_p_<code>_<NN>         772 x 772, in colour, the whole figure with weapons; NN: FORMS[outfit][colour], every outfit of a fighter in one pose
    icon_chr_p_<code>_<outfit>1c   360 x 676, in colour, a closer view cut off at the sides and often at the top, with a drop shadow
(load_stl_p_<code>, 760 x 968, is icon_chr's picture whole, but in one colour with a dot screen.)

What 012 shows of its slots (test cards, 30 Dec): the fight portrait's columns 29.. on the left side and ..104 on the right, rows 0-109; of the select
picture columns 0-220, the first 48 fading, rows 0-235. The grid tile's rows from 50 are no picture: the game takes the frame's colours from there.

KSLT: "TLSK3100", u32 count at +8; from 0x40 0x38 bytes per picture, then 0x14 per picture (first u32: where it is), then the names. A picture: u32 kind
(0 = BGRA, 1 / 2 / 3 = DXT1 / 3 / 5), u16 width, u16 height, u32 size at +0x1C, data from +0x48.
"""
import io
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

X = 4                                         # enlarge()
HUD, SELECT, SHARP = 8, 6, 8                  # times 012's size
FORMS = (0, 1, 2), (3, 5, 6), (4, 9, 10), (11, 12, 13)
# in img_form (px): the face's middle and the head's height without what stands up from it
HEAD = {
    'dlc110': (390, 228, 76), 'dlc120': (395, 243, 75), 'eht100': (393, 235, 74), 'eht200': (368, 225, 68), 'ele100': (354, 300, 120), 'fiv100': (404, 238, 78),
    'fiv200': (383, 232, 65), 'for100': (455, 215, 72), 'for101': (285, 285, 75), 'for110': (391, 245, 78), 'for200': (388, 235, 72), 'nin100': (370, 320, 86),
    'nin200': (374, 245, 72), 'one100': (389, 230, 75), 'one200': (411, 228, 64), 'sev100': (427, 230, 80), 'sev200': (390, 225, 68), 'six100': (403, 235, 80),
    'six200': (387, 268, 62), 'ten100': (420, 225, 82), 'ten110': (381, 230, 74), 'ten200': (397, 222, 78), 'thr100': (415, 295, 85), 'thr200': (371, 238, 70),
    'tht100': (418, 240, 78), 'twe100': (413, 232, 80), 'two100': (404, 255, 80), 'two200': (387, 245, 72)}
# horns and the like that belong to a face: left, right and top (px) to be all in the fight portrait
KEEP = {'one100': (345, 440, 55), 'one200': (243, 590, 170), 'eht200': (262, 535, 140), 'two200': (300, 445, 180)}
FACE = {                                      # the face in icon_chr (px), first outfit
    'dlc110': (172, 185), 'dlc120': (165, 175), 'eht100': (175, 180), 'eht200': (172, 185), 'ele100': (155, 175), 'fiv100': (172, 180), 'fiv200': (160, 160),
    'for100': (190, 180), 'for110': (150, 170), 'for200': (168, 175), 'nin100': (185, 180), 'nin200': (168, 180), 'one100': (178, 180), 'one200': (170, 180),
    'sev100': (195, 180), 'sev200': (172, 180), 'six100': (195, 180), 'six200': (172, 165), 'ten100': (175, 180), 'ten110': (178, 180), 'ten200': (172, 175),
    'thr100': (180, 185), 'thr200': (180, 180), 'tht100': (180, 180), 'twe100': (182, 185), 'two100': (180, 180), 'two200': (178, 175)}
OPAQUE = 14, 338                              # icon_chr's columns that are not half see-through
NT_CODE = {'gst130': 'tht100', 'sev110': 'dlc110', 'gst100': 'ele100', 'gst120': 'twe100', 'gst200': 'dlc120'}
ID = {'one100': 1, 'one200': 2, 'two100': 3, 'two200': 4, 'thr100': 5, 'thr200': 6, 'for100': 7, 'for200': 8, 'fiv100': 9, 'fiv200': 10, 'six100': 11, 'six200': 12,
      'sev100': 13, 'sev200': 14, 'eht100': 15, 'eht200': 16, 'nin100': 17, 'nin200': 18, 'ten100': 19, 'ten200': 20, 'gst100': 21, 'gst200': 22, 'for110': 24,
      'sev110': 26, 'ten110': 28, 'gst120': 30, 'gst130': 31}      # 012's fighter ids
FIGHT = {'for100': 'for101'}                  # Cecil starts a fight as the Dark Knight, who stands behind the Paladin in NT's picture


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


def enlarge(pictures, esrgan):
    """X times as large, with Real-ESRGAN if it is there"""
    clean = [Image.fromarray(np.clip(p, 0, 255).astype(np.uint8)) for p in pictures]
    exe = esrgan and os.path.join(os.path.abspath(esrgan), 'realesrgan-ncnn-vulkan' + ('.exe' if os.name == 'nt' else ''))
    if exe and os.path.isfile(exe) and clean:
        with tempfile.TemporaryDirectory() as tmp:
            a, b = os.path.join(tmp, 'in'), os.path.join(tmp, 'out')
            os.mkdir(a)
            os.mkdir(b)
            for i, im in enumerate(clean):
                im.save(os.path.join(a, '%d.png' % i))
            r = subprocess.run([exe, '-i', a, '-o', b, '-n', 'realesrgan-x4plus', '-s', str(X), '-m', os.path.join(os.path.dirname(exe), 'models')],
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
            if r.returncode == 0 and len(os.listdir(b)) == len(clean):
                return [np.array(Image.open(os.path.join(b, '%d.png' % i)).convert('RGBA')).astype(np.float32) for i in range(len(clean))]
            print('WARNING: portraits: the upscaler failed, they will be softer (%s)' % (r.stderr.strip().splitlines() or ['no output'])[-1])
    return [np.array(im.convert('RGBa').resize((im.width * X, im.height * X), Image.LANCZOS).convert('RGBA')).astype(np.float32) for im in clean]


def no_rim(p):
    """img_form (enlarged) without the light line around the figure: its edge takes the colours from further in"""
    from scipy.ndimage import distance_transform_edt
    deep = distance_transform_edt(p[..., 3] > 128)
    far, (y, x) = distance_transform_edt(deep < 3 * X, return_indices=True)
    edge = (deep < 3 * X) & (far < 4 * X)                       # (a horn's tip has nothing further in: it stays)
    out = p.copy()
    out[edge, :3] = p[y[edge], x[edge], :3]
    out[..., 3] = np.where(edge, np.clip((deep - X / 2) / (X / 2), 0, 1) * p[..., 3], p[..., 3])
    return out


def form(pics, code, outfit, colour=0):
    """NT's whole picture of an outfit, or the nearest there is"""
    for n in (FORMS[outfit][colour], FORMS[outfit][0], 0):
        p = pics.get(code, 'img_form_p_%s_%02d' % (code, n))
        if p is not None:
            return p


def fight(p, head, keep=None):
    """012's cut-out: head and shoulders in the ring, its lower half round; what stands up from the head whole. p: img_form, enlarged; head, keep: HEAD, KEEP"""
    m, n = HUD, 128 * HUD
    x0, y0, tall = head
    at = 66.5, 77
    s = 45 / tall
    if keep:
        s = min(s, (at[1] - 3) / (y0 - keep[2]), 61 / max(x0 - keep[0], keep[1] - x0, 1))
    q = place(p, (n, n), s * m / X, (x0 * X, y0 * X), (at[0] * m, at[1] * m))
    y, x = (np.mgrid[:n, :n] + .5) / m
    wide = 62 if keep else 33
    up = np.clip((82 - y) / 12, 0, 1)
    ring = 25 * np.sqrt(np.clip(1 - (np.maximum(y - 78, 0) / 24) ** 2, 0, 1))
    width = np.where(y > 102, -9, ring + (wide - 25) * up * up * (3 - 2 * up))
    q[..., 3] *= np.clip((width - abs(x - at[0])) * m / 2 + .5, 0, 1)
    if not keep:                                                # a blade or a feather that goes on runs out, without a straight cut
        q[..., 3] *= np.clip((wide - abs(x - at[0])) / 6, 0, 1) * np.clip(y / 6, 0, 1)
    from scipy.ndimage import label
    parts, _ = label(q[..., 3] > 24)
    q[parts != parts[int(at[1] * m), int(at[0] * m)], 3] = 0    # bits of a weapon the cut left on their own
    return q


def select(p, head):
    """012's figure: from the top of its head to the thighs, the face near the middle, cut only by the picture's edge"""
    n = 256 * SELECT
    x0, y0, tall = head
    ys, xs = np.nonzero(p[:, int((x0 - tall) * X):int((x0 + tall) * X), 3] > 128)
    top = max(ys.min() / X, y0 - 1.6 * tall)                    # (012 lets long horns and blades run out at the top too)
    end = min(ys.max() / X, y0 + 3.2 * tall)
    s = 249 / (end - top)
    a = p[int(top * X):int(end * X), :, 3] > 128
    middle = np.nonzero(a)[1].mean() / X
    x = np.clip(122 - (middle - x0) * s, 88, 156)               # the whole figure in the middle, as far as the face allows
    return place(p, (n, n), s * SELECT / X, (x0 * X, top * X), (x * SELECT, 7 * SELECT))


def tile(p, face, old):
    """Quick Battle's grid: 32 x 64, the head in the upper 45 rows, round below; old: 012's, for the frame's colours"""
    w, h = 32 * HUD, 64 * HUD
    q = place(p, (w, h), .2 * HUD / X, (face[0] * X, face[1] * X), (16 * HUD, 25 * HUD))
    y, x = (np.mgrid[:h, :w] + .5) / HUD
    q[..., 3] *= np.clip((1 - np.hypot((x - 16) / 17.5, np.maximum(y - 25, 0) / 20)) * 17 * HUD / 2 + .5, 0, 1)
    q[50 * HUD:] = np.repeat(np.repeat(np.asarray(old.convert('RGBA'), np.float32)[50:], HUD, 0), HUD, 1)
    return q


def strip(p, scale, face, right):
    """012's name bar: the eyes at one end, the rest runs out towards the other"""
    q = place(p, (128 * SHARP, 32 * SHARP), scale * SHARP / X, (face[0] * X, face[1] * X), ((98 if right else 30) * SHARP, 20 * SHARP))
    x = (np.arange(128 * SHARP) + .5) / SHARP
    q[..., 3] *= np.clip(((x - 44) if right else (84 - x)) / 20, 0, 1)
    return q


def outfit(recipe_code, costume):
    """(NT code, outfit 0..3, colour 0..2) an NT model of the 012 costume wears"""
    from .cast import COSTUMES
    code = NT_CODE.get(recipe_code, FIGHT.get(recipe_code, recipe_code))
    v = COSTUMES.get(recipe_code, {}).get(costume, {}).get(0)
    if v is None:
        return code, 0, 0
    name, more = (v, {}) if isinstance(v, str) else v
    return name.split('_')[0], int(name.split('_')[1][0]) - 1, int(more.get('colours', '1p1c')[2]) - 1


def make(pics, disc, code, esrgan=None):
    """{picture id: picture} for one fighter"""
    import gim_encode
    import menu_pack
    import texpack_id
    esrgan = esrgan or os.environ.get('NTMOD_ESRGAN')
    main, out = NT_CODE.get(code, code), {}

    def old(asset):
        try:
            gim = bytes(disc.read(asset) if isinstance(asset, str) else menu_pack.entry(menu_pack.parse(disc.read(asset[0])), asset[1]))
            return '%016x' % texpack_id.gim_id(gim)[0], gim
        except (KeyError, OSError, ValueError):
            return None, None

    def put(asset, p):
        if (key := old(asset)[0]) is not None:
            out[key] = Image.fromarray(np.clip(p, 0, 255).astype(np.uint8))
    wear = {c: outfit(code, c) for c in ('1p', '2p', '3p')}
    whole = {w: form(pics, 'for100' if w[0] == 'for101' else w[0], *w[1:]) for w in {*wear.values(), (main, 0, 0)}}
    whole = {w: p for w, p in whole.items() if p is not None}
    close = pics.get(main, 'icon_chr_p_%s_1p1c' % main)
    big = enlarge([*whole.values()] + ([] if close is None else [no_shadow(close)]), esrgan)
    whole = {w: no_rim(p) for w, p in zip(whole, big)}
    for costume, w in wear.items():
        if w in whole:
            put('menu/jp/battle/chara_image/p_%s_%s.gim' % (code, costume), fight(whole[w], HEAD[w[0]], KEEP.get(w[0]) if w[1] == 0 else None))
    if (main, 0, 0) in whole:
        put('menu/jp/character_select/chara2/p_%s_1p.gim' % code, select(whole[main, 0, 0], HEAD[main]))
    if close is not None:
        p, face = big[-1], FACE[main]
        x = np.arange(p.shape[1]) / X
        p[..., 3] *= np.clip(np.minimum(x - OPAQUE[0], OPAQUE[1] - x) / 4, 0, 1)
        at = 'menu/menu_pk_free_battle_gim_2.bin', 11 + ID[code]
        if (gim := old(at)[1]) is not None:
            put(at, tile(p, face, gim_encode.decode(gim)))
        put('menu/jp/story_mode/chara2/p_%s_1p.gim' % code, place(p, (64 * SHARP, 64 * SHARP), .28 * SHARP / X, (face[0] * X, face[1] * X), (20 * SHARP, 38 * SHARP)))      # (the VS screen shows the left 40 x 59)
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
