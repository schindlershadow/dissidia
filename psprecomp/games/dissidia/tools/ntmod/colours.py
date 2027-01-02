"""NT's other colours of an outfit (p_<code>_<o>p2c, p3c) as pictures for the model built from the one in use: nothing of the model is made again.

Each colour has its own meshes, nearly the first one's, but its pictures are numbered anew, some parts are cut in other pieces and a few have their
UVs elsewhere. decoder() paints them into the first one's layout, build.paint() makes the body's atlas of them, and write() puts them into
install/textures/ under ids of their own. install/nt_colours.txt says which stands in for which (runtime/nt_colours.cpp):

    <012's fighter id, an added fighter's code> <costume, 1-9> <outfit> <colour, 1-3> <picture it replaces> <picture> <some of its shades, RRGGBB,..>

The colour is kept per outfit: 012 costumes in the same NT outfit share its pictures.
"""
import functools
import hashlib
import os
import re

import numpy as np

from . import g1m, g1t, prep
from .archive import gmpk_split

COLOURS = 3
# NT gives each lock of Squall's fur one of eight shades in this colour; the model has one place for all of them, so it gets their mean:
# {(outfit, colour, picture): (from this row on, brightness)}
FUR = {('eht100_1p', 2, 16): (.69, .48)}
LIST = 'nt_colours.txt'


def remove(built):
    """takes the colours out of a mod folder again: the list first, so that no picture it names is missing"""
    path = os.path.join(built, 'install', LIST)
    if not os.path.isfile(path):
        return
    with open(path) as f:
        rows = [x.split() for x in f]
    os.remove(path)
    for x in {x[5] for x in rows if len(x) > 5 and x[5] != x[4] and re.fullmatch('[0-9a-f]{16}', x[5])}:
        if os.path.isfile(p := os.path.join(built, 'install', 'textures', x + '.png')):
            os.remove(p)


def name_of(recipe):
    """'six100_2p', 1: the NT outfit and colour a body recipe wears"""
    m = re.match(r'character/p_(\w+\d+_(?:ex)?\dp)(\d)c/', recipe['package'])
    return m[1], int((recipe.get('colours') or '1p%sc' % m[2])[2])


def package(outfit, colour):
    return 'character/p_{0}{1}c/p_{0}{1}c.gmpk'.format(outfit, colour)


def turned(colour, step):
    """the colour `step` places after this one: an EX form in the outfit's second colour goes on from there"""
    return (colour - 1 + step) % COLOURS + 1


def load(nt, path):
    """(G1Ms, pictures, skeleton), None: NT has no such colour, or only its skeleton (Squall's 2p2c)"""
    if path not in nt.by_path:
        return None
    pkg = gmpk_split(nt.read(path))
    g1ms = [b for k, b in pkg if k == 'g1m']
    return (g1ms, next(b for k, b in pkg if k == 'g1t'), g1m.Skeleton.from_g1m(g1ms[0])) if len(g1ms) > 1 else None


def _pictures(mesh):
    return {**mesh.maps, 1: mesh.images[0]}


def _near(x, parts, size):
    """the triangle of `parts` (counted through) at the same place with the same UVs, or -1, per triangle of x: a part cut in other pieces. What only
    lies there is no pair: the cards of hair and fur lie on each other, and another colour can have other ones"""
    from scipy.spatial import cKDTree
    U = np.concatenate([m.uv for m in parts])
    d, j = cKDTree(np.concatenate([m.co[m.tri].mean(1) for m in parts])).query(x.co[x.tri].mean(1), k=12, distance_upper_bound=size / 200)
    off = U[np.minimum(j, len(U) - 1)].mean(2) - x.uv.mean(1)[:, None]
    off = np.where(np.isfinite(d), np.abs(off - np.round(off)).max(2), 9)
    k = off.argmin(1)[:, None]
    return np.where(np.take_along_axis(off, k, 1) < .01, np.take_along_axis(j, k, 1), -1)[:, 0]


def match(A, B):
    """{picture of A's parts: [(UV triangles, picture of B's parts, UV triangles there)]}; A, B: a G1M's parts in two colours"""
    out = {}

    def put(x, y, where, uv):
        theirs = _pictures(y)
        for kind, t in _pictures(x).items():
            if t is not None and theirs.get(kind) is not None and len(where):
                out.setdefault(t, []).append((x.uv[where], theirs[kind], uv))
    same = [m.attrs['part'][0] for m in A] == [m.attrs['part'][0] for m in B]
    size = max(float(np.ptp(m.co[:, 2])) for m in A)
    owner = np.concatenate([np.full(len(m.tri), k) for k, m in enumerate(B)])
    for k, x in enumerate(A):
        if same and np.array_equal(x.tri, B[k].tri):
            put(x, B[k], np.arange(len(x.tri)), B[k].uv)
            continue
        j = _near(x, [B[k]] if same else B, size)
        whose = np.where(j < 0, -1, k if same else owner[j])
        for n in np.unique(whose[whose >= 0]):
            put(x, B[n], np.flatnonzero(whose == n), x.uv[whose == n])
    return out


def _copy(pic, uv, src, at):
    """triangles of src drawn into pic at uv (both n x 3 x 2, v up)"""
    h, w = pic.shape[:2]
    sh, sw = src.shape[:2]
    for q, s in zip(uv * [w, -h] + [0, h], at * [sw, -sh] + [0, sh]):
        lo, hi = np.floor(q.min(0)).astype(int) - 1, np.ceil(q.max(0)).astype(int) + 2
        E = np.array([q[1] - q[0], q[2] - q[0]])
        if abs(np.linalg.det(E)) < 1e-9 or (hi - lo).max() > 2 * max(w, h):
            continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0]), np.arange(lo[1], hi[1]))
        st = (np.stack([x + .5, y + .5], -1) - q[0]) @ np.linalg.inv(E)
        on = (st.min(-1) > -.03) & (st.sum(-1) < 1.03)
        p = s[0] + st[on] @ np.array([s[1] - s[0], s[2] - s[0]]) - .5
        i = np.floor(p).astype(int)
        f = (p - i)[..., None]
        get = lambda dx, dy: src[(i[:, 1] + dy) % sh, (i[:, 0] + dx) % sw].astype(np.float32)
        c = (get(0, 0) * (1 - f[:, 0]) + get(1, 0) * f[:, 0]) * (1 - f[:, 1]) + (get(0, 1) * (1 - f[:, 0]) + get(1, 1) * f[:, 0]) * f[:, 1]
        pic[y[on] % h, x[on] % w] = (c + .5).astype(np.uint8)


def _where(uvs, shape):
    """the texels that triangles (n x 3 x 2 each, v up) use, a texel more around them"""
    from PIL import Image, ImageDraw
    h, w = shape[:2]
    im = Image.new('1', (w, h))
    d = ImageDraw.Draw(im)
    for q in np.concatenate(uvs):
        q = (q - np.floor(q.min(0))) * [w, -h] + [0, h]
        for dx in range(int(q[:, 0].max() > w) + 1):         # (over the picture's edge: goes on at the other side)
            for dy in range(int(q[:, 1].min() < 0) + 1):
                d.polygon([(x - dx * w, y + dy * h) for x, y in q.tolist()], fill=1, outline=1, width=2)
    return np.array(im)


def _sized(pic, shape):
    from PIL import Image
    return pic if pic.shape == shape else np.asarray(Image.fromarray(pic).resize((shape[1], shape[0])))


def decoder(nt, outfit, colour, g1ms, tex, sk, log=print):
    """picture number of the outfit's first colour -> that picture in `colour`. g1ms, tex, sk: the first colour's"""
    got = load(nt, package(outfit, colour))
    if got is None:
        raise KeyError('Dissidia NT has no colour %d of %s' % (colour, outfit))
    g2, tex2, sk2 = got
    to = {}
    for a, b in list(zip(g1ms, g2))[1:]:
        for t, v in match(*(prep.part_meshes(g1m.Model(x, s), None) for x, s in ((a, sk), (b, sk2)))).items():
            to.setdefault(t, []).extend(v)

    @functools.lru_cache(4)                                  # (fit_body asks for some twice in a row; a picture is up to 64 MB)
    def decode(i):
        if i not in to:                                      # (a part this colour does not have)
            return g1t.decode(tex, i)
        there, n, moved = {}, {}, []                         # there: {picture: triangles at the same place in it}
        for uv, t, at in to[i]:
            off = (at - uv).mean(1)
            m = np.abs(off - np.round(off)).max(1) > .004
            there.setdefault(t, []).append(uv[~m])
            n[t] = n.get(t, 0) + int((~m).sum())
            if m.any():
                moved.append((uv[m], t, at[m]))
        first, *others = sorted(n, key=n.get, reverse=True)
        out = g1t.decode(tex2, first).copy()
        taken = _where(there[first], out.shape) if others or moved else None
        for t in others:                                     # two cards on one place of the picture, now in two pictures: the one more of them use
            m = _where(there[t], out.shape) & ~taken
            if m.any():
                out[m] = _sized(g1t.decode(tex2, t), out.shape)[m]
                taken |= m
        for uv, t, at in moved:
            log('colour %d of %s: %d triangles of picture %d from elsewhere (picture %d)' % (colour, outfit, len(uv), i, t))
            _copy(out, uv, g1t.decode(tex2, t), at)
        if (outfit, colour, i) in FUR:
            row, gain = FUR[outfit, colour, i]
            fur = out[int(row * len(out)):, :, :3]
            fur[:] = fur * gain
        return out
    return decode


def _hair_colour(g1ms, sk, texture):
    """what NT's hair shader colours a picture with (it is grey), None: not a hair shader's"""
    for b in g1ms[1:]:
        m = g1m.Model(b, sk)
        for s in m.submeshes:
            c = m.params[s.material].get('v2ndRefColor') if s.material < len(m.params) else None
            if c and any(t['kind'] == 1 and t['id'] == texture for t in s.textures):
                return np.array(c[:3])
    return None


def recoloured(nt, recipe, colour):
    """the body recipe in another colour, NT's or else one of our own (the recipe's `dyes`: {colour: {picture: (gain, box)}}, prep.dye), None: neither"""
    outfit, base = name_of(recipe)
    first, got = load(nt, recipe['package']), load(nt, package(outfit, colour))
    if got is None:
        own = (recipe.get('dyes') or {}).get(colour)
        return {**recipe, 'dye': own} if own else None
    r = {**recipe, 'colours': '%s%dc' % (outfit[-2:], colour), 'hue': None}
    used = load(nt, package(outfit, base))
    to = {}
    for g, s, tab in ((used[0], used[2], 'used'), (got[0], got[2], 'new')):
        to[tab] = {t: max(v, key=lambda x: len(x[0]))[1] for a, b in list(zip(first[0], g))[1:]
                   for t, v in match(*(prep.part_meshes(g1m.Model(x, y), None) for x, y in ((a, first[2]), (b, s)))).items()}

    def tint(t, rgb):
        """NT gives the hair of three fighters another colour too: the recipe's, chosen by eye, changed as NT's changes"""
        a, b = (_hair_colour(g, s, to[k].get(t)) for g, s, k in ((used[0], used[2], 'used'), (got[0], got[2], 'new')))
        if rgb is None or a is None or b is None or np.allclose(a, b, atol=.02):
            return rgb
        return np.clip(np.array(rgb) * (b / b.max()) / np.maximum(a / a.max(), .05), 0, 1).tolist()
    hair = r['hair']
    if hair.get('texture') is not None:
        r['hair'] = {**hair, 'tint': tint(hair['texture'], hair['tint'])}
    r['cards'] = {t: tint(t, rgb) for t, rgb in (recipe.get('cards') or {}).items()}
    light = lambda T, i: max(float(g1t.decode(T, i)[..., :3].mean()), 1)
    # near-black pictures the recipe lifts: one that is lighter in this colour needs less of it
    r['tex_gain'] = {t: float(np.clip(g * light(used[1], to['used'].get(t, t)) / light(got[1], to['new'].get(t, t)), 1, g))
                     for t, g in (recipe.get('tex_gain') or {}).items()}

    def item(path):
        p, on = path if isinstance(path, tuple) else (path, None)
        q = re.sub(r'(_\dp)1c\.gmpk$', r'\g<1>%dc.gmpk' % colour, p)
        return ((q, on) if on else q) if q in nt.by_path else path
    if recipe.get('wear'):
        r['wear'] = [item(p) for p in recipe['wear']]
    return r


def picture_id(name):
    return hashlib.sha256(name.encode()).hexdigest()[:16]


def _models(built, code):
    """{costume number: [the fighter's and his assist's built models]}, a new look's from its DLC folder"""
    from dfx.iso import dhash
    out = {}
    for n in range(1, 10):
        for suf in ('', '_a'):
            path = 'obj/p_%s_%dp%s.gmo' % (code, n, suf)
            for p in (os.path.join(built, 'install', path), os.path.join(built + '-looks', 'dlc', '%08x.edat' % dhash(path))):
                if os.path.isfile(p):
                    with open(p, 'rb') as f:
                        out.setdefault(n, []).append(f.read())
                    break
    return out


def _atlas_id(model, section, folder):
    """the texture-pack id of the body's atlas in a model section, None: 012's own body is there"""
    import charmod_gmo as G
    import texpack_id
    if section >= G.mesh_sections(model):
        return None
    m = G.Model(G.own_body_slots(G.swap_section(model, section) if section else model)[0])
    tex = m.slots()['body']['textures']
    if not 1 <= len(tex) <= 2:                                          # (the eyelids and the atlas, or the atlas alone)
        return None
    i = '%016x' % texpack_id.gim_id(m.texture_image(tex[-1])[4:])[0]
    return i if os.path.isfile(os.path.join(folder, i + '.png')) else None


def bodies(recipe, costume):
    """[(section, body recipe)] of a costume, as build.build puts them together"""
    own = (recipe.get('costumes') or {}).get('%dp' % costume) or {}
    main = {**recipe, **(own.get(0) or {})}
    ex = {**(recipe.get('ex') or {}), **{k: v for k, v in own.items() if k}}
    return [(0, main)] + [(k, {**main, **v}) for k, v in sorted(ex.items())]


def shades(atlases, many=4):
    """[[RRGGBB, ..] per atlas]: what tells the colours of an outfit apart, the same places in each"""
    from scipy.cluster.vq import kmeans2
    n = min(a.shape[0] for a in atlases) // 128
    P = np.concatenate([a[n // 2::a.shape[0] // 128, n // 2::a.shape[1] // 128][:128, :128, :3].reshape(-1, 3) for a in atlases], 1).astype(float)
    Q = P.reshape(len(P), len(atlases), 3)
    P = P[(Q.max(1) - Q.min(1)).max(1) > 12]
    if len(P) < 50 * many:
        return [['808080'] for _ in atlases]
    centre, whose = kmeans2(P, many, minit='++', seed=1)
    order = np.argsort(-np.bincount(whose, minlength=many))
    chroma = (P.reshape(len(P), len(atlases), 3).max(2) - P.reshape(len(P), len(atlases), 3).min(2)).sum(1)
    for k in range(many):                                                          # its strongest quarter: the mean of a print is grey
        m = np.flatnonzero(whose == k)
        if len(m):
            centre[k] = P[m[np.argsort(-chroma[m])[:len(m) // 4 + 1]]].mean(0)
    light = lambda c: 255 * (np.clip(c, 0, 255) / 255) ** .7                       # (NT's cloth is dark on a small patch)
    return [['%02x%02x%02x' % tuple(int(x) for x in light(centre[k, 3 * i:3 * i + 3])) for k in order] for i in range(len(atlases))]


def _painted(root, r, colour, path):
    """NT's colour of an outfit's picture -> path; its atlas made small, None: NT has none"""
    from . import build
    from .archive import NTArchive
    nt = NTArchive(root)
    got = recoloured(nt, r, colour)
    if got is None:
        return None
    pic = build.paint(nt, got)
    build.save_png(pic, path)
    build.pngs_done()
    return pic[::8, ::8]


def write(nt, recipe, built, out, log=print, jobs=1):
    """the other colours of every costume of the fighter in the mod folder `built`, as `out`/textures/*.png and `out`/nt_colours.txt (to go into its
    install/) -> how many lines the list has. jobs: pictures painted side by side"""
    import sys
    from concurrent.futures import ProcessPoolExecutor
    from PIL import Image
    from . import build
    from .portraits import ID
    sys.path.insert(0, os.path.normpath(os.path.join(build.TOOLS, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')))
    code, folder = recipe['mod']['code'], os.path.join(built, 'install', 'textures')
    lines, taken, worn, look = [], {}, [], {}        # taken: {picture replaced: outfit}; worn: what is replaced by what; look: {outfit: shades}
    os.makedirs(os.path.join(out, 'textures'), exist_ok=True)
    models = _models(built, code)
    wear = [(n, k, r) for n in models for k, r in bodies(recipe, n)]
    outfit_of = {n: '%s%d' % name_of(r) for n, k, r in wear if k == 0}
    for n, k, r in sorted(wear, key=lambda j: (j[1], j[0])):           # the bodies first: a picture an EX form shares goes with the outfit that is on
        outfit, base = name_of(r)
        for old in sorted({i for m in models[n] if (i := _atlas_id(m, k, folder))}):
            if taken.setdefault(old, outfit_of[n]) != outfit_of[n]:
                log('colours: look %d section %d shares its picture with another outfit: it stays' % (n, k))
                continue
            name = {c: '%s %s %d %s %s' % (code, outfit, turned(base, c - 1), r['hair'], sorted((r.get('tex_gain') or {}).items())) + str((r.get('dyes') or {}).get(c, '')) for c in range(2, COLOURS + 1)}
            worn.append((n, k, r, base, old, name))
    todo = {name[c]: (nt.root, r, turned(base, c - 1), os.path.join(out, 'textures', picture_id(name[c]) + '.png')) for *_, r, base, old, name in worn for c in name}
    if jobs > 1 and len(todo) > 1:
        with ProcessPoolExecutor(min(jobs, len(todo))) as pool:
            made = dict(zip(todo, pool.map(_painted, *zip(*todo.values()))))
    else:
        made = {x: _painted(*a) for x, a in todo.items()}            # {name: its atlas made small, None: NT has none}
    for x, (_, r, colour, _) in todo.items():
        if made[x] is None:
            log('colours: NT has no colour %d of %s' % (colour, name_of(r)[0]))
    for n, k, r, base, old, name in worn:
        small = {c: made[name[c]] for c in name}
        have = [c for c in small if small[c] is not None]
        if k == 0 and have and outfit_of[n] not in look:
            first = np.asarray(Image.open(os.path.join(folder, old + '.png')).convert('RGB'))[::8, ::8]
            look[outfit_of[n]] = dict(zip([1] + have, shades([first] + [small[c] for c in have])))
        for c in [1] + have:
            if c in look.get(outfit_of[n], {}):                    # (an EX form alone is no choice)
                lines.append((ID.get(code, code), n, outfit_of[n], c, old, old if c == 1 else picture_id(name[c]), ','.join(look[outfit_of[n]][c])))
    with open(os.path.join(out, LIST), 'w') as f:                       # (an empty one says that NT has none)
        f.writelines('%s %d %s %d %s %s %s\n' % x for x in dict.fromkeys(lines))
    log('colours: %d pictures' % len({x[5] for x in lines if x[3] > 1}))
    return len(lines)
