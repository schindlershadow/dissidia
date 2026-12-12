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
        m.skin = 'Sss' in (s.name or '')                        # NT's skin shader (subsurface): drawn lighter than its texture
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


def scalp(face, hair, keep_boxes=()):
    """NT's shader paints the hair colour over the face where its alpha is low (scalp, hairline); baked in: the face
    colour blended toward the hair's mean colour (a touch darker) by 1 - alpha, except inside keep_boxes (x0, y0, x1,
    y1 picture pixels: brows, eyes, nose, lips, ears, where the alpha is a skin mask). -> opaque picture"""
    h = hair.astype(np.float64) / 255.0
    w = h[..., 3:4]
    hc = (h[..., :3] * w).reshape(-1, 3).sum(0) / max(float(w.sum()), 1e-6) * 0.92
    f = face.astype(np.float64) / 255.0
    a = f[..., 3:4].copy()
    for x0, y0, x1, y1 in keep_boxes:
        a[y0:y1, x0:x1] = 1.0
    f[..., :3] = f[..., :3] * a + hc * (1 - a)
    f[..., 3] = 1.0
    return (f * 255 + 0.5).astype(np.uint8)


def lashes(meshes, parts, face_picture):
    """NT's upper lash cards: they move onto the face-animation texture with the eyelids (a closed lid hides them):
    attrs lash (1 = left eye, 2 = right) and lash_uv (where the vertex is in the strip the cards draw, 0..1, v up);
    drawn from both sides (the game culls back faces). -> the strip picture (from the face picture, before the scalp
    bake flattens its alpha)"""
    sel = [m for m in meshes if m.attrs['part'][0] in parts]
    uvs = np.concatenate([m.uv.reshape(-1, 2) for m in sel])
    u0, v0 = uvs.min(0); u1, v1 = uvs.max(0)
    h, w = face_picture.shape[:2]
    strip = face_picture[h - int(np.ceil(v1 * h)):h - int(v0 * h), int(u0 * w):int(np.ceil(u1 * w))].copy()
    for m in sel:
        m.attr('lash')[:] = np.where(m.co[:, 0] > 0, 1, 2)
        luv = np.zeros((len(m), 2))
        flat = m.uv.reshape(-1, 2)
        luv[m.tri.reshape(-1)] = np.c_[(flat[:, 0] - u0) / (u1 - u0), (flat[:, 1] - v0) / (v1 - v0)]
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


def lids(meshes, caps, face_part, line=0.58, ink=0.35, lift=0.6, W=256, H=96, push=0.15, log=print):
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
        o.attrs['lid_uv'] = luv
        o.images, o.cutout = [face.images[0]], [False]
        o.co = co + o.vertex_normals() * push
    return out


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
    for t, mk in masks.items():
        sel = np.asarray(mk) > 0
        p = pics[t].astype(np.float64)
        p[sel, :3] = np.clip(p[sel, :3] * gain, 0, 255)
        pics[t] = (p + 0.5).astype(np.uint8)
        log('skin x%.2f: texture %d, %d texels' % (gain, t, int(sel.sum())))
