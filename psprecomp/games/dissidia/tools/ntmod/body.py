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
    """template: the rig's GMO bytes; mesh: ntmod.mesh.Mesh in world (as the fit leaves it), weights on the rig's bone
    names, one picture per material slot. -> GMO bytes with the body (part 0) replaced"""
    return write_parts(template, {0: mesh}, name, world=True)


def add_part(template, part, mesh, name, world=False):
    """write_parts for one part of a finished model whose other parts stay as they are. Every part is stored in the model's one range of places and of UVs: one that is too small for the
    new part is widened first, with the others stored anew (else Firion's whole body read the wrong places of its pictures)"""
    import charmod_gmo as Gm
    uv = np.asarray(mesh.uv, float).reshape(-1, 2) * [1, -1] + [0, 1]
    ranges = Gm.model_ranges(Gm.Model(template))
    co = from_world(mesh.co) if world else np.asarray(mesh.co, float)
    wide = Gm.widen_ranges(ranges, {'uv': (uv.min(0), uv.max(0), (0.0, 65535 / 32768)), 'pos': (co.min(0), co.max(0), (-1.0, 1.0))})
    out = write_parts(Gm.rerange_model(template, wide), {part: mesh}, name, world)
    if not Gm._same_ranges(wide, Gm.model_ranges(Gm.Model(out))):
        raise ValueError('%s: the model\'s range changed under its other parts' % name)
    return out


def write_parts(template, meshes, name='nt', world=False):
    """{part index: Mesh} written into the template (positions in world, or GMO space with world=False); each mesh's
    material slots become new materials + textures cloned from the template's. -> GMO bytes"""
    import copy
    ch = Character.load(template)
    names = [b.name for b in ch.bones]
    worlds = [normalised(m) for m in bind_worlds(ch)]
    idx = {n: i for i, n in enumerate(names)}
    mats, texs = ch.mesh_model.find(MATERIAL), ch.mesh_model.find(TEXTURE)
    mat_t = next((m for m in mats if any(l.find(0x8091) for l in m.find(0x0009))), mats[0])
    tex_t = next(t for t in texs if t.first(0x8013) is not None)
    new_m, new_t = [], []
    data = []
    for pi, mesh in meshes.items():
        if ch.part_owner(pi) < 0:
            raise ValueError('part %d has no owner bone' % pi)
        co = from_world(mesh.co) if world else np.asarray(mesh.co, float)
        nt = len(mesh.tri)
        uv = mesh.uv.reshape(-1, 2).copy()
        uv[:, 1] = 1.0 - uv[:, 1]                                   # GMO v down
        vw = [{idx[b]: x for b, x in w.items() if b in idx and x > 1e-4} for w in mesh.weights]
        slot_map, mat_of_img = {}, {}
        for s_, img in enumerate(mesh.images):
            if img is not None and id(img) in mat_of_img:      # slots showing the same picture: one material
                slot_map[s_] = mat_of_img[id(img)]
                continue
            # pictures shared between parts (twins) share one texture
            same = next((k for k, (im, _) in enumerate(new_t) if im is img and img is not None), None)
            if same is not None:
                ti = len(texs) + same
            else:
                t = copy.deepcopy(tex_t)
                ti = len(texs) + len(new_t)
                t.name = 'file%d' % ti
                rgba = _fit_size(img if img is not None else np.full((8, 8, 4), 255, np.uint8))
                fn = ('%s_%d_%d.tga' % (name, pi, s_)).encode('latin1') + b'\0'
                fn += b'\0' * ((-len(fn)) % 4)
                for c in t.children:
                    if c.type == 0x8012:
                        c.payload = fn
                    elif c.type == 0x8013:
                        c.payload = gim.wrap_for_gmo(gim.encode(np.ascontiguousarray(rgba)))
                new_t.append((img, t))
            m = copy.deepcopy(mat_t)
            m.name = ('%s_%d_%d' % (name, pi, s_))[:27]
            for layer in m.find(0x0009):
                for c in list(layer.children):
                    if c.type == 0x8091:
                        c.payload = struct.pack('<I', make_ref(TEXTURE, ti, scope=2))
            slot_map[s_] = len(mats) + len(new_m)
            if img is not None:
                mat_of_img[id(img)] = slot_map[s_]
            new_m.append(m)
        data.append((pi, mesh, co, np.arange(nt * 3).reshape(nt, 3), mesh.tri.reshape(-1), uv, np.ones((nt * 3, 4)), vw,
                     slot_map))
    # range: widened to hold the new parts (parts not written keep their old encoding; skins read only theirs)
    pos_off, pos_scl, uv_off, uv_scl = ch.pos_offset.copy(), ch.pos_scale.copy(), ch.uv_offset.copy(), ch.uv_scale.copy()
    allco = np.concatenate([d[2] for d in data]); alluv = np.concatenate([d[5] for d in data])
    lo, hi = allco.min(0), allco.max(0)
    if np.any((lo - pos_off) / pos_scl < -1.0) or np.any((hi - pos_off) / pos_scl > 1.0):
        pos_off = (lo + hi) / 2
        pos_scl = np.full(3, float(np.max(hi - lo) / 2 * 1.01) or 1.0)
        _set_8015(ch.mesh_model, 0x180, list(pos_off) + list(pos_scl))
    ulo, uhi = alluv.min(0), alluv.max(0)
    if np.any((ulo - uv_off) / uv_scl < 0) or np.any((uhi - uv_off) / uv_scl > 2.0):
        uv_off = ulo.copy()
        uv_scl = np.maximum((uhi - ulo) / 2 * 1.0001, 1e-6)
        _set_8015(ch.mesh_model, 0x3, list(uv_off) + list(uv_scl))
    part_chunks = ch.mesh_model.find(PART)
    bone_chunks = ch.mesh_model.find(BONE)
    for pi, mesh, co, tris, lv, uv, col, vw, slot_map in data:
        encode_part_arrays('%s_%d' % (name, pi), co, tris, mesh.mat, lv, uv, col, vw, part_chunks[pi],
                           bone_chunks[ch.part_owner(pi)], pi, names, worlds, pos_off, pos_scl, uv_off, uv_scl, slot_map,
                           slot_names=getattr(mesh, 'slot_names', None), limit=8)
    _insert_after_last(ch.mesh_model, MATERIAL, new_m)
    _insert_after_last(ch.mesh_model, TEXTURE, [t for _, t in new_t])
    out = ch.gmo.to_bytes()
    GmoFile.from_bytes(out)
    return out
