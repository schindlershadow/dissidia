"""Survey an NT character package: what a recipe (ntmod/build.py) needs to know, in one table and two pictures.

    python -m ntmod.survey --nt <NT install> <code> [--out DIR]          # code: NT's p_<code>_1p1c, e.g. tht100 (Lightning); for110_2p: an outfit
    python -m ntmod.survey --nt <NT install> --list                      # every character package with its G1M / texture counts

Per part (G1M submesh; extra G1Ms numbered 100, 200, ... as the recipes number them): its group name, cloth kind, LOD,
vertices / triangles, texture (size, how much of it is see-through), the body region it hangs on (the renamed NT_RIG bone
most of its weight leads to), its height range on the body and what it most likely is:

  face      the part on the head that maps the most opaque texture (recipe 'face': part + texture)
  hair-card an open, see-through surface (NT draws these from both sides: recipe 'double_sided'; the hair texture)
  shell     a small closed part inside the head (eye overlay shells, the inside of the mouth: recipe 'drop')
  lash      a thin see-through card in front of the eyes (recipe 'lashes')
  cloth     a cloth-simulated part, or one on bones outside the body rig (cape, skirt flaps: recipe 'cape')
  tag       a rigid part on one bone outside the body rig (holster, pouch: recipe 'tags')
  lod       a lower level of detail (not used)

The guesses are the starting point for a recipe, not the recipe: --out writes parts.png (each part highlighted on the body, front
and side), textures.png (every texture with its id) and recipe_draft.py (a recipe dict with the detected values filled in).
"""
import argparse
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)

from ntmod.archive import NTArchive, gmpk_split  # noqa: E402
from ntmod import g1m, g1t  # noqa: E402
from ntmod.mesh import to_world  # noqa: E402
from ntmod.build import NT_RIG  # noqa: E402

REGION = {'Hips': 'hips', 'Spine': 'torso', 'Spine1': 'torso', 'Neck': 'neck', 'Head': 'head',
          'LeftShoulder': 'arms', 'RightShoulder': 'arms', 'LeftArm': 'arms', 'RightArm': 'arms', 'LeftForeArm': 'arms',
          'RightForeArm': 'arms', 'LeftHand': 'hands', 'RightHand': 'hands', 'LeftUpLeg': 'legs', 'RightUpLeg': 'legs',
          'LeftLeg': 'legs', 'RightLeg': 'legs', 'LeftFoot': 'feet', 'RightFoot': 'feet', 'LeftToeBase': 'feet',
          'RightToeBase': 'feet'}


def package_path(code):
    """code: an NT code (its default outfit, 1p) or code_<N>p for outfit N, e.g. for110_2p (Kain's blue armour)"""
    c, _, n = code.partition('_')
    return 'character/p_%s_%s1c/p_%s_%s1c.gmpk' % (c, n or '1p', c, n or '1p')


class Part:
    pass


def _rig_bone(sk, b, ren):
    """the nearest bone up the chain (b included) that the body rig knows -> (rig name or None, hops)"""
    hops = 0
    while b >= 0:
        n = ren.get(sk.bones[b].name)
        if n:
            return n, hops
        b = sk.bones[b].parent
        hops += 1
    return None, hops


def _open_ratio(tri):
    """share of edges used by one triangle only (a card: ~0.3-1; a closed shell: ~0)"""
    e = np.sort(np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]]), 1)
    _, cnt = np.unique(e, axis=0, return_counts=True)
    return float((cnt == 1).sum()) / max(len(cnt), 1)


def _see_through(pic, uvs, tri):
    """share of the part's triangles whose texture at the centroid is mostly transparent (alpha < 128)"""
    if pic is None or not len(tri):
        return 0.0
    h, w = pic.shape[:2]
    c = uvs[tri].mean(1)
    x = np.clip((c[:, 0] % 1.0) * w, 0, w - 1).astype(int)
    y = np.clip((c[:, 1] % 1.0) * h, 0, h - 1).astype(int)
    return float((pic[y, x, 3] < 128).mean())


def survey(nt, code, ren=None):
    ren = ren or NT_RIG['renames']
    pkg = gmpk_split(nt.read(package_path(code)))
    g1ms = [b for k, b in pkg if k == 'g1m']
    g1ts = [b for k, b in pkg if k == 'g1t']
    sk = g1m.Skeleton.from_g1m(g1ms[0])
    tex = g1ts[0] if g1ts else None
    pics = {}

    def pic(i):
        if tex is None or i is None:
            return None
        if i not in pics:
            try:
                pics[i] = g1t.decode(tex, i)
            except Exception:   # noqa: BLE001 - an unsupported format: no see-through measure
                pics[i] = None
        return pics[i]

    parts, models = [], []
    for gi, data in enumerate(g1ms[1:], 1):
        try:
            m = g1m.Model(data, sk)
        except Exception as ex:   # noqa: BLE001
            models.append((gi, None, str(ex)))
            continue
        models.append((gi, m, ''))
        base = 0 if gi == 1 else 100 * (gi - 1)
        msk = m.skeleton
        for s in m.submeshes:
            if not len(s.triangles):
                continue
            p = Part()
            p.id, p.g1m, p.index, p.name, p.cloth, p.lod = base + s.index, gi, s.index, s.name, s.cloth, s.lod
            p.verts, p.tris = len(s.positions), len(s.triangles)
            p.tex = next((t['id'] for t in s.textures if t['kind'] == 1), None)
            p.pos = to_world(s.positions)
            p.tri = s.triangles
            img = pic(p.tex)
            p.tex_size = None if img is None else (img.shape[1], img.shape[0])
            # NT's shader names: 'Sss' (skin: the alpha is a subsurface mask, not coverage), 'Hha' (hair cards), 'Zc' (the
            # back-face pass of a two-sided card), 'Gf' (eye gloss)
            nm = s.name or ''
            p.tokens = {t for t in ('Sss', 'Hha', 'Zc', 'Gf', 'Em') if t in nm}
            p.see = 0.0 if 'Sss' in p.tokens else _see_through(img, s.uvs, s.triangles)
            p.sig = (len(s.positions), len(s.triangles), tuple(np.round(np.r_[s.positions.min(0), s.positions.max(0), s.positions.mean(0)], 4)))
            p.open = _open_ratio(s.triangles)
            wsum = {}
            raw = {}
            for j, w in zip(s.joints, s.weights):
                for b, x in zip(j, w):
                    if x > 1e-5:
                        raw[int(b)] = raw.get(int(b), 0.0) + float(x)
            for b, x in raw.items():
                if b < len(msk.bones):
                    n, hops = _rig_bone(msk, b, ren)
                    # a helper bone right under a rig bone (twist, armour plate) moves with it; a chain of two or more (hair,
                    # cape, skirt flaps) swings on its own. The finger chains (bone_27..57) are the hands.
                    nm = msk.bones[b].name
                    finger = nm.startswith('bone_') and nm[5:].isdigit() and 27 <= int(nm[5:]) <= 57
                    chain = hops >= 2 and not finger
                    wsum[(n, chain)] = wsum.get((n, chain), 0.0) + x
            top = max(wsum, key=wsum.get) if wsum else (None, False)
            p.bone = top[0]
            p.off_rig = top[1]           # most weight on bones outside the rig (hair / cloth chains)
            p.region = REGION.get(top[0], '?')
            p.raw_bones = sorted(raw, key=raw.get, reverse=True)
            p.raw_top = msk.bones[p.raw_bones[0]].name if p.raw_bones else ''
            p.single = len(raw) == 1
            parts.append(p)
    allpos = np.concatenate([p.pos for p in parts if p.lod == 0]) if parts else np.zeros((1, 3))
    zlo, zhi = float(allpos[:, 2].min()), float(allpos[:, 2].max())
    head_parts = [p for p in parts if p.lod == 0 and p.region == 'head' and 'Hha' not in p.tokens]   # long hair is not the head
    head_size = max((float(np.ptp(p.pos[:, 2])) for p in head_parts), default=0.0)
    for p in parts:
        z = (p.pos[:, 2] - zlo) / max(zhi - zlo, 1e-6)
        p.z = (float(z.min()), float(z.max()))
        p.size = float(np.ptp(p.pos, 0).max()) / max(zhi - zlo, 1e-6)
    _guess(parts, head_size / max(zhi - zlo, 1e-6))
    return dict(code=code, g1ms=len(g1ms), textures=g1t.count(tex) if tex else 0, models=models, parts=parts,
                skeleton=sk, pics=pics, tex=tex)


def _guess(parts, head_frac):
    for p in parts:
        p.kind = ''
        if p.lod != 0:
            p.kind = 'lod'
    live = [p for p in parts if not p.kind]
    seen = {}
    for p in live:                                  # an exact copy of an earlier part (Lightning's second lash card)
        if p.sig in seen:
            p.kind = 'dup of %d' % seen[p.sig]
        else:
            seen[p.sig] = p.id
    live = [p for p in live if not p.kind]
    head = [p for p in live if p.region in ('head', 'neck')]
    cand = [p for p in head if p.see < 0.2 and not p.off_rig and 'Hha' not in p.tokens and p.size > 0.5 * head_frac]
    skin = [p for p in head if 'Sss' in p.tokens and 'Gf' not in p.tokens and p.see < 0.2 and not p.off_rig]
    if skin:                                        # NT's skin shader on the head: the face (a collar on the head bone can be bigger)
        cand = skin
    face = max(cand, key=lambda p: p.tris) if cand else None
    if face:
        face.kind = 'face'
    hair_tex = {}
    for p in live:                                  # the head's hair texture (Squall's collar / jacket fur also has the hair shader)
        if 'Hha' in p.tokens and p.region in ('head', 'neck'):
            hair_tex[p.tex] = hair_tex.get(p.tex, 0) + p.tris
    main_hair = max(hair_tex, key=hair_tex.get) if hair_tex else None
    for p in live:
        if p.kind:
            continue
        if p.region in ('head', 'neck'):            # the head first: eyes and mouth hang on their own bones (not cloth)
            if 'Hha' in p.tokens or (p.see >= 0.3 and p.open > 0.2):
                p.kind = 'lash' if (face and p.tex == face.tex) or (p.size < 0.25 * head_frac and p.tex != main_hair) else 'hair-card'
            elif 'Gf' in p.tokens:
                p.kind = 'eye'
            elif p.size < 0.35 * head_frac and p.open < 0.1:
                p.kind = 'shell'
        elif 'Hha' in p.tokens:                     # hair-shaded below the head: long hair (the head's hair texture) or fur on clothes
            p.kind = 'hair-card' if main_hair is None or p.tex == main_hair else 'fur'
        elif p.cloth or p.off_rig:
            p.kind = 'cloth' if not p.single else 'tag'
        elif p.see >= 0.3 and p.open > 0.2:
            p.kind = 'card'
    # eyelid caps: eye parts that come as a left / right pair (same size, mirrored); a single eye part is the eyeballs
    eyes = [p for p in live if p.kind == 'eye']
    for p in eyes:
        if any(q is not p and q.tris == p.tris and q.tex == p.tex for q in eyes) or ('Sss' not in p.tokens and p.see >= 0.9):
            # (or one see-through gloss shell over both eyes, Cloud's / Tidus' kind: the eyeballs have the skin shader)
            p.kind = 'eye-cap'


def print_table(r, out=sys.stdout):
    print('%s: %d G1Ms, %d textures, %d bones' % (r['code'], r['g1ms'], r['textures'], len(r['skeleton'].bones)), file=out)
    for gi, m, err in r['models']:
        if m is None:
            print('  G1M %d: not readable (%s)' % (gi, err), file=out)
    print('  %-5s %-18s %-3s %-3s %6s %6s %-4s %-9s %5s %5s %-6s %-12s %-11s %s' % (
        'part', 'group', 'cl', 'lod', 'verts', 'tris', 'tex', 'tex size', 'see', 'open', 'region', 'bone', 'height', 'guess'), file=out)
    for p in r['parts']:
        print('  %-5d %-18s %-3d %-3d %6d %6d %-4s %-9s %5.2f %5.2f %-6s %-12s %4.2f-%4.2f  %s%s' % (
            p.id, (p.name or '')[:18], p.cloth, p.lod, p.verts, p.tris, '-' if p.tex is None else p.tex,
            '-' if not p.tex_size else '%dx%d' % p.tex_size, p.see, p.open, p.region, (p.bone or '-')[:12], p.z[0], p.z[1],
            p.kind, ('  (off rig: %s)' % p.raw_top) if p.off_rig else ''), file=out)


# 012 fighters that have a Dissidia NT model under the same code (11 Dec: every NT code with an obj/p_<code>_1p.gmo on the 012 disc)
CAST = {'one100': 'Warrior of Light', 'one200': 'Garland', 'two100': 'Firion', 'two200': 'The Emperor', 'thr100': 'Onion Knight',
        'thr200': 'Cloud of Darkness', 'for100': 'Cecil', 'for110': 'Kain', 'for200': 'Golbez', 'fiv100': 'Bartz', 'fiv200': 'Exdeath',
        'six100': 'Terra', 'six200': 'Kefka', 'sev100': 'Cloud', 'sev200': 'Sephiroth', 'eht100': 'Squall',
        'eht200': 'Ultimecia', 'nin100': 'Zidane', 'nin200': 'Kuja', 'ten100': 'Tidus', 'ten110': 'Yuna', 'ten200': 'Jecht'}
MODEL_SET = ['1p', '1p_a', '1p_w', '2p', '2p_a', '3p', '3p_a']


def draft(r, items=()):
    live = [p for p in r['parts'] if p.kind != 'lod' and not p.kind.startswith('dup')]
    face = next((p for p in live if p.kind == 'face'), None)
    cards = [p.id for p in live if p.kind in ('hair-card', 'lash')]
    hair_tex = max({p.tex for p in live if p.kind == 'hair-card'} or {None},
                   key=lambda t: sum(p.tris for p in live if p.tex == t and p.kind == 'hair-card'))
    extra = sorted({p.g1m for p in live if p.g1m > 1})
    lines = [
        "%s = {" % r['code'].upper(),
        "    **NT_RIG,",
        "    'name': %r," % CAST.get(r['code'], '?'),
        "    'package': %r," % package_path(r['code']),
        "    'g1m': {'skeleton': 0, 'body': 1, 'extra': %r}," % extra,
        "    'grip': {'fingers': [0, 55, 35], 'thumb': [0, 25]},",
        "    'double_sided': %r,          # hair / cloth cards (check parts.png)" % cards,
        "    'drop': %r,          # shells inside the head, exact copies" % [p.id for p in r['parts'] if p.kind == 'shell' or p.kind.startswith('dup')],
        "    'hair': {'texture': %r, 'tint': [1.0, 1.0, 1.0]},     # tint: pick by eye against the 012 model" % hair_tex,
        "    'face': {'texture': %r, 'part': %r, 'keep': []},     # keep: boxes of the face picture that stay skin" % (
            face.tex if face else None, face.id if face else None),
        "    'lashes': %r," % [p.id for p in live if p.kind == 'lash'],
        "    'lids': {'caps': %r, 'line': 0.6, 'ink': 0.35, 'lift': 0.6}," % [p.id for p in live if p.kind == 'eye-cap'],
        "    'tags': %r," % {p.id: p.raw_top for p in live if p.kind == 'tag'},
        "    'rebind': {},",
        "    'cape': %s,     # cloth-simulated parts; other parts on swinging chains: %r" % (
            {'parts': [p.id for p in live if p.cloth == 1], 'chain': [], 'top': 0.15} if any(p.cloth == 1 for p in live) else None,
            [p.id for p in live if p.kind == 'cloth' and p.cloth != 1]),
        "    'mod': {'folder': %r, 'code': %r, 'display': %r," % (
            CAST.get(r['code'], '?').lower().replace(' ', '-').replace('the-', '') + '-nt', r['code'], '%s: Dissidia NT model' % CAST.get(r['code'], '?')),
        "            'models': %r}," % ['obj/p_%s_%s.gmo' % (r['code'], m) for m in MODEL_SET],
        "    'rig': 'models/p_%s_1p.gmo'," % r['code'],
        "    'tex': 4096,",
        "    'skin': 'nt',",
        "    'weapons': None,     # NT items: %r" % list(items),
        "}",
    ]
    return '\n'.join(lines) + '\n'


def _palette(i):
    return [(230, 80, 60), (60, 160, 230), (90, 200, 90), (230, 180, 40), (190, 90, 220), (40, 200, 190)][i % 6]


def sheet_parts(r, path, tile=180):
    from PIL import Image, ImageDraw
    parts = [p for p in r['parts'] if p.lod == 0]
    allpos = np.concatenate([p.pos for p in parts])
    lo, hi = allpos.min(0), allpos.max(0)
    span = float((hi - lo)[[0, 2]].max())
    cols = 6
    rows = (len(parts) + cols - 1) // cols
    W, H = cols * tile * 2, rows * (tile + 16)
    im = Image.new('RGB', (W, H), (24, 24, 28))
    dr = ImageDraw.Draw(im)

    def proj(pts, view, ox, oy):
        a = 0 if view == 0 else 1             # front: x / z, side: y / z
        u = (pts[:, a] - lo[a]) / span * (tile - 10) + 5 + ox
        v = (hi[2] - pts[:, 2]) / span * (tile - 10) + 5 + oy
        return np.stack([u, v], 1)

    for k, p in enumerate(parts):
        ox, oy = (k % cols) * tile * 2, (k // cols) * (tile + 16)
        for view in (0, 1):
            vx = ox + view * tile
            for q in parts:                       # the body, faint
                pts = proj(q.pos[::max(1, len(q.pos) // 400)], view, vx, oy)
                for x, y in pts:
                    dr.point((x, y), fill=(70, 70, 78))
            pts = proj(p.pos, view, vx, oy)
            col = _palette(k)
            for t in p.tri[::max(1, len(p.tri) // 3000)]:
                dr.polygon([tuple(pts[i]) for i in t], outline=col)
        dr.text((ox + 4, oy + tile), '%d %s t%s %dtri %s' % (p.id, p.region, '-' if p.tex is None else p.tex, p.tris, p.kind),
                fill=(230, 230, 230))
    im.save(path)


def sheet_textures(r, path, tile=160):
    from PIL import Image, ImageDraw
    n = r['textures']
    cols = 8
    rows = (n + cols - 1) // cols
    im = Image.new('RGB', (cols * tile, rows * (tile + 14)), (40, 40, 40))
    dr = ImageDraw.Draw(im)
    used = {p.tex for p in r['parts'] if p.lod == 0}
    for i in range(n):
        try:
            pic = r['pics'].get(i)
            if pic is None:
                pic = g1t.decode(r['tex'], i)
        except Exception:   # noqa: BLE001
            continue
        t = Image.fromarray(pic, 'RGBA')
        t.thumbnail((tile - 4, tile - 4))
        bg = Image.new('RGB', t.size, (128, 128, 128))
        bg.paste(t, mask=t.split()[3])
        x, y = (i % cols) * tile, (i // cols) * (tile + 14)
        im.paste(bg, (x + 2, y + 2))
        dr.text((x + 3, y + tile - 1), '%d %dx%d%s' % (i, pic.shape[1], pic.shape[0], ' used' if i in used else ''),
                fill=(255, 255, 160) if i in used else (200, 200, 200))
    im.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--nt', required=True)
    ap.add_argument('code', nargs='?')
    ap.add_argument('--out', help='write parts.png, textures.png and recipe_draft.py here')
    ap.add_argument('--list', action='store_true')
    a = ap.parse_args()
    nt = NTArchive(a.nt)
    if a.list:
        import re
        for path in sorted(nt.by_path):
            m = re.fullmatch(r'character/p_([a-z]{3}\d{3})_1p1c/p_\1_1p1c\.gmpk', path)
            if m:
                pkg = gmpk_split(nt.read(path))
                print('%s  %d G1Ms, %d texture sets' % (m.group(1), sum(1 for k, _ in pkg if k == 'g1m'), sum(1 for k, _ in pkg if k == 'g1t')))
        return
    if not a.code:
        ap.error('a character code (or --list)')
    r = survey(nt, a.code)
    print_table(r)
    if a.out:
        os.makedirs(a.out, exist_ok=True)
        sheet_parts(r, os.path.join(a.out, 'parts.png'))
        sheet_textures(r, os.path.join(a.out, 'textures.png'))
        with open(os.path.join(a.out, 'recipe_draft.py'), 'w') as f:
            items = sorted(pth for pth in nt.by_path if pth.startswith('item/w_%s_' % a.code) and pth.endswith('.gmpk')
                           and not any(x in pth for x in ('p1c', 'ex')))   # the plain items, not the costume / EX copies
            f.write(draft(r, items))
        print('wrote %s/{parts.png,textures.png,recipe_draft.py}' % a.out)


if __name__ == '__main__':
    main()
