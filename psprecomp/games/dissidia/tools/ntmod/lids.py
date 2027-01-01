#!/usr/bin/env python3
"""The closed eye. NT shuts its eyes by moving the face mesh; the game's face animation only swaps the picture on the
eyelid mesh. So that mesh is a patch of its own over each eye opening and a margin round it, lying on the face: clear
while the eye is open, and for a shut (or half shut) one painted with the skin round the eye. The margin is there
because NT paints a dark rim round the opening, which stood round a lid that only filled the hole. The skin is the face
texture itself with the eye's paint taken out and filled in from what lies round it, so the patch meets the face in the
same colour; the lid's edge gets the lash line.

NT world: cm, front = -Y, up = +Z."""
from functools import partial

import numpy as np

SIDE, UP, DOWN = 0.5, 0.45, 0.4          # the patch past the opening, cm
RING = 0.14                              # always taken out round the opening: NT's painted rim, cm
WORN = 1.4                               # further than this before the eye is no face: the ninja's headband, one mesh with it, cm
INK = (30, 20, 18)
HALF = 0.5                               # what the half shut lash copy covers (face.COVER's middle states lie round it)


def _bilinear(img, px, py):
    h, w = img.shape[:2]
    px = np.clip(px, 0, w - 1.001); py = np.clip(py, 0, h - 1.001)
    x0 = np.floor(px).astype(int); y0 = np.floor(py).astype(int)
    fx = (px - x0)[..., None]; fy = (py - y0)[..., None]
    a = img[y0, x0]; b = img[y0, x0 + 1]; c = img[y0 + 1, x0]; d = img[y0 + 1, x0 + 1]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def _fill(img, hole):
    """the pixels of `hole` filled smoothly from those round it (Laplace)"""
    from scipy.sparse import coo_matrix
    from scipy.sparse.linalg import spsolve
    h, w = hole.shape
    at = np.full(hole.shape, -1); at[hole] = np.arange(hole.sum())
    r, c = np.nonzero(hole)
    n = np.zeros(len(r)); rhs = np.zeros((len(r), img.shape[2])); I, J = [], []
    for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        rr, cc = r + dr, c + dc
        ok = (rr >= 0) & (rr < h) & (cc >= 0) & (cc < w)
        n += ok
        k = np.flatnonzero(ok); q = at[rr[k], cc[k]]
        I.append(k[q >= 0]); J.append(q[q >= 0])
        out = k[q < 0]
        rhs[out] += img[rr[out], cc[out]]
    I, J = np.concatenate(I + [np.arange(len(r))]), np.concatenate(J + [np.arange(len(r))])
    A = coo_matrix((np.r_[-np.ones(len(I) - len(r)), n], (I, J)), shape=(len(r),) * 2).tocsc()
    out = img.copy()
    out[hole] = np.stack([spsolve(A, rhs[:, k]) for k in range(img.shape[2])], 1)
    return out


def _front(co, tri, gx, gz):
    """y of the frontmost surface of the triangles at each place of the grid (gx, gz: regular), inf where there is none"""
    out = np.full(gx.shape, np.inf)
    xs, zs = gx[0], gz[:, 0]                                  # (zs falls)
    for t in co[tri]:
        i0, i1 = np.searchsorted(xs, (t[:, 0].min(), t[:, 0].max()))
        j0, j1 = np.searchsorted(-zs, (-t[:, 2].max(), -t[:, 2].min()))
        if i0 == i1 or j0 == j1:
            continue
        (ax, ay, az), (bx, by, bz), (cx, cy, cz) = t
        d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz)
        if abs(d) < 1e-12:
            continue
        X, Z = gx[j0:j1, i0:i1], gz[j0:j1, i0:i1]
        u = ((bz - cz) * (X - cx) + (cx - bx) * (Z - cz)) / d
        v = ((cz - az) * (X - cx) + (ax - cx) * (Z - cz)) / d
        y = np.where((u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6), u * ay + v * by + (1 - u - v) * cy, np.inf)
        out[j0:j1, i0:i1] = np.minimum(out[j0:j1, i0:i1], y)
    return out


def _seen(balls, face_co, face_tri, x, z, w):
    """the part of the eyeball seen from the front between the lids round (x, z): (top rim points, lower rim points), or None.
    The face mesh's own rim can lie behind the lids, tucked in (Tifa's was 1.65 cm wide, her eye 2.4)"""
    from scipy.interpolate import LinearNDInterpolator
    from scipy.ndimage import label
    gx, gz = np.meshgrid(np.linspace(x - w, x + w, 121), np.linspace(z + w * 0.6, z - w * 0.6, 81))
    t = face_co[face_tri]
    near = (t[:, :, 0].max(1) > x - w) & (t[:, :, 0].min(1) < x + w) & (t[:, :, 2].max(1) > z - w) & (t[:, :, 2].min(1) < z + w)
    f = _front(face_co, face_tri[near], gx, gz)
    best = None
    for c in balls:
        c = c[np.unique(np.round(c[:, [0, 2]], 4), axis=0, return_index=True)[1]]
        q = LinearNDInterpolator(c[:, [0, 2]], c[:, 1])(gx, gz)
        lab, _ = label(~np.isnan(q) & (np.nan_to_num(q, nan=np.inf) < np.where(np.isinf(f), 1e9, f)))
        k = lab[40, 60]
        m = lab == k
        if k and (best is None or m.sum() > best.sum()) and not (m[0].any() or m[-1].any() or m[:, 0].any() or m[:, -1].any()):
            best = m
    if best is None:
        return None
    cols = np.flatnonzero(best.any(0))
    return ([(gx[0, i], gz[best[:, i].argmax(), 0]) for i in cols], [(gx[0, i], gz[len(gz) - 1 - best[::-1, i].argmax(), 0]) for i in cols])


def _surface(linear, nearest, x, z):
    v = linear(x, z)
    return np.where(np.isnan(v), nearest(x, z), v)


def make_patch(cap_co, cap_front, face_co, face_n, face_uv, face_rim, tex, face_tri, W=256, H=128, push=0.1, nx=28, nz=18, balls=(), log=print):
    """cap_co: NT's eye shell (its front vertices cap_front), which gives the eyeball's shape and says where the eye is.
    tex: the face texture, float RGB(A), rows top down. balls: the small pieces about (prep._small_pieces): the eyeball
    among them, whose cornea can stand out of the shell (Tifa). -> dict: 'co' (nz x nx x 3 grid, top row first), 'skin' (H x W x 3
    float, over the patch's box), 'box' (x0, x1, z0, z1), 'x' / 'top' / 'low' (per picture column: x and the opening's
    upper and lower rim, z), 'ends' (the corners' x), 'surf' (x, z -> the patch's y), 'side'"""
    from scipy.interpolate import LinearNDInterpolator, NearestNDInterpolator
    from scipy.ndimage import binary_dilation, distance_transform_edt, gaussian_filter
    x0, x1, z0, z1 = cap_co[:, 0].min(), cap_co[:, 0].max(), cap_co[:, 2].min(), cap_co[:, 2].max()
    dx, dz = (x1 - x0) * 0.1, (z1 - z0) * 0.18
    rim = face_rim & (face_co[:, 0] > x0 - dx) & (face_co[:, 0] < x1 + dx) & (face_co[:, 2] > z0 - dz) & (face_co[:, 2] < z1 + dz) \
        & (face_co[:, 1] < cap_co[:, 1].max()) & (face_co[:, 1] > cap_co[:, 1].min() - WORN)
    if rim.sum() < 8:
        raise ValueError('no eye opening under the shell')
    rx, rz = face_co[rim, 0], face_co[rim, 2]
    a, b = rx.min(), rx.max()
    za, zb = rz[rx.argmin()], rz[rx.argmax()]
    t, l = [], []
    bins = np.linspace(a, b, 15)
    for b0, b1 in zip(bins[:-1], bins[1:]):
        m = np.flatnonzero((rx >= b0) & (rx <= b1))
        if len(m):
            i, j = m[rz[m].argmax()], m[rz[m].argmin()]
            t.append((rx[i], rz[i])); l.append((rx[j], rz[j]))
    bx, bz, bw = (a + b) / 2, (np.median([p[1] for p in t]) + np.median([p[1] for p in l])) / 2, b - a
    eye = [c for c in balls if np.hypot(c[:, 0].mean() - bx, c[:, 2].mean() - bz) < bw and np.ptp(c[:, 0]) > 0.5 * bw
           and abs(c[:, 1].mean() - cap_co[:, 1].mean()) < 1.5]
    seen = _seen(eye, face_co, face_tri, bx, bz, max(1.6 * bw, 2.2)) if eye else None
    if seen and np.ptp([p[0] for p in seen[0]]) > 0.5 * bw:
        t, l = seen
        a, b = t[0][0], t[-1][0]
        za, zb = (t[0][1] + l[0][1]) / 2, (t[-1][1] + l[-1][1]) / 2
    ends = [(a, za), (b, zb)]
    curve = lambda p, x: np.polyval(np.polyfit(*np.array(p + ends).T, 3, w=[1] * len(p) + [4, 4]), np.clip(x, a, b))
    X0, X1 = a - SIDE, b + SIDE
    xs = X0 + (np.arange(W) + 0.5) / W * (X1 - X0)
    top, low = curve(t, xs), curve(l, xs)
    top = np.maximum(top, low)
    Z0, Z1 = low.min() - DOWN, top.max() + UP
    zs = Z1 - (np.arange(H) + 0.5) / H * (Z1 - Z0)
    # the surface: the face, and NT's shell across the opening
    pad = 0.6
    near = (face_co[:, 0] > X0 - pad) & (face_co[:, 0] < X1 + pad) & (face_co[:, 2] > Z0 - pad) & (face_co[:, 2] < Z1 + pad) \
        & (face_n[:, 1] < -0.25) & (face_co[:, 1] < cap_co[:, 1].max() + 1.0) & (face_co[:, 1] > cap_co[:, 1].min() - WORN)
    fp = face_co[near]
    c = cap_co[cap_front]
    inside = (c[:, 0] > a) & (c[:, 0] < b) & (c[:, 2] < np.interp(c[:, 0], xs, top)) & (c[:, 2] > np.interp(c[:, 0], xs, low))
    pts = np.concatenate([fp, c[inside]])
    pts = pts[np.unique(np.round(pts[:, [0, 2]], 4), axis=0, return_index=True)[1]]
    lin, nn = LinearNDInterpolator(pts[:, [0, 2]], pts[:, 1]), NearestNDInterpolator(pts[:, [0, 2]], pts[:, 1])
    gx, gz = np.meshgrid(np.linspace(X0, X1, nx), np.linspace(Z1, Z0, nz))
    def raw(x, z):
        y = lin(x, z)
        return np.where(np.isnan(y), nn(x, z), y)
    y = raw(gx, gz)
    over = []
    for c in eye:                                         # (over the eyeball, whose cornea can stand out of the shell)
        c = c[np.unique(np.round(c[:, [0, 2]], 4), axis=0, return_index=True)[1]]
        q = LinearNDInterpolator(c[:, [0, 2]], c[:, 1])(gx, gz)
        over.append(q)
        hole = (gx > a) & (gx < b) & (gz < np.interp(gx, xs, top)) & (gz > np.interp(gx, xs, low))
        y = np.where(hole & ~np.isnan(q), np.fmin(y, q), y)
    # a shut lid is smooth over the rim's step; the patch's edge stays on the face
    edge = np.minimum.reduce([np.arange(nx)[None, :] * np.ones((nz, 1)), np.arange(nx)[None, ::-1] * np.ones((nz, 1)),
                              np.arange(nz)[:, None] * np.ones((1, nx)), np.arange(nz)[::-1, None] * np.ones((1, nx))])
    k = np.clip(edge / 3.0, 0, 1)
    y = np.minimum(y, y * (1 - k) + gaussian_filter(y, 1.2) * k) - (0.03 + (push - 0.03) * k)
    for q in over:                                        # (the game's depth buffer needs the gap everywhere: Zidane's outer corners)
        y = np.where(np.isnan(q), y, np.fmin(y, q - push))
    surf_l, surf_n = LinearNDInterpolator(np.c_[gx.ravel(), gz.ravel()], y.ravel()), NearestNDInterpolator(np.c_[gx.ravel(), gz.ravel()], y.ravel())
    surf = partial(_surface, surf_l, surf_n)               # (not a closure: the patch goes from one process to another)
    # the skin: the face texture as it lies there, the eye's paint filled in
    PX, PZ = np.meshgrid(xs, zs)
    fh, fw = tex.shape[:2]
    uvl, uvn = LinearNDInterpolator(fp[:, [0, 2]], face_uv[near]), NearestNDInterpolator(fp[:, [0, 2]], face_uv[near])
    uv = uvl(PX, PZ)
    uv = np.where(np.isnan(uv), uvn(PX, PZ), uv)
    skin = _bilinear(tex[..., :3], uv[..., 0] * fw, (1 - uv[..., 1]) * fh).astype(float)
    hole = (PX > a) & (PX < b) & (PZ < top[None]) & (PZ > low[None])
    cm = ((Z1 - Z0) / H, (X1 - X0) / W)
    dist = distance_transform_edt(~hole, sampling=cm)
    lum = skin.mean(2)
    good = np.median(lum[(dist > 0.3)]) if (dist > 0.3).any() else np.median(lum)
    frame = np.minimum.reduce([PX - X0, X1 - PX, PZ - Z0, Z1 - PZ])
    paint = (dist < RING) | ((lum < 0.82 * good) & (dist < 0.42) & (frame > 0.06))   # (eyeliner and painted lashes reach past the rim)
    paint = binary_dilation(paint, iterations=2) & (frame > 0.02)
    skin = np.clip(_fill(skin, paint), 0, 1)
    side = 1 if cap_co[:, 0].mean() > 0 else 2
    log('eyelid %d: opening %.2f x %.2f cm, patch %.2f x %.2f, %d%% of it filled in' % (side, b - a, (top - low).max(), X1 - X0, Z1 - Z0, 100 * paint.mean()))
    return {'co': np.stack([gx, y, gz], 2), 'skin': skin, 'box': (X0, X1, Z0, Z1), 'x': xs, 'top': top, 'low': low, 'ends': (a, b), 'surf': surf, 'side': side}


def edge(p, cover):
    """the lid's edge (z per picture column) when it covers that share of the opening"""
    return p['top'] + cover * (p['low'] - p['top'])


def lid_picture(p, cover, W, H):
    """the patch's picture (uint8 RGBA, H x W) for a lid over `cover` of the opening: skin down to the lid's edge (all of
    it when shut), the lash line on the edge and a soft crease where the open lid was"""
    from PIL import Image
    if cover <= 0:
        return np.zeros((H, W, 4), np.uint8)
    skin = p['skin']
    h, w = skin.shape[:2]
    X0, X1, Z0, Z1 = p['box']
    z = (Z1 - (np.arange(h) + 0.5) / h * (Z1 - Z0))[:, None]
    a, b = p['ends']
    mid = np.clip(np.minimum(p['x'] - a, b - p['x']) / 0.35, 0, 1)[None]      # (nothing past the corners, thin at them)
    e = edge(p, cover)[None]
    gone = np.clip((p['top'] - p['low'])[None] * cover / 0.3, 0, 1)
    crease = 0.16 * np.exp(-((z - p['top'][None] - 0.05) / 0.06) ** 2) * mid * gone
    shade = 0.12 * np.exp(-(np.maximum(z - e, 0) / 0.18) ** 2) * mid
    col = skin * (1 - crease - shade)[..., None]
    line = np.clip(1.6 - np.abs(z - e - 0.02) / 0.04, 0, 1) * np.clip(mid * 1.5, 0, 1) * 0.9
    col = col * (1 - line[..., None]) + np.array(INK) / 255.0 * line[..., None]
    al = np.ones((h, w)) if cover >= 1 else (z > e - 0.05 * mid).astype(float)
    rgb = Image.fromarray((np.clip(col, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((W, H), Image.LANCZOS)
    a_ = np.asarray(Image.fromarray((al * 255).astype(np.uint8)).resize((W, H), Image.BOX)) >= 128
    return np.dstack([np.asarray(rgb) * a_[..., None], a_.astype(np.uint8) * 255]).astype(np.uint8)
