#!/usr/bin/env python3
"""The closed-eye picture for one NT eye shell (nt_prep.py --lids), drawn from the face texture's own painted closed
eye instead of a flat procedural lid. NT paints the eyes closed in the face texture (smoky upper lid, lash line thick
towards the outer corner, pink lower lid); in the game the face mesh keeps its open-eye shape, so the shell that covers
the opening gets that painting warped onto it:

  across: the eye corners of the opening (the face mesh's hole rim) land on the painted eye's corners (linear fit)
  down:   the painted lash line is bent to a curve `line` of the way from the opening's upper rim to its lower rim
          (per column), the lower-lid band below it is fitted so the shell meets the face mesh's lower lid with the
          same texels, and above the line the texture is sampled at its isotropic scale (upper-lid shading)

Geometry comes as an .npz (nt_prep.py writes it, nt_liddump.py for prototyping): face_co, face_uv, face_rim (boundary
vertices), cap<N>_co.  Output: the lid picture (W x H, row 0 = top, the whole shell bounding box) and a sidecar .json
with the rows of the opening's top, the lash line and the opening's bottom at the centre column (nt_facesheet.py uses
them for the half-closed cells).

  nt_lidpic.py geometry.npz face.png out_dir [--caps 21,23] [--line 0.58] [--size 256x96] [--ink 0.35] [--lift 0.9]
"""
import json
import os
import sys

import numpy as np


def _bilinear(img, px, py):
    h, w = img.shape[:2]
    px = np.clip(px, 0, w - 1.001); py = np.clip(py, 0, h - 1.001)
    x0 = np.floor(px).astype(int); y0 = np.floor(py).astype(int)
    fx = (px - x0)[..., None]; fy = (py - y0)[..., None]
    a = img[y0, x0]; b = img[y0, x0 + 1]; c = img[y0 + 1, x0]; d = img[y0 + 1, x0 + 1]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def _smooth_fit(x, y, deg, xs):
    if len(x) <= deg:
        return np.full_like(xs, float(np.mean(y)) if len(y) else 0.0)
    return np.polyval(np.polyfit(x, y, deg), xs)


def make_lid(cap_co, face_co, face_uv, face_rim, tex, W=256, H=96, line=0.58, ink=0.35, lift=0.9, log=print):
    """cap_co: the shell's vertices (world, NT cm, front = -Y, up = +Z); tex: float RGB(A) image (rows top-down).
    Returns (picture HxWx4 float 0..1, info dict)."""
    fh, fw = tex.shape[:2]
    co = cap_co
    side = 1 if co[:, 0].mean() > 0 else 2
    x0, x1, z0, z1 = co[:, 0].min(), co[:, 0].max(), co[:, 2].min(), co[:, 2].max()
    dx, dz = (x1 - x0) * 0.35, (z1 - z0) * 0.6
    near = (face_co[:, 0] > x0 - dx * 0.3) & (face_co[:, 0] < x1 + dx * 0.3) & (face_co[:, 2] > z0 - dz * 0.3) & \
           (face_co[:, 2] < z1 + dz * 0.3) & (face_co[:, 1] < co[:, 1].max()) & face_rim
    rs = (face_co[near, 0] - x0) / (x1 - x0)                        # rim points in cell coordinates (s across, t down)
    rt = (z1 - face_co[near, 2]) / (z1 - z0)
    rpx = face_uv[near, 0] * fw; rpy = (1 - face_uv[near, 1]) * fh
    sa, sb = rs.min(), rs.max()
    ia, ib = rs.argmin(), rs.argmax()
    # the opening's upper rim (smallest t per column) and lower rim (largest t), each as a smooth curve of s
    bins = np.linspace(sa, sb, 13)
    top_s, top_t, low_s, low_t, low_py = [], [], [], [], []
    for b0, b1 in zip(bins[:-1], bins[1:]):
        m = (rs >= b0) & (rs <= b1)
        if not m.any():
            continue
        i = np.flatnonzero(m)
        top_s.append(rs[i].mean()); top_t.append(rt[i].min())
        j = i[rt[i].argmax()]
        low_s.append(rs[j]); low_t.append(rt[j]); low_py.append(rpy[j])
    xs = (np.arange(W) + 0.5) / W
    xc = np.clip(xs, sa, sb)                                         # beyond the corners the curves hold their corner values
    # the corners belong to both curves (weighted so the fits pass close to them)
    cs = np.r_[top_s, rs[ia], rs[ib]]; ct = np.r_[top_t, rt[ia], rt[ib]]
    ls = np.r_[low_s, rs[ia], rs[ib]]; lt = np.r_[low_t, rt[ia], rt[ib]]
    wgt = np.r_[np.ones(len(top_s)), 4, 4]
    t_top = np.polyval(np.polyfit(cs, ct, 2, w=wgt), xc)
    t_low = np.polyval(np.polyfit(ls, lt, 2, w=np.r_[np.ones(len(low_s)), 4, 4]), xc)
    t_low = np.maximum(t_low, t_top)
    # across: cell s -> texture column, a line through the rim points
    px = np.polyval(np.polyfit(rs, rpx, 1), xs)
    kx = abs(np.polyfit(rs, rpx, 1)[0]) / (x1 - x0)                 # texture px per cm
    kv = kx * (z1 - z0) / H                                          # texture px per cell row (isotropic)
    # the painted lash line: the darkest row of each texture column between the rims' rows
    lum = tex[..., :3].sum(2)
    pxi = np.arange(int(rpx.min()) - 2, int(rpx.max()) + 3)
    lo_row, hi_row = int(rpy.min()) - 4, int(rpy.max()) + 2
    line_py = np.array([lo_row + lum[lo_row:hi_row, c].argmin() for c in pxi], float)
    line_fit = np.polyfit(pxi, line_py, 3)
    py_line = np.polyval(line_fit, np.clip(px, pxi.min(), pxi.max()))
    py_low = np.polyval(np.polyfit(np.r_[low_s, rs[ia], rs[ib]], np.r_[low_py, rpy[ia], rpy[ib]], 2,
                                   w=np.r_[np.ones(len(low_s)), 4, 4]), xc) if len(low_s) > 2 else np.full(W, rpy.max())
    py_low = np.maximum(py_low, py_line + 0.5)
    # the lash line's row in the cell, `line` of the way down the opening
    t_line = t_top + line * (t_low - t_top)
    # rows: above the line isotropic, below it fitted to meet the face mesh's lower lid at the opening's lower rim
    valid = (t_low - t_line) * H > 3                                 # ill-conditioned near the corners: a smooth fit
    if valid.sum() > 6:
        slope_lo = np.polyval(np.polyfit(xs[valid], ((py_low - py_line) / (t_low - t_line) / H)[valid], 2), xc)
    else:
        slope_lo = np.full(W, kv)
    slope_lo = np.clip(slope_lo, 0.5 * kv, 2.0 * kv)
    ys = (np.arange(H) + 0.5) / H
    T = ys[:, None]
    d = (T - t_line[None, :]) * H                                    # rows below the line
    PY = np.where(d <= 0, py_line[None, :] + d * kv, py_line[None, :] + d * slope_lo[None, :])
    PX = np.broadcast_to(px[None, :], (H, W))
    cell = _bilinear(tex, PX, PY)
    if cell.shape[2] == 3:
        cell = np.concatenate([cell, np.ones((H, W, 1), cell.dtype)], 2)
    cell = cell.copy(); cell[..., 3] = 1.0
    lumc = cell[..., :3].mean(2)
    reach = np.exp(-(d / 3.0) ** 2)                                  # within ~3 rows of the line
    dark = np.clip((0.55 - lumc) / 0.35, 0, 1) * reach
    if lift > 0:
        # NT's painting round the eye is dark (smoky shadow, pink lower lid): on the small shell in game it read as a
        # sunken socket. Pull the lid skin towards the cheek's colour (the texture just under the opening), keeping the
        # lash line and a soft shade band above it.
        cx = slice(int(W * 0.35), int(W * 0.65))
        patch = _bilinear(tex, np.broadcast_to(px[None, cx], (8, cx.stop - cx.start)),
                          py_low[None, cx] + np.arange(10, 18)[:, None])
        skin = np.median(patch[..., :3].reshape(-1, 3), 0)
        shade = np.exp(-(np.minimum(d, 0) / 4.0) ** 2) * 0.35 + np.exp(-(np.maximum(d, 0) / 3.0) ** 2) * 0.2   # near the line
        w = lift * (1 - np.clip(shade + dark, 0, 1))
        cell[..., :3] = cell[..., :3] * (1 - w[..., None]) + skin * w[..., None]
    if ink > 0:
        # deepen the line (the 3.6x upscale softens it): darker pixels within the line's reach get pulled towards ink
        cell[..., :3] *= (1 - ink * dark)[..., None]
    mid = W // 2
    info = {'side': side, 'top': float(t_top[mid] * H), 'line': float(t_line[mid] * H), 'low': float(t_low[mid] * H),
            't_top': t_top.tolist(), 't_line': t_line.tolist(), 't_low': t_low.tolist(),   # per column, 0..1 down the shell (prep.close_lashes)
            'corners': [float(sa * W), float(sb * W)], 'px_per_cm': float(kx), 'rim_points': int(near.sum())}
    log('NTLIDPIC side %d: opening rows %.1f..%.1f (of %d), lash line row %.1f, %.1f texture px/cm, %d rim points'
        % (side, info['top'], info['low'], H, info['line'], kx, near.sum()))
    return cell, info


def run(npz, face_png, out_dir, caps=(21, 23), W=256, H=96, line=0.58, ink=0.35, lift=0.9, log=print):
    from PIL import Image
    d = np.load(npz)
    tex = np.asarray(Image.open(face_png).convert('RGBA')).astype(np.float32) / 255.0
    outs = []
    for part in caps:
        cell, info = make_lid(d['cap%d_co' % part], d['face_co'], d['face_uv'], d['face_rim'], tex, W, H, line, ink, lift, log)
        path = os.path.join(out_dir, 'lid_%d.png' % info['side'])
        Image.fromarray((np.clip(cell, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA').save(path)
        json.dump(info, open(path[:-4] + '.json', 'w'))
        outs.append(path)
    return outs


if __name__ == '__main__':
    a = sys.argv[1:]
    opt = lambda k, dflt: a[a.index(k) + 1] if k in a else dflt
    caps = [int(x) for x in opt('--caps', '21,23').split(',')]
    W, H = [int(x) for x in opt('--size', '256x96').split('x')]
    print(run(a[0], a[1], a[2], caps, W, H, float(opt('--line', 0.58)), float(opt('--ink', 0.35)), float(opt('--lift', 0.9))))
