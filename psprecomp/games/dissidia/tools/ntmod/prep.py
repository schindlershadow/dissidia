"""NT parts -> one tagged source mesh for the fit (what nt_prep.py did in Blender).

Every vertex carries attrs['part'] = the G1M submesh it came from (extra models: 100 + submesh), so later steps can
find the cape, the eye shells, the lashes. Pictures are RGBA uint8, row 0 = top; UVs Blender orientation (v up).
"""
import numpy as np

from .mesh import Mesh, to_world


def part_meshes(model, textures, part_base=0, drop=(), renames=None):
    """g1m.Model -> [Mesh] (one per submesh, LOD 0 only), weights on bone names (renamed by `renames`)"""
    names = [b.name for b in model.skeleton.bones]
    renames = renames or {}
    out = []
    for s in model.submeshes:
        if s.index in drop or s.lod != 0 or not len(s.triangles):
            continue
        n = len(s.positions)
        uv = s.uvs[s.triangles].astype(np.float64).copy()
        uv[..., 1] = 1.0 - uv[..., 1]                           # Blender v up
        weights = []
        for j, w in zip(s.joints, s.weights):
            d = {}
            for b, x in zip(j, w):
                if x > 1e-5:
                    nm = renames.get(names[b], names[b])
                    d[nm] = d.get(nm, 0.0) + float(x)
            weights.append(d)
        tex = next((t['id'] for t in s.textures if t['kind'] == 1), None)
        m = Mesh(to_world(s.positions), s.triangles, uv, None, weights, {'part': np.full(n, part_base + s.index)},
                 [tex], [False])
        m.shader = s.name or ''
        m.skin = 'Sss' in (s.name or '')                        # NT's skin shader (subsurface): drawn lighter than its texture
        m.cloth = getattr(s, 'cloth', 0) == 1                  # NT's cloth sim moves it (NUNO): its skin weights are a guess
        # material params / normals / occlusion (bake_maps). On the skin shader (faces, hands, eyeballs) kind 2 is subsurface data, not
        # metal / roughness: read as roughness its black made the eyeballs mirrors that showed the sky (blank pale eyes, 17 Dec)
        # The hair shader ('Hha': hair, beards, lash cards) neither: its kind 2 is the hair highlight; as metal the live lighting made
        # Jecht's beard a mirror of the sky (18 Dec)
        m.maps = {t['kind']: t['id'] for t in s.textures if t['kind'] in ((3, 5) if m.skin or 'Hha' in m.shader else (2, 3, 5))}
        out.append(m)
    return out


def tex_ids(meshes):
    return sorted({m.images[0] for m in meshes if isinstance(m.images[0], (int, np.integer))})


def resolve_pictures(meshes, pictures):
    """replace texture ids by the pictures ({id: rgba}); the same id stays the same array object (one atlas cell)"""
    for m in meshes:
        m.images = [pictures.get(i) if isinstance(i, (int, np.integer)) else i for i in m.images]


def hair_tint(img, rgb):
    """the picture's colour scaled so its (alpha-weighted) mean becomes rgb (0..1). -> new picture, gains"""
    p = img.astype(np.float64) / 255.0
    w = p[..., 3:4]
    mean = (p[..., :3] * w).reshape(-1, 3).sum(0) / max(float(w.sum()), 1e-6)
    gain = np.asarray(rgb, float) / np.maximum(mean, 1e-3)
    p[..., :3] = np.clip(p[..., :3] * gain, 0, 1)
    return (p * 255 + 0.5).astype(np.uint8), gain


def scalp_region(alpha, below=0.9):
    """the scalp: the low-alpha texels (< below) connected to the picture's edge (the hairline runs off the face
    sheet); enclosed low-alpha islands are skin-mask features, not hair. -> bool mask"""
    from scipy import ndimage
    lab, _n = ndimage.label(alpha < below)
    edge = np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))
    return np.isin(lab, edge[edge > 0])


def scalp(face, hair, keep_boxes=()):
    """NT's shader paints the hair colour over the face where its alpha is low (scalp, hairline); baked in: the face
    colour blended toward the hair's mean colour (a touch darker) by 1 - alpha, except inside keep_boxes (x0, y0, x1,
    y1 picture pixels: brows, eyes, nose, lips, ears, where the alpha is a skin mask). -> opaque picture"""
    h = hair.astype(np.float64) / 255.0
    w = h[..., 3:4]
    hc = (h[..., :3] * w).reshape(-1, 3).sum(0) / max(float(w.sum()), 1e-6) * 0.92
    f = face.astype(np.float64) / 255.0
    a = f[..., 3:4].copy()
    a[~scalp_region(a[..., 0])] = 1.0                      # lips, eyes, nostrils, paint: low alpha islands inside the skin
    for x0, y0, x1, y1 in keep_boxes:
        a[y0:y1, x0:x1] = 1.0
    f[..., :3] = f[..., :3] * a + hc * (1 - a)
    f[..., 3] = 1.0
    return (f * 255 + 0.5).astype(np.uint8)


def lashes(meshes, parts):
    """NT's upper lash cards: they move onto the face-animation texture with the eyelids (a closed lid hides them):
    attrs lash (1 = left eye, 2 = right) and lash_uv (where the vertex is in the strip the cards draw, 0..1, v up);
    drawn from both sides (the game culls back faces). -> the strip picture (cut from the cards' own pictures, before
    the scalp bake flattens their alpha; cards on two pictures (Kuja's upper card, his lower lashes in the hair's
    picture) each give a band of it, stacked)"""
    from PIL import Image
    sel = [m for m in meshes if m.attrs['part'][0] in parts]
    groups = {}
    for m in sel:
        groups.setdefault(id(m.images[0]), []).append(m)
    cuts = []
    for ms in groups.values():
        pic = ms[0].images[0]
        uvs = np.concatenate([m.uv.reshape(-1, 2) for m in ms])
        u0, v0 = uvs.min(0); u1, v1 = uvs.max(0)
        h, w = pic.shape[:2]
        u0, v0, u1, v1 = (float(np.clip(x, 0.0, 1.0)) for x in (u0, v0, u1, v1))   # (UVs a hair past the edge: an empty strip)
        cuts.append((ms, (u0, v0, u1, v1), pic[h - int(np.ceil(v1 * h)):h - int(v0 * h), int(u0 * w):int(np.ceil(u1 * w))]))
    W = max(c.shape[1] for _, _, c in cuts)
    bands = [np.asarray(Image.fromarray(c).resize((W, max(1, round(c.shape[0] * W / c.shape[1]))), Image.LANCZOS))
             if c.shape[1] != W else c for _, _, c in cuts]
    strip = np.concatenate(bands, 0).copy()
    H, y = strip.shape[0], 0
    for (ms, (u0, v0, u1, v1), _), b in zip(cuts, bands):
        lo, span = (H - y - b.shape[0]) / H, b.shape[0] / H   # the band's place in the strip, v up
        y += b.shape[0]
        for m in ms:
            m.attr('lash')[:] = np.where(m.co[:, 0] > 0, 1, 2)
            luv = np.zeros((len(m), 2))
            flat = m.uv.reshape(-1, 2)
            luv[m.tri.reshape(-1)] = np.c_[(flat[:, 0] - u0) / (u1 - u0), lo + span * (flat[:, 1] - v0) / (v1 - v0)]
            m.attrs['lash_uv'] = luv
            m.double_sided(np.ones(len(m), bool))
    return strip


def tag(meshes, tags):
    """attrs tag = N where bone `name` weighs more than 0.5 ({N: bone name})"""
    for m in meshes:
        t = m.attr('tag')
        for k, bone in tags.items():
            for i, w in enumerate(m.weights):
                if w.get(bone, 0.0) > 0.5:
                    t[i] = k


def lids(meshes, caps, face_part, line=0.58, ink=0.35, lift=0.9, W=256, H=96, push=0.15, log=print):
    """NT's eye shells become eyelids the game's face animation paints: attrs lid (1 = left eye, 2 = right) and lid_uv
    (where the vertex is across the eye, front view, 0..1, v up); the face's picture; pushed out along their normals
    (they lie on the iris). -> {side: (closed-lid picture float RGBA HxW, info)}"""
    from . import lids as L
    by = {m.attrs['part'][0]: m for m in meshes}
    if not caps or face_part not in by:             # no eyelid caps / no face (helmet): no lid pictures (face.make_sheet draws flat lids)
        return {}
    face = by[face_part]
    fco, fuv, frim = face.co, face.vertex_uv(), face.boundary_vertices()
    fpx = face.images[0].astype(np.float32) / 255.0
    out = {}
    for part in caps:
        o = by[part]
        co = o.co
        # one shell per eye (Lightning), or both eyes in one part (Cloud): each side on its own
        sides = [1, 2] if co[:, 0].min() < 0 < co[:, 0].max() and min((co[:, 0] > 0).mean(), (co[:, 0] < 0).mean()) > 0.2 \
            else [1 if co[:, 0].mean() > 0 else 2]
        luv = np.zeros((len(co), 2))
        lid = o.attr('lid')
        for side in sides:
            sel = (co[:, 0] > 0) if (side == 1 and len(sides) == 2) else (co[:, 0] <= 0) if len(sides) == 2 else np.ones(len(co), bool)
            c = co[sel]
            x0, x1, z0, z1 = c[:, 0].min(), c[:, 0].max(), c[:, 2].min(), c[:, 2].max()
            try:
                cell, info = L.make_lid(c, fco, fuv, frim, fpx, W, H, line, ink, lift, log=log)
                out[side] = (cell, info)
            except ValueError as e:                 # the cap does not lie over the face's eye opening (Emperor): a flat lid
                log('lid %d (part %d): %s; a flat lid' % (side, part, e))
            lid[sel] = side
            luv[sel] = np.c_[(c[:, 0] - x0) / (x1 - x0), (c[:, 2] - z0) / (z1 - z0)]
            if side in out:
                out[side][1]['box'] = (x0, x1, z0, z1)
                out[side][1]['cap'] = (o, np.flatnonzero(sel))
        o.attrs['lid_uv'] = luv
        o.images, o.cutout = [face.images[0]], [False]
        o.co = co + o.vertex_normals() * push
    return out


def close_lashes(meshes, lid_pics, radius=1.25, droop=20.0, log=print):
    """a second copy of the lash cards as they lie on the shut lid, attrs lash 3 = left eye, 4 = right: the face animation
    swaps pictures and moves nothing, so the shut pictures show this copy and the open ones the first (face.lid_cells).
    The upper lashes go from the opening's upper rim to the lid picture's lash line, turned down as a lid turns about the
    eyeball (`radius`, cm) and `droop` degrees more; at the corners, where the lid does not travel, they stay. Lower
    lashes stay. NT world: cm, front = -Y, up = +Z"""
    from scipy.interpolate import LinearNDInterpolator, NearestNDInterpolator
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    eyes = {}
    for side, (_, info) in lid_pics.items():
        if info and 'cap' in info:
            o, idx = info['cap']
            c = o.co[idx[o.vertex_normals()[idx, 1] < -0.1]]          # (Tifa's and Yuna's lid shells have a back wall)
            eyes[side] = info, LinearNDInterpolator(c[:, [0, 2]], c[:, 1]), NearestNDInterpolator(c[:, [0, 2]], c[:, 1])
    n = up = 0
    for m in meshes:
        side = m.attrs.get('lash')
        if side is None or not np.isin(side, list(eyes)).any():
            continue
        _, at = np.unique(np.round(m.co, 4), axis=0, return_inverse=True)   # (a card's vertices are split at UV seams)
        t = at.ravel()[m.tri]
        e = np.concatenate([t[:, :2], t[:, 1:]])
        piece = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(at.max() + 1,) * 2), directed=False)[1][at.ravel()]
        co = m.co.copy()
        for s_, (info, lin, near) in eyes.items():
            sel = np.flatnonzero(side == s_)
            if not len(sel):
                continue
            x0, x1, z0, z1 = info['box']
            v = m.co[sel]
            col = (np.arange(len(info['t_top'])) + 0.5) / len(info['t_top'])
            z = {k: z1 - np.interp((v[:, 0] - x0) / (x1 - x0), col, info[k]) * (z1 - z0) for k in ('t_top', 't_line', 't_low')}
            d = np.where(np.abs((v[:, 0] - x0) / (x1 - x0) - 0.5) < 0.2, v[:, 2] - (z['t_top'] + z['t_low']) / 2, -np.inf)
            high = np.full(piece.max() + 1, -np.inf)              # a card is an upper one when it starts above the middle of the
            np.maximum.at(high, piece[sel], d)                    # opening, mid-eye (Lightning's droop past it, the rims meet at the corners)
            upper = high[piece[sel]] > 0
            def surf(zz):
                y = lin(v[:, 0], zz)
                return np.where(np.isnan(y), near(v[:, 0], zz), y)
            a_, b_ = surf(z['t_top']), surf(z['t_line'])
            drop = np.maximum(z['t_top'] - z['t_line'], 0)
            ang = drop / radius + np.radians(droop) * drop / max(float(drop.max()), 1e-6)
            dy, dz = v[:, 1] - a_, v[:, 2] - z['t_top']
            new = np.c_[v[:, 0], b_ + dy * np.cos(ang) - dz * np.sin(ang), z['t_line'] + dz * np.cos(ang) + dy * np.sin(ang)]
            co[sel[upper]] = new[upper]
            up += int(upper.sum())
        dup = np.isin(side, list(eyes))
        src = np.unique(m.tri[dup[m.tri].all(1)])
        m.double_sided(dup, tag='shut')                           # (its own vertices, reversed; the cards have both faces already)
        k = m.attrs['shut'] > 0
        m.co[k] = co[src]
        m.attrs['lash'][k] += 2
        n += int(k.sum())
    for _, (_, info) in lid_pics.items():
        if info:
            info['shut_lashes'] = n > 0
    log('lashes: %d vertices copied onto the shut lids (%d of them upper lashes, turned down)' % (n, up))


def bake_maps(meshes, pics, decode, ao=0.6, metal=0.5, relief=0.0, log=print):
    """NT's shading maps baked into the colour pictures (012 draws one texture with vertex light): kind 5 red = ambient
    occlusion (creases, seams), mixed in by `ao`; kind 2 blue = metal mask, whose mid tones go darker by `metal` (NT's
    metal reads deeper than its albedo); kind 3 = tangent-space normals, whose fine relief (seams, folds, muscle
    lines) is shaded in by `relief`: darker where the surface tilts away, lit from above in texture space. Same UV
    layout as the colour picture; resized to it when the sizes differ"""
    from PIL import Image
    done = set()
    for m in meshes:
        t = m.images[0]
        if t in done or t not in pics or not getattr(m, 'maps', None):
            continue
        done.add(t)
        h, w = pics[t].shape[:2]

        def chan(kind, c):
            if kind not in m.maps:
                return None
            im = Image.fromarray(decode(m.maps[kind])[..., c])
            return np.asarray(im.resize((w, h), Image.BILINEAR) if im.size != (w, h) else im, np.float64)[..., None] / 255.0
        occ, mt = chan(5, 0), chan(2, 2)
        p = pics[t].astype(np.float64)
        rgb = p[..., :3] / 255.0
        if relief and 3 in m.maps:
            rgb = rgb * relief_shade(chan(3, 0), chan(3, 1), relief)
        if occ is not None:
            rgb = rgb * (1.0 - ao * (1.0 - occ))
        if mt is not None:
            rgb = rgb * (1.0 - metal * mt * (1.0 - rgb))
        p[..., :3] = rgb * 255.0
        pics[t] = (p + 0.5).astype(np.uint8)
        log('maps baked: texture %d (occlusion %s, metal %s, relief %s)' % (t, occ is not None, mt is not None,
                                                                          bool(relief and 3 in m.maps)))


def material_pic(maps, decode, shape):
    """NT's shading maps for the native build's live lighting, one RGBA picture in the colour picture's UV layout:
    R, G = the tangent-space normal's x, y (kind 3), B = metal (kind 2 blue), A = kind 2 red (roughness). None when
    the part has no normal map. Missing metal / roughness: none / rough"""
    from PIL import Image
    if not maps or 3 not in maps:
        return None
    h, w = shape

    def chan(kind, c, fill):
        if kind not in maps:
            return np.full((h, w), fill, np.uint8)
        im = Image.fromarray(np.ascontiguousarray(decode(maps[kind])[..., c]))
        return np.asarray(im.resize((w, h), Image.BILINEAR) if im.size != (w, h) else im, np.uint8)
    return np.dstack([chan(3, 0, 128), chan(3, 1, 128), chan(2, 2, 0), chan(2, 0, 255)])


def relief_shade(r, g, amount):
    """tangent-space normal map channels (0..1, z rebuilt from x, y) -> shade factor (h, w, 1): 1 on flat surface, darker
    as the normal tilts (creases, seams); amount 0 = no change. Darken only: a light direction in texture space lands at
    random on rotated UV islands (pale blotches on Kain's chest), and the live lighting gives the direction"""
    x, y = r * 2 - 1, g * 2 - 1
    z = np.sqrt(np.clip(1 - x * x - y * y, 0, 1))
    return np.clip(1 + amount * (z - 1), 0.0, 1.0)


assert abs(relief_shade(np.array([0.5]), np.array([0.5]), 1.0)[0] - 1.0) < 0.01   # flat normal: unchanged
assert relief_shade(np.array([0.5]), np.array([0.9]), 1.0)[0] < 1.0               # tilted: darker, never lighter


def brighten(pic, g):
    """the picture brightened by g, per texel no more than its brightest channel takes (no clip, no hue shift)"""
    p = pic.astype(np.float64)
    rgb = p[..., :3]
    p[..., :3] = rgb * np.minimum(g, 255.0 / np.maximum(rgb.max(-1, keepdims=True), 1.0))
    return (p + 0.5).astype(np.uint8)


def skin_gain(meshes, pics, gain, log=print):
    """the texels the skin-shaded parts (NT 'Sss': face, arms, hands) map, brightened by gain: NT's subsurface shader
    draws skin about this much lighter than its texture, 012 draws the texture as it is (12 Dec: NT Bartz / Cloud skin
    ~1.4x darker than retail on the same stage). Only those texels: clothes on the same texture stay"""
    from PIL import Image, ImageDraw
    masks = {}
    for m in meshes:
        t = m.images[0]
        if not getattr(m, 'skin', False) or t not in pics:
            continue
        h, w = pics[t].shape[:2]
        if t not in masks:
            masks[t] = Image.new('L', (w, h), 0)
        d = ImageDraw.Draw(masks[t])
        for tri in m.uv:
            d.polygon([(float(u) * w, (1.0 - float(v)) * h) for u, v in tri], fill=255)
    from scipy import ndimage
    for t, mk in masks.items():
        sel = ndimage.binary_fill_holes(np.asarray(mk) > 0)   # the eye openings too: prep.lids paints the lids from them (were 1.35x darker)
        pics[t] = np.where(sel[..., None], brighten(pics[t], gain), pics[t])
        log('skin x%.2f: texture %d, %d texels' % (gain, t, int(sel.sum())))
