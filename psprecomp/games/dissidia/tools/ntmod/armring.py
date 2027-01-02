"""The thirteen royal arms that turn round Noctis in EX Mode and in Armiger: a part of his model on a pivot bone and one bone an arm, moved by roster.cpp
(`armiger=`, `exarms=`; docs/roster.md "EX Mode per character", docs/nt-moves.md "EX Mode look"). On the draw bone 012's own fighter shows in EX Mode only."""
import copy
import os
import struct

import numpy as np

DRAW, PIVOT, RADIUS, HEIGHT, SIZE = 'wep17', 'armring', 1.05, .95, .8         # m; HEIGHT: roster.cpp's ring centre at rest
ICE, GLOW = np.array((.56, .80, 1.)), (.85, .88, .92, 1.)                     # GLOW: the light of its own a material has
LIGHTS = (.55, .75, .95, 1.25)                                                # a side of the crystal has one of these


def tokens(body, arms=13):
    """the roster tokens of a model without the ring yet"""
    from .body import Character
    names = [b.name for b in Character.load(body).bones]
    return ['armiger=%d,%d,%d,%d,-1' % ((len(names),) * 3 + (names.index(DRAW),)), 'exarms=%d,%d' % (len(names) + 1, arms),
            'armtrail=9998,4,12,%d:%d:0:%d' % (len(names) + 1, arms, names.index(DRAW))]      # (trails for ringstrike=: the record is move_lights.ARM_TRAIL)


def add(body, shapes, crystal):
    """body: a finished model, shapes: [(points m, triangles)] standing along y round 0, crystal: their picture (h, w, 3) 0..1 -> the model with the ring"""
    from dfx.chunks import BONE, MATERIAL, Chunk
    from .body import Character, add_part
    from .burst import facets
    from .mesh import Mesh
    ch = Character.load(body)
    at, n = next(i for i, b in enumerate(ch.bones) if b.name == DRAW), len(ch.bones)
    names = [PIVOT] + ['%s_%02d' % (PIVOT, i) for i in range(len(shapes))]
    if n + len(names) > 128:
        raise ValueError('%d bones: more than 128' % (n + len(names)))
    turn = 2 * np.pi * np.arange(len(shapes)) / len(shapes)
    rest = np.concatenate([[(0, HEIGHT, 0)], np.c_[RADIUS * np.sin(turn), np.full(len(shapes), HEIGHT), RADIUS * np.cos(turn)]])
    like = ch.mesh_model.find(BONE)[at]
    for model in {id(m): m for m in (ch.mesh_model, ch.anim_model)}.values():
        new = []
        for name, p in zip(names, rest):
            bone = copy.deepcopy(like)
            bone.name = name
            bone.children = [Chunk(0x8048, payload=struct.pack('<3f', *p)), Chunk(0x804D, payload=struct.pack('<3f', 1, 1, 1))]
            new.append(bone)
        kids = model.children
        end = max(i for i, x in enumerate(kids) if x.type == BONE) + 1
        kids[end:end] = new
    # places are 16-bit in the model's own range: every arm goes in at its middle, smaller, and its bone's rest place takes that back
    half = np.abs(np.concatenate([P for P, _ in shapes])).max(0)
    s = .98 * (ch.pos_scale / half).min()
    co, tri, uv, mat, weights = [], [], [], [], []
    for name, (P, T) in zip(names[1:], shapes):
        light, w = facets(P, T)
        w = w - w.reshape(-1, 2).min(0)
        w = w * min(1., 1.9 / w.max())                                       # (a place in a picture is 0..2)
        w[..., 1] = 1 - w[..., 1]
        tri.append(T + sum(map(len, co)))
        co.append(P * s + ch.pos_offset), uv.append(w), weights.extend([{name: 1.}] * len(P))
        mat.append(np.abs(light[:, None] / light.max() * LIGHTS[-1] - LIGHTS).argmin(1))
    grain = crystal.mean(-1, keepdims=True) / crystal.mean()                 # (effects add their light, a model's part does not: so pale, with NT's grain)
    pics = [np.dstack([np.clip((ICE * k * (.55 + .45 * grain) + (1 - ICE) * np.clip(k * grain - .9, 0, 1)) * 255, 0, 255), np.full(crystal.shape[:2], 255.)]).astype(np.uint8) for k in LIGHTS]
    one = Mesh(np.concatenate(co), np.concatenate(tri), np.concatenate(uv), np.concatenate(mat), weights, None, pics, [True] * len(pics))
    ch = Character.load(add_part(ch.gmo.to_bytes(), ch.bones[at].draw_part, one, PIVOT))
    off = np.diag([SIZE / s] * 3 + [1.])
    off[3, :3] = -ch.pos_offset * SIZE / s
    for m in ch.mesh_model.find(MATERIAL):
        if m.name.startswith(PIVOT):
            for c in m.children:
                if c.type == 0x8085:
                    c.payload = struct.pack('<4f', *GLOW)
    for c in ch.mesh_model.find(BONE)[at].children:
        if c.type == 0x8045:
            count, = struct.unpack_from('<I', c.payload)
            c.payload = struct.pack('<I', count) + off.astype('<f4').tobytes() * count
    return ch.gmo.to_bytes()


def put(path, data):
    """(sets of mods share files by hard links)"""
    if os.path.exists(path):
        os.remove(path)
    open(path, 'wb').write(data)


def write(nt, f, built):
    """the ring in every outfit of a built package and its tokens in roster.txt (only the finished model has all its bones: the fingers come with the build)"""
    from . import build
    from .burst import royal_arms
    crystal, shapes = royal_arms(nt, f['nt'])
    said = set()
    for x in ('1p', '2p', '3p', '4p'):
        path = os.path.join(built, 'install', 'obj', 'p_%s_%s.gmo' % (f['code'], x))
        if os.path.exists(path):
            body = open(path, 'rb').read()
            said.add(' '.join(tokens(body, len(shapes))))
            put(path, add(body, shapes, crystal))
    build.write_faces(os.path.join(built, 'install', 'obj'))    # the new part changes the scale of all UVs, and .face knows the mouths by their bytes
    if len(said) != 1:
        raise ValueError('the outfits differ in their bones: %s' % said)
    said, = said
    path = os.path.join(built, 'install', 'roster.txt')
    lines = open(path).read().splitlines()
    at, = [i for i, x in enumerate(lines) if f['code'] in x.split()[:2]]
    lines[at] += ' ' + said
    put(path, ('\n'.join(lines) + '\n').encode())
