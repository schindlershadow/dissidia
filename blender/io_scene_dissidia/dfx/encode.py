"""Part encoding for GMO export, from plain arrays (no Blender): used by the add-on's exporter and by tools that build
bodies outside Blender (games/dissidia/tools/ntmod).

encode_part_arrays(co, tris, tmat, lv, uv, col, vw, ...) writes a part's meshes and vertex arrays:
  co    (nv, 3) vertex positions, armature (GMO) space
  tris  (nt, 3) loop (corner) indices of each triangle
  tmat  (nt,)   material slot of each triangle
  lv    (nl,)   vertex of each loop
  uv    (nl, 2) per-loop UVs, GMO orientation (v down)
  col   (nl, 4) per-loop colours
  vw    [nv] {bone index: weight}
"""
import struct

import numpy as np

from .chunks import Chunk, MESH, ARRAYS, MATERIAL, BONE
from .gmo import VertexArray, DrawCall, make_ref
from .strips import list_to_strip

MAX_SUBSET = 8          # PSP GE skinning matrix limit per draw
# a draw's vertex count is 16 bits on the GE (PRIM count; the GMO DrawCall's verts_per_prim feeds it) and its indices are
# 16 bits: past 65,535 the count wraps and most of the draw is lost (a 41k-triangle body drew its head as a few scraps)
MAX_DRAW_TRIS = 65535 // 3


class EncodeError(Exception):
    pass


def set_cmd(bone_chunk, ctype, payload):
    for c in bone_chunk.children:
        if c.type == ctype:
            c.payload = payload
            return
    # insert after ParentBone if present
    idx = next((i + 1 for i, c in enumerate(bone_chunk.children) if c.type == 0x8041), 0)
    bone_chunk.children.insert(idx, Chunk(ctype, payload=payload))


def limit_weights(w, limit=4):
    items = sorted(w.items(), key=lambda kv: -kv[1])[:limit]
    s = sum(v for _, v in items) or 1.0
    return {k: v / s for k, v in items}


def batch_triangles(tri_bones, limit=MAX_SUBSET, max_tris=MAX_DRAW_TRIS):
    """Greedy grouping of triangles so each batch references <= limit bones and holds <= max_tris triangles."""
    batches = []
    for ti, bs in enumerate(tri_bones):
        for b in batches:
            u = b['bones'] | bs
            if len(u) <= limit and len(b['tris']) < max_tris:
                b['bones'] = u
                b['tris'].append(ti)
                break
        else:
            batches.append({'bones': set(bs), 'tris': [ti]})
    return batches


# ---------------------------------------------------------------- parts
def encode_part_arrays(name, co, tris, tmat, lv, uv, col, vw, part_chunk, owner_chunk, part_index, bone_names, worlds,
                       pos_off, pos_scl, uv_off, uv_scl, mat_index_of_slot):
    bone_index = {n: i for i, n in enumerate(bone_names)}
    vw = [limit_weights(w) if w else w for w in vw]
    # owner fallback for unweighted vertices
    owner_name = owner_chunk.name
    for i, w in enumerate(vw):
        if not w:
            vw[i] = {bone_index[owner_name]: 1.0} if owner_name in bone_index else {}

    palette = sorted({b for w in vw for b in w})
    if not palette:
        raise EncodeError(f'{name}: no vertex weights')
    pal_pos = {b: i for i, b in enumerate(palette)}

    meshes, arrays = [], []
    for gm in sorted(set(mat_index_of_slot[s] for s in set(tmat.tolist()))):
        slots = [s for s, m in mat_index_of_slot.items() if m == gm]
        sel = np.nonzero(np.isin(tmat, slots))[0]
        tri_bones = [set().union(*(vw[lv[l]].keys() for l in tris[t])) for t in sel]
        for batch in batch_triangles(tri_bones):
            subset = sorted(batch['bones'])
            sub_pos = {b: i for i, b in enumerate(subset)}
            vmap, P, T, C, W, idx = {}, [], [], [], [], []
            for k in batch['tris']:
                for l in tris[sel[k]]:
                    v = lv[l]
                    key = (v, round(uv[l, 0], 5), round(uv[l, 1], 5), tuple(np.round(col[l], 3)))
                    if key not in vmap:
                        vmap[key] = len(P)
                        P.append(co[v]); T.append(uv[l]); C.append(col[l])
                        w = np.zeros(len(subset))
                        for b, wt in vw[v].items():
                            w[sub_pos[b]] = wt
                        W.append(w)
                    idx.append(vmap[key])
            P = (np.array(P) - pos_off) / pos_scl
            T = (np.array(T) - uv_off) / uv_scl
            if np.abs(P).max() > 1.02 or T.min() < -0.02 or T.max() > 2.02:
                raise EncodeError(f'{name}: geometry/UVs outside encodable range')
            P = np.clip(P, -1.0, 32767 / 32768); T = np.clip(T, 0.0, 65535 / 32768)
            ai = len(arrays)
            arr = VertexArray.encode(f'arrays-{ai}-0000', P, T, np.array(C), np.array(W), len(subset))
            arrays.append(arr)
            mc = Chunk(MESH)
            mc.name = f'16mesh-{part_index}-{len(meshes):04d}'
            mc.children.append(Chunk(0x8061, payload=struct.pack('<I', make_ref(MATERIAL, gm, scope=2))))
            mc.children.append(Chunk(0x8062, payload=struct.pack(f'<I{len(subset)}I', len(subset), *[pal_pos[b] for b in subset])))
            strip = list_to_strip(idx)          # the runtime decodes every index: a strip is ~1 per triangle, a list 3
            dc = DrawCall(make_ref(ARRAYS, ai), 4, len(strip), 1, strip) if strip else DrawCall(make_ref(ARRAYS, ai), 3, len(idx), 1, idx)
            mc.children.append(Chunk(0x8066, payload=dc.to_payload()))
            meshes.append(mc)

    part_chunk.children = meshes + [a.to_chunk() for a in arrays]
    # owner bone palette + inverse bind matrices
    set_cmd(owner_chunk, 0x8044, struct.pack(f'<I{len(palette)}I', len(palette), *[make_ref(BONE, b) for b in palette]))
    offs = b''.join(np.linalg.inv(worlds[b]).T.astype('<f4').tobytes() for b in palette)
    set_cmd(owner_chunk, 0x8045, struct.pack('<I', len(palette)) + offs)
    return len(meshes), sum(a.count for a in arrays)
