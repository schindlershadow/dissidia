"""NT's stone, rock, metal, wood and grass on 012's stages, from the player's own NT install: one mod for all stages (docs/nt-stages.md).

    python3 -m ntmod.stages NT_FOLDER WORK OUT_FOLDER

012's picture keeps its layout, colours and mean light; NT's structure goes on it, matched by material. The game makes its raised surfaces from light and
dark, so each picture brings <id>.shape.png, what the shape is worked out from (docs/GRAPHICS.md "Raised surfaces"): 012's own, for bare rock halfway to NT's.
The skies are ntmod/skies.py.
"""
import io
import json
import os
import sys
import threading
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates

from . import g1t
from .archive import gmpk_split

VERSION = 4
S = 1024                          # texels of a new picture's longer side, at least
# the pack the pictures were made on, at the commit they were made on: 57 MB of its 1.1 GB
PACK = 'https://raw.githubusercontent.com/schindlershadow/dissidia-hd-textures/ef1773c2091f62474f3505b84cd45b11474d5799/textures/%s.png'

# material: (NT stage, package part, picture), contrast, how large what it brings may be in texels, how often it repeats; one or more on top of each other
MATERIALS = {
    'cliff2': [(('S11', 0, 53), .24, 60, 1)],
    'rubble': [(('S11', 0, 142), .20, 40, 1)],
    'brick': [(('S11', 0, 109), .045, 6, 1)],            # only fine grain: blotches would melt the joints of the raised surface
    'crag': [(('S03', 0, 41), .13, 25, 1)],
    'dirt': [(('S06', 0, 32), .09, 30, 1), (('S11', 0, 109), .06, 60, 1)],
    'stone': [(('S11', 0, 109), .10, 50, 1), (('S07', 0, 431), .05, 20, 2)],
    'marble': [(('S11', 0, 56), .055, 50, 1)],
    'plaster': [(('S11', 0, 103), .09, 50, 1)],
    'metal': [(('S07', 0, 132), .10, 40, 1), (('S07', 0, 90), .06, 20, 2)],
    'steel': [(('S07', 0, 90), .09, 30, 1), (('S07', 0, 273), .06, 40, 1)],
    'wood': [(('S03', 0, 8), .12, 30, 1)],
    'planks': [(('S03', 0, 8), .12, 30, 1)],             # turned: TURNED
    'grass': [(('S01', 0, 64), .13, 20, 2), (('S13', 0, 333), .12, 30, 1)],
    'bark': [(('S09', 0, 16), .18, 40, 1)],
    # Lunar Subterrane
    'moon ground': [(('S04', 0, 112), .10, 40, 1), (('S04', 0, 65), .045, 8, 2)],
    'moon wall': [(('S04', 0, 104), .21, 60, 1)],
    'moon rock': [(('S04', 0, 15), .13, 24, 1)],
    'moon ice': [(('S04', 0, 2), .06, 30, 1)],           # only the cloudy inside of NT's
}
TURNED = {'planks'}
BARE = {'cliff2', 'crag', 'rubble', 'moon ground', 'moon wall', 'moon rock', 'moon ice'}   # raised halfway to NT's

# 012's stage: material: pictures. '!': less of 012's own fine drawing stays (it was soft)
TABLE = {
    'one00': {
        'stone': (
            '027f3cc164ff3da7 26e47f20e5010e99 28c534600652366b 2de26e62083a11b6 424ce5b853baa512 44950d6546c5dabc 539660184f62b100 57795f5123bdb18c '
            '57dd36f712fbfd1f 92ba9a70402b37cb 977d1993764c3b3f 9e5259f666415768 a1ba4e33471af5f9 ca794ba6afda7d77 d09c86253dcf6422 e9a1672dcb6eced8 '
            'ec3f27bc06a75fc4 e4c01b4f1cf02f96 16af30d15d9277b1 d7459a739928ca4b b4356540bd29669d fbbdae4ec6bb67fd'),
    },
    'thr00': {
        'stone': '31bea33f782a8f19 ce1fb82352c4e6be ad1288db0566480c 7154b99d598003b0 b1e4a71372cf5b7a aadedf821cf9140e',
    },
    'fiv00': {
        'stone': (
            '001b77be1d726043 09af12ca0178499d 298d29926b49c093 38307583948b3804 3cf50c1d28db7121 3d850448698f1539 42f719eb86895a3b 607680659b8b41eb '
            '6a085afddb22fa34 7b02b213803c8523 a4c46c6d3dcad98f c782edcb952e83d2 f114c0d97e915423 19149ab974a32c92'),
        'rubble': '3179fa2219c8ccf7',
        'grass': 'eeff11e537eb4687',
        'planks': '25b5447bd45d1184',
    },
    'six00': {
        'metal': (
            '0eb45e1231147c20 114cf30c568ea9e7 13d788fbabea3077 1a174d490f98a3ff 282f74e77f4e6d95 2ca70e442ba0f2ec 328852ae8b7a6fcc 3d0060c37edf25fc '
            '3dce87778a742f7e 452a25af615604eb 558437ddf25db807 55e2ed4f6ed4c422 590ba5392524c885 6d4fb20008f372f3 82f665eaf99e4463 86a7aa492ea705f0 '
            '8bd1a352b83f4abe 8c15ef631565795f aa510877ae041963 bd99f599936ee643 c102bd75d28aa364 cf0aafdc99f0f0e4 d28cb333044d83b8 de0656bf8af5a077 '
            'fc50966ef3a5ea29'),
    },
    'sev00': {
        'crag': '371547e036c56fb8 44405d7798f91d01 7d42926ff203e7dc 87217f0cfc828aa6 f8a85609333875e1',
        'cliff2': '99f2136e8945e521 95aa4f6b90da799f 7d84cb368a61c7cd e43513bce04a085b',
        'dirt': '00814fad5bc74bb3 7755ed38f7a611f7 d13889c241f2c17d e44c601c4163346f',
    },
    'eht00': {
        'stone': (
            '2028434c2bd78659 22e96a4f4d6c9246 4cd297fed744e959 5244b05fa6aea95e 64e915e20f76c22e 65a06bc4cb425954 91832fe2aee0238d ab08d07b8cd1dd2b '
            'bd9d324d754c020e cd31308daba0a54a d202ee8c6360028d d69893b015a978e4 de9a4df83bcee74b e24ba250e2fc43cd e2f58004ca93d280 e487e3d6aabbb862 '
            'e501ea952bba06b7 f52fc6a75642e3e6'),
        'brick': '86f7a1b9009b7f24 ccf07e2fe95b2f33 f24fdc7b4d48ebd3',
        'wood': '04337b366238f077',
        'steel': '0ce5c861f1199404 332a04427d033839 4a60a4266ad85fd4',
    },
    'ten00': {
        'plaster': (
            '061bde9235bf5dda 0ccb68e1810e9493 128808f3419535cd 14ac2050f78a5976 23110e5586a26a08 338789a2001a95a4 3c80e2106da934c7 46759f19499ceaa7 '
            '4e78ab8b6cec8504 603a4c422985d417 6c8b9bf9435e9f43 7b57ecc0ec530cea 8475627e0858f9b7 87185b5828707852 953fcce62635ceaa 9b7438159586b974 '
            'b197f7b397e7ae00 beae3b3cdc33c754 dff743919d026b6f e496da98edda8e54 e8378e97d90695db f3760199a5d8fae3 f8dc1a6bd284cc6f 09758cba0b268c26'),
        'cliff2!': '2d92ecc79b3a44ae f9a4dbe8ab204c56',
    },
    'twe00': {
        'steel': (
            '0477ec4b73152ae8 062eb39831efbb90 09c0ef662fe05bda 112c3a127a099132 122b09292525ae66 1d6cb9da5a9ce838 2575b6eca6c34d65 2e8d129d2b07c4d4 '
            '38ffc0b6892e4f0b 3b428525a9df40f5 47490422b65bf319 48c7633fe676b33b 4e7a776559967739 60743d31524aabfd 681d73afbddc7d96 69e0422462f98ba5 '
            '6b7decd0e3d54770 6d9eb3eac9a5a738 7381892dd2610d85 7a5b0ebf0daa024f 81e0ba1ac64e8d5e 974338e5baea6e97 a242030713ce5e8f b3b0cb4878cd5ed4 '
            'c02d7549560347d3 e22053a906a775c7 f205853ccd657192 f5d471798f51e74b 8188b4290bf54209'),
    },
    'thn00': {
        'marble': (
            '0097b1da884f6a51 0e983fe85d48437c 4d3a9cd7b21284ca 81d45b8691fd29cc 96d150e9ec136d96 ae0de404f719e3ea bcd2789458ed0783 da8d508c364eaaf0 '
            'b8e7c8798969bbff d371490e16a9bb7f 2d007fe45b94f777'),
        'stone': '0d0445e23628dfdf 3657785eaf4aac2c 34a9f64cd93bfc63',
        'steel': 'b95dde5bc7442e74',
    },
    'vsi00': {
        'wood': '177c4f4dd13057c5 3ac628b017ee8260 5285266280825fdf fe972d4a94c70695 de1da20172af5519',
        'planks': '15d5c01ebc0d5d3d 96ef4619ba69c62d 9a2bab4561b39f76 dcc56dd129f80345',
        'cliff2': '364761823d27e543 37bf4956b3e6eb31',
        'steel': '05157681fb7ef228 5e4792db728955ad',
    },
    'vni00': {
        'stone': '017e11a21664c5af 524d01af68899514 5cc74db971f4e093 eda02a3fd5474473 dc54968e62c834f9',
        'wood': '24ea28c563d8d6c4',
        'planks': '107af96119bc8ae4 74e6878e4fb285dd 7531e37e4a58de57 cfdfdd06661b6fd9 d1d065c29d86cd33 432ba00f06a8ca81 f1a40216ccc09cbd',
    },
    'vth00': {
        'stone': (
            '24b650d560781aeb 30df708d31451a4c 574d4b169fdf7c90 5e9b6511c074bad3 646ad46c6ad282f1 7af4cc17b9c49da0 92c41c1c07729bc7 a25a35e5f5e30639 '
            'aa839d1ad95034ab e66d9a52197b1e88'),
        'cliff2': '6d9bbba827704804',
        'bark': 'b7c687fa5c63d2e6',
        'grass': '17647b2a48b18a9e 08b1e0796535de45',
        'planks': '6daa0e0ad8a1eb41 ae6970728b46c1ad',
    },
    'vtw00': {
        'steel': '38e1e67061e54424 d321cf89a8bfea6d',
        'stone': '33d9aacb8c4edff4 42f11048c387c48e',
    },
}
# Lunar Subterrane, the one stage both games have: picture: (material, how much of its own fine drawing stays, the rest is blurred by so many texels, where)
MOON = {
    '047525fd75747318': ('moon ground', 1.0, 1, ''), '4bddc42bffc16d43': ('moon ground', 1.0, 1, ''),
    '688d3cc1364b708a': ('moon ground', 1.0, 1, ''), '5425482cac6d4093': ('moon ground', 1.0, 1, ''),
    'e021965422b88738': ('moon wall', .6, 14, ''), 'e34a8800cfcb27de': ('moon wall', .6, 14, ''), 'a5a7e8d7d3c64619': ('moon wall', .6, 14, ''),
    'c3e94862ece6e77b': ('moon wall', .6, 14, 'foot'),   # the ground from its lower part on
    '2d4f9ce7e09f97b3': ('moon wall', .55, 14, 'top'),   # its upper half only
    'fc575e7492be4a5c': ('moon rock', 1.0, 1, ''),
    '6b95c5e48e54de8e': ('moon ice', 1.0, 1, ''), '806052ec2c403c7e': ('moon ice', 1.0, 1, ''), 'e44c7b24be6a4a4b': ('moon ice', 1.0, 1, ''),
}
EARTH, EARTH_MAP = '9ffe6b6c03f882f9', ('S04', 0, 42)


class Base:
    """012's pictures by id, the larger the better: from the HD pack in the work folder, else (its ASTC form, no pack) those few downloaded, else the disc's own"""
    def __init__(self, work, disc, fetch=None):
        self.folders = [os.path.join(work, 'mods', 'texpacks', 'recomp-hd'), os.path.join(work, 'mods', 'textures')]
        self.disc, self.fetch, self.own, self.offline, self.small, self.lock = disc, fetch or download, {}, False, set(), threading.Lock()

    def image(self, stage, key):
        for f in self.folders:
            if os.path.isfile(p := os.path.join(f, key + '.png')):
                return Image.open(p).convert('RGBA')
        if not self.offline:
            try:
                return Image.open(io.BytesIO(self.fetch(PACK % key))).convert('RGBA')
            except Exception as e:                           # no network: once is enough
                self.offline = True
                print('the HD pictures could not be downloaded (%s): the disc\'s own are used' % e, flush=True)
        with self.lock:
            if stage not in self.own:
                import texpack_extract as T
                self.own[stage] = {'%016x' % t['id']: t['rgba'] for g in T.gim_blobs(bytes(self.disc.read('map/%s.gmo' % stage))) if (t := T.decode_gim(g))}
            self.small.add(key)
        im = Image.fromarray(np.ascontiguousarray(self.own[stage][key]), 'RGBA')
        return im.resize((im.width * 4, im.height * 4), Image.LANCZOS)


def download(url):
    import fetch_textures
    with fetch_textures.http(url, 30) as r:
        return r.read()


def packages(nt, want):
    """{(stage, part, picture): RGBA uint8} of NT's stage packages, one package (300 MB) in memory at a time"""
    out = {}
    for stage in sorted({k[0] for k in want}):
        parts = gmpk_split(nt.read('stage/%s_00/%s_00.gmpk' % (stage, stage)))
        for k in want:
            if k[0] == stage:
                out[k] = np.asarray(Image.fromarray(g1t.decode(parts[k[1]][1], k[2])).convert('RGBA'))
    return out


def unit(im):
    return np.asarray(im).astype(np.float32) / 255


def enlarge(im, size):
    """colour and alpha apart: together, the colour under clear parts goes black"""
    if im.size != size:
        a = im.getchannel('A').resize(size, Image.LANCZOS)
        im = im.convert('RGB').resize(size, Image.LANCZOS)
        im.putalpha(a)
    return unit(im)


def structure(picture, contrast, wide, times, turned=False):
    """the logarithm of a picture without what is larger than `wide` texels, S x S, repeats"""
    g = unit(picture)[..., :3].mean(-1)
    if turned:
        g = g.T
    g = np.asarray(Image.fromarray(g).resize((S // times, S // times), Image.LANCZOS))
    g = np.log(np.maximum(np.tile(g, (times, times)), 0) + .03)
    g -= gaussian_filter(g, wide, mode='wrap')
    return np.clip(g / max(g.std(), 1e-6) * contrast, -3 * contrast, 3 * contrast)


def same_light(new, old):
    return new * old.mean((0, 1)) / np.maximum(new.mean((0, 1)), 1e-4)


def surface(im, stage, material, log):
    """012's picture with the structure `log` in it"""
    w, h = im.size
    k = max(1, S // max(w, h))
    o = enlarge(im, (w * k, h * k))
    c, log = o[..., :3], np.tile(log, (-(-h * k // S), -(-w * k // S)))[:h * k, :w * k]
    lamp = gold = 0
    if stage == 'twe00':                                 # the fortress's red lamps
        lamp = np.clip((c[..., 0] - c[..., 1] - .08) / .08, 0, 1) * np.clip((c[..., 0] - .6) / .15, 0, 1)
    if stage in ('one00', 'eht00'):                      # gilded: nearly spared
        hi, lo = c.max(-1), c.min(-1)
        gold = np.clip(((hi - lo) / np.maximum(hi, .02) - .2) / .1, 0, 1) * (c[..., 0] > c[..., 2]) * .85
    base = c
    if material.endswith('!'):
        base = .6 * c + .4 * np.dstack([gaussian_filter(c[..., q], 10) for q in range(3)])
    new = same_light(base * np.exp(log * (1 - lamp) * (1 - gold))[..., None], c)
    return np.dstack([np.clip(new, 0, 1), o[..., 3]])


def moon(im, log, ground, keep, soft, where):
    """the same for Lunar Subterrane"""
    o = enlarge(im, (S, S)).copy()
    c, y = o[..., :3], (np.arange(S) / S)[:, None]
    if where == 'foot':
        low = np.clip((y - .62) / .15, 0, 1)
        log = log * (1 - low) + ground * low
    base = keep * c + (1 - keep) * np.dstack([gaussian_filter(c[..., q], soft, mode='wrap') for q in range(3)])
    new = same_light(base * np.exp(log)[..., None], c)
    o[..., :3] = np.clip(np.where(y[..., None] < .5, new, c) if where == 'top' else new, 0, 1)
    return o


def earth(im, chart):
    """NT's map of the world on a ball as large and as lit as 012's"""
    o = unit(im.resize((S, S), Image.LANCZOS)).copy()
    m = unit(chart)[..., :3]
    h, w = m.shape[:2]
    y, x = (np.mgrid[:S, :S] + .5) / S * 2 - 1
    r = np.sqrt(x * x + y * y)
    f = np.minimum(r, .999) / np.maximum(r, 1e-6)
    x, y = x * f, y * f
    z = np.sqrt(np.maximum(1 - x * x - y * y, 0))
    u, v = ((np.arctan2(x, z) - 1.5) / (2 * np.pi) % 1) * w, (np.arcsin(np.clip(y, -1, 1)) / np.pi + .5) * (h - 1)
    e = np.dstack([map_coordinates(m[..., q], [v, u % w], order=1, mode='grid-wrap') for q in range(3)]) * (.55 + .45 * z[..., None])
    ball = o[..., 3] > .5
    e *= o[..., :3][ball].mean() / e[ball].mean()
    return np.dstack([np.clip(e, 0, 1), np.clip((1 - r) * S / 3, 0, 1) if o[..., 3].min() < .1 else o[..., 3]])


def shape(old, new, bare):
    """what the game makes the raised surface from, at most 512 texels"""
    s = min(1, 512 / max(old.size))
    size = tuple(max(1, round(x * s)) for x in old.size)
    small = lambda im: np.asarray(im.convert('RGB').resize(size, Image.LANCZOS)).astype(np.float32)
    a = small(old)
    if bare:
        a = (a + 1) ** .5 * (small(new) + 1) ** .5 - 1
    return Image.fromarray((np.clip(a, 0, 255) + .5).astype(np.uint8))


def picture(a):
    return Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))


def workers():
    return max(1, min(6, (os.cpu_count() or 2) // 2))


def complete(folder, version=VERSION):
    try:
        with open(os.path.join(folder, 'mod.json'), encoding='utf-8') as f:
            return json.load(f).get('version') == version
    except (OSError, ValueError):
        return False


def write_mod(folder, name, version, source, words):
    with open(os.path.join(folder, 'mod.json'), 'w', encoding='utf-8') as f:
        json.dump({'name': name, 'enabled': True, 'version': version, 'source': source, 'description': words}, f, indent=1)


def write(nt, base, folder, source='Dissidia NT install', progress=lambda part: None):
    """the mod `folder` (mod.json + install/textures/) -> how many pictures it has. mod.json is written last: it says that all is there"""
    out = os.path.join(folder, 'install', 'textures')
    os.makedirs(out, exist_ok=True)
    nts = packages(nt, {x[0] for v in MATERIALS.values() for x in v} | {EARTH_MAP})
    progress(.3)
    logs = {k: sum(structure(nts[p], c, w, t, k in TURNED) for p, c, w, t in v) for k, v in MATERIALS.items()}
    todo = [(m, k, i) for m, d in TABLE.items() for k, v in d.items() for i in v.split()] + [('for00', MOON[i][0], i) for i in MOON] + [('for00', 'Earth', EARTH)]
    done = []

    def one(job):
        stage, material, key = job
        im = base.image(stage, key)
        if key == EARTH:
            new = earth(im, nts[EARTH_MAP])
        elif stage == 'for00':
            _, keep, soft, where = MOON[key]
            new = moon(im, logs[material], logs['moon ground'], keep, soft, where)
        else:
            new = surface(im, stage, material, logs[material.rstrip('!')])
        new = picture(new)
        new.save(os.path.join(out, key + '.png'))
        shape(im, new, material.rstrip('!') in BARE or key == EARTH).save(os.path.join(out, key + '.shape.png'))
        done.append(key)
        progress(.3 + .7 * len(done) / len(todo))
    with ThreadPoolExecutor(workers()) as ex:
        list(ex.map(one, todo))
    write_mod(folder, 'Dissidia NT stage surfaces', VERSION, source,
              "NT's stone, rock, metal, wood and grass on the surfaces of %d stages. Shape, colours and collision stay as they are." % (len(TABLE) + 1))
    return len(done)


def tool(argv, make):
    """NT_FOLDER WORK OUT_FOLDER"""
    import charmod
    import discdir
    from .archive import NTArchive
    disc = charmod.Disc(discdir.disc_dir(argv[1]))
    print(make(NTArchive(argv[0]), Base(argv[1], disc), argv[2]))


if __name__ == '__main__':
    tool(sys.argv[1:], write)
