"""A 012 model (GMO) with a new body: the build's fitted mesh written as part 0 of the character's own model (the rig),
for charmod_gmo.skin_from_body. Same encoding as the Blender add-on's exporter (dfx.encode): only the body part is
written; its materials and textures are new ones cloned from the rig's (as the exporter does for new materials), and the
model's position / UV range is widened when the body reaches past it (skin_from_body only reads part 0, and re-encodes
it into the rig's range itself).
"""
import os
import struct
import sys

import numpy as np

_DFX = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', '..', '..', 'blender',
                                     'io_scene_dissidia'))
if os.path.isdir(os.path.join(_DFX, 'dfx')) and _DFX not in sys.path:
    sys.path.insert(0, _DFX)

from dfx.chunks import GmoFile, BONE, MATERIAL, TEXTURE, PART  # noqa: E402
from dfx.encode import bind_worlds, normalised, encode_part_arrays  # noqa: E402
from dfx.gmo import Character, make_ref  # noqa: E402
from dfx import gim  # noqa: E402

from .mesh import from_world  # noqa: E402

PSP_MAX_TEX = 512


def _insert_after_last(model, ctype, chunks):
    kids = model.children
    i = max(k for k, c in enumerate(kids) if c.type == ctype)
    kids[i + 1:i + 1] = chunks


def _set_8015(model, sel, floats):
    for c in model.find(0x8015):
        if struct.unpack_from('<I', c.payload)[0] == sel:
            c.payload = struct.pack('<I%df' % len(floats), sel, *floats)


def _fit_size(rgba, size=PSP_MAX_TEX):
    from PIL import Image
    h, w = rgba.shape[:2]
    if max(h, w) <= size:
        return rgba
    k = size / max(h, w)
    from .fit import _resize_straight
    return _resize_straight(rgba, max(1, round(w * k)), max(1, round(h * k)), Image.LANCZOS)


def write_body(template, mesh, name='nt_body'):
    """template: the rig's GMO bytes; mesh: ntmod.mesh.Mesh in the rig's frame (world, as the fit leaves it), weights
    on the rig's bone names, one picture per material slot. -> GMO bytes"""
    ch = Character.load(template)
    names = [b.name for b in ch.bones]
    worlds = [normalised(m) for m in bind_worlds(ch)]
    body = 0
    owner = ch.part_owner(body)
    if owner < 0:
        raise ValueError('the model has no body part')
    co = from_world(mesh.co)                                       # GMO space
    nt = len(mesh.tri)
    lv = mesh.tri.reshape(-1)
    tris = np.arange(nt * 3).reshape(nt, 3)
    uv = mesh.uv.reshape(-1, 2).copy()
    uv[:, 1] = 1.0 - uv[:, 1]                                       # GMO v down
    col = np.ones((nt * 3, 4))
    idx = {n: i for i, n in enumerate(names)}
    vw = []
    for w in mesh.weights:
        d = {idx[b]: x for b, x in w.items() if b in idx and x > 1e-4}
        vw.append(d)
    # range: widened to hold the body (other parts keep their old encoding: only part 0 is read from this model)
    pos_off, pos_scl, uv_off, uv_scl = ch.pos_offset.copy(), ch.pos_scale.copy(), ch.uv_offset.copy(), ch.uv_scale.copy()
    lo, hi = co.min(0), co.max(0)
    if np.any((lo - pos_off) / pos_scl < -1.0) or np.any((hi - pos_off) / pos_scl > 1.0):
        pos_off = (lo + hi) / 2
        pos_scl = np.full(3, float(np.max(hi - lo) / 2 * 1.01) or 1.0)
        _set_8015(ch.mesh_model, 0x180, list(pos_off) + list(pos_scl))
    ulo, uhi = uv.min(0), uv.max(0)
    if np.any((ulo - uv_off) / uv_scl < 0) or np.any((uhi - uv_off) / uv_scl > 2.0):
        uv_off = ulo.copy()
        uv_scl = np.maximum((uhi - ulo) / 2 * 1.0001, 1e-6)
        _set_8015(ch.mesh_model, 0x3, list(uv_off) + list(uv_scl))
    # one new material + texture per slot, cloned from the rig's
    import copy
    mats, texs = ch.mesh_model.find(MATERIAL), ch.mesh_model.find(TEXTURE)
    mat_t = next((m for m in mats if any(l.find(0x8091) for l in m.find(0x0009))), mats[0])
    tex_t = next(t for t in texs if t.first(0x8013) is not None)
    new_m, new_t, slot_map = [], [], {}
    for s, img in enumerate(mesh.images):
        t = copy.deepcopy(tex_t)
        ti = len(texs) + len(new_t)
        t.name = 'file%d' % ti
        rgba = _fit_size(img if img is not None else np.full((8, 8, 4), 255, np.uint8))
        fn = ('%s_%d.tga' % (name, s)).encode('latin1') + b'\0'
        fn += b'\0' * ((-len(fn)) % 4)
        for c in t.children:
            if c.type == 0x8012:
                c.payload = fn
            elif c.type == 0x8013:
                c.payload = gim.wrap_for_gmo(gim.encode(np.ascontiguousarray(rgba)))
        new_t.append(t)
        m = copy.deepcopy(mat_t)
        m.name = ('%s_mat%d' % (name, s))[:27]
        for layer in m.find(0x0009):
            for c in list(layer.children):
                if c.type == 0x8091:
                    c.payload = struct.pack('<I', make_ref(TEXTURE, ti, scope=2))
        slot_map[s] = len(mats) + len(new_m)
        new_m.append(m)
    part_chunks = ch.mesh_model.find(PART)
    bone_chunks = ch.mesh_model.find(BONE)
    encode_part_arrays(name, co, tris, mesh.mat, lv, uv, col, vw, part_chunks[body], bone_chunks[owner], body, names,
                       worlds, pos_off, pos_scl, uv_off, uv_scl, slot_map)
    _insert_after_last(ch.mesh_model, MATERIAL, new_m)
    _insert_after_last(ch.mesh_model, TEXTURE, new_t)
    data = ch.gmo.to_bytes()
    GmoFile.from_bytes(data)
    return data
