"""NT's summoned creatures in 012's fights (test; docs/nt-models.md).
python3 -m ntmod.creature NT_FOLDER DISC MOD_FOLDER

Golbez: his Shadow Dragon is part of his model since the scenes (summon.py), at size 0. Here it gets a motion for each of his attacks: that of the NT
attack whose limbs come nearest, stretched to 012's length -> p_for200_<c>.summon, drawn only (runtime/nt_poses.h `show`).
Yuna: 012 has aeons of its own, separate models with their own motions and hits. NT's Valefor takes the place of 012's (obj/w_ten111.gmo) on its bones."""
import os
import re
import sys

import numpy as np

from . import poses

HEAD, FAR = 57, 800.0        # NT's bone the dragon's head hangs on in the attacks; farther from it than this (cm) a part of the dragon is away
# 012's Valefor: his model, the size and place of NT's in it, and which of its bones carry which of NT's (with all that hangs on them; the others: `waist`)
VALEFOR = {'obj': 'w_ten111', 'size': 1.11, 'at': (0.0, 1.15, -0.09), 'cut': -0.05,
           'droop': (13, 14, 15, 16), 'by': 25,                   # its mane stands out level in NT's rest; by how much each of its bones hangs lower than the last (degrees)
           'bones': {8: 'neck', 19: 'l_wing2', 22: 'l_wing1', 30: 'l_wing1', 41: 'r_wing2', 44: 'r_wing1', 52: 'r_wing1'}}


def dragon(nt, disc, recipe, path, log=print):
    from . import g2a, motion, scenes
    from .scenes import nt_worlds
    from .summon import Summon
    code, name, spec = recipe['mod']['code'], os.path.basename(path)[:-4], recipe['summon']
    r = poses.retarget(nt, disc, recipe, path)
    ch, state, who = r.ch, {}, re.match(r'character/p_([a-z]+\d+)_', recipe['package']).group(1)
    beast = Summon(nt, recipe, who, spec.get('costumes', {}).get(name[-2:]))
    bones = [r.names[n] for n in beast.names]
    read = lambda q: dict(zip(poses.clip_names(d), (a for _, a in g2a.gapk(d)))) if (d := nt.read(q)) else {}
    own, its = read('character/p_%s/p_%s_mot_00.gapk' % (who, who)), read('character/p_%s/p_%s_item_00_mot_00.gapk' % (who, who))
    ways = {n: poses.places(r, own[n], state)[1] for n in its if n in own and own[n].frames < 300}
    scripts, clips = {}, []
    for script, m in scenes.script_motions(bytes(disc.read('obj/p_%s.objx' % code))).items():
        scripts.setdefault(m, []).append(script)
    for number, m in enumerate(ch.motions):
        n, name12 = int(m.frame_end) + 1, m.name.strip('_')
        if number not in scripts or m.frame_start or n < 20 or not '600' <= name12[:3] < '750':
            continue
        W = poses.limbs(r, motion.poses(ch, m, np.arange(n, dtype=float)))
        _, off, want = min(((*poses.warp(W, at), k) for k, at in ways.items() if k[0] == name12[0]), key=lambda x: x[1])
        c = its[want]
        W = nt_worlds(beast.sk, c, c.frames)                      # as seen from its head, which hangs on a bone of his (own[want] has as many frames)
        gone = np.linalg.norm(W[:, beast.kept][..., :3, 3], axis=-1) > FAR
        M = (W @ beast.inv)[:, beast.kept]
        for f, i in zip(*np.nonzero(gone)):                      # a part NT has away for now: nothing, at the next bone that is there
            q = beast.sk.bones[beast.kept[i]].parent
            while q >= 0 and np.linalg.norm(W[f, q, :3, 3]) > FAR:
                q = beast.sk.bones[q].parent
            M[f, i, :3, 3] = W[f, q, :3, 3] if q >= 0 else 0
        M = nt_worlds(r.sk, own[want], c.frames)[:, r.idx['bone_%d' % HEAD]][:, None] @ M
        M[..., :3, 3] *= r.k
        at = np.round(np.linspace(0, c.frames - 1, n)).astype(int)
        M, gone = M[at], gone[at]                   # (evenly: the moves differ too much to go limb by limb)
        turns = np.stack([poses.turns(M[:, i]) for i in range(len(bones))], 1) * ~gone[..., None]
        clips.append((scripts[number], 1, np.concatenate([turns, M[..., :3, 3]], -1)))
        log('%s: 012 %s (%d frames): the dragon of NT %s, limbs %.0f cm apart' % (name, name12, n, want, 100 * off))
    return poses.table(len(ch.bones), [b.parent for b in ch.bones], bones, clips)


def aeon(nt, disc, recipe, spec, folder, log=print):
    """NT's creature on the bones of 012's object -> its model's bytes; its pictures go into `folder`"""
    from .body import Character, write_parts
    from .build import _weapon_pics
    from .mesh import Mesh
    from .summon import write_pictures
    model, pics, _, col = _weapon_pics(nt, recipe['summon']['path'], recipe)
    for p in pics:
        p[..., 3] = np.where(p[..., 3] >= 128, 255, 0)
    B, number = model.skeleton.bones, {}
    for i, b in enumerate(B):
        number[i] = spec['bones'].get(int(b.name[5:]), number.get(b.parent, 'waist'))
    old = bytes(disc.read('obj/%s.gmo' % spec['obj']))
    ch = Character.load(old)
    parts, bent, a = [], {}, np.radians(spec['by'])
    turn = np.array([[1, 0, 0, 0], [0, np.cos(a), np.sin(a), 0], [0, -np.sin(a), np.cos(a), 0], [0, 0, 0, 1.0]])
    for i, b in enumerate(B):
        bent[i] = bent.get(b.parent, np.eye(4))
        if int(b.name[5:]) in spec['droop']:
            o = np.eye(4)
            o[:3, 3] = b.matrix()[:3, 3]
            bent[i] = bent[i] @ o @ turn @ np.linalg.inv(o)
    bent = np.stack([bent[i] for i in range(len(B))])
    for sub in (s for s in model.submeshes if s.lod == 0 and len(s.triangles)):
        co = np.einsum('nk,nkij,nj->ni', sub.weights / sub.weights.sum(1, keepdims=True), bent[sub.joints][:, :, :3], np.c_[sub.positions, np.ones(len(sub.positions))]) / 100.0
        tri = sub.triangles[co[sub.triangles][..., 1].max(1) > spec['cut']]            # 012's stands in the portal up to the hips
        if not len(tri):
            continue
        uv = sub.uvs[tri].astype(np.float64).copy()
        uv[..., 1] = 1.0 - uv[..., 1]
        weights = []
        for js, ws in zip(sub.joints, sub.weights):
            w = {}
            for j, x in zip(js, ws):
                if x > 0:
                    w[number[int(j)]] = w.get(number[int(j)], 0.0) + float(x)
            weights.append(w)
        parts.append(Mesh(co * spec['size'] + spec['at'], tri, uv, np.full(len(tri), col[id(sub)]), weights, None, list(pics), [True] * len(pics)))
    at = np.cumsum([0] + [len(m.co) for m in parts])
    one = Mesh(np.concatenate([m.co for m in parts]), np.concatenate([m.tri + a for m, a in zip(parts, at)]), np.concatenate([m.uv for m in parts]),
               np.concatenate([m.mat for m in parts]), sum((m.weights for m in parts), []), None, list(pics), [True] * len(pics))
    out = write_parts(ch.gmo.to_bytes(), {0: one}, spec['obj'])
    write_pictures(out, 0, pics, folder)
    log('%s: %d triangles, %.1f MB' % (spec['obj'], len(one.tri), len(out) / 1e6))
    return out


def main(nt_dir, disc_dir, folder):
    import charmod
    from . import build
    recipe = next(r for r in build.RECIPES.values() if r['mod']['folder'] == os.path.basename(os.path.normpath(folder)))
    if recipe['mod']['code'] == 'ten110':
        out = aeon(build.NTArchive(nt_dir), charmod.Disc(disc_dir), recipe, VALEFOR, os.path.join(folder, 'install', 'textures'))
        path = os.path.join(folder, 'install', 'obj', VALEFOR['obj'] + '.gmo')
        with open(path, 'wb') as f:
            f.write(out)
    else:
        poses.main(nt_dir, disc_dir, folder, bake=dragon, kind='.summon')


if __name__ == '__main__':
    main(*sys.argv[1:4])
