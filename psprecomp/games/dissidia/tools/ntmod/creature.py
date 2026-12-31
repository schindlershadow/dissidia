"""NT's summoned creatures in 012's fights (test; docs/nt-models.md).
python3 -m ntmod.creature NT_FOLDER DISC MOD_FOLDER

Golbez: his Shadow Dragon is part of his model since the scenes (summon.py), at size 0. Here it gets a motion for each of his attacks (STRIKES) at
NT's own pace, its strike on 012's hit -> p_for200_<c>.summon, drawn only (runtime/nt_poses.h `show`).
Yuna: 012 has aeons of its own, separate models with their own motions and hits. NT's Valefor takes the place of 012's (obj/w_ten111.gmo) on its bones."""
import os
import re
import sys

import numpy as np

from . import poses

HEAD = 57                    # NT's bone of Golbez the dragon hangs on in the attacks
BODY = [*range(11, 2, -1), *range(12, 53)]                        # the dragon's bones from the snout to the tip of the tail; its legs hang on bone 3
SLIDE, TAPER = 12, 60.0      # ticks (1/60 s) it takes to come out or to go; how far behind the end it comes out of it has its full size (cm)
# Golbez's attacks in 012 -> NT's clips, one after the other, and which of their frames (60 a second, as 012's ticks) goes with which tick. The dragon comes out
# from the first tick on and is gone at the last; its strike falls on 012's hit. None for 621C (10023), the end of a missed attack.
STRIKES = {
    '600A': (('850A',), ((6, 8), (20, 20), (84, 82))),                # the shot at 20: forward past him, then coiled before his hand
    '601B': (('860B',), ((6, 5), (12, 13), (34, 20))),                # 12: straight ahead
    '601C': (('701B',), ((8, 30), (28, 47), (52, 54))),               # 28: the same, round before his hands first
    '602A': (('621A',), ((6, 6), (14, 16), (74, 76))),                # 14: up from behind him past his side, then a ring before him
    '620A': (('651A',), ((6, 10), (18, 21), (84, 84))),               # 18: over his shoulder to the front, then round above him
    '621A': (('701B',), ((6, 4), (60, 48), (84, 54))),                # 60: circles before his hands, then straight ahead
    '621B': (('601A',), ((6, 48), (38, 78), (56, 94))),               # 38: from over his shoulder across the front
    '630A': (('611A',), ((6, 8), (18, 24), (94, 99))),                # 18: up beside him, with his arm; then down over the front
    '640A': (('641A',), ((6, 9), (32, 32), (94, 96))),
    '700A': (('711A',), ((6, 4), (40, 58), (52, 71), (64, 72))),      # 50: down into the ground before him
    '701A': (('701A', '701B'), ((34, 20), (58, 40), (129, 200), (176, 247), (200, 254))),     # reared up while he gathers, then straight ahead
    '702B': (('850A',), ((6, 10), (16, 20), (66, 72), (84, 84))),
    '702C': (('850A',), ((14, 10), (26, 20), (88, 72), (106, 84))),
    '703A': (('731A',), ((6, 2), (158, 154))),                        # 10: round him, all the time he casts
    # his EX Burst
    '803A': (('731A',), ((30, 26), (274, 270))),                      # round him; 30: not across the camera at the cut to him
    '804A': (('731A',), ((30, 26), (524, 520))),
}
# 012's Valefor: his model, the size and place of NT's in it, and which of its bones carry which of NT's (with all that hangs on them; the others: `waist`)
VALEFOR = {'obj': 'w_ten111', 'size': 1.11, 'at': (0.0, 1.15, -0.09), 'cut': -0.05,
           'droop': (13, 14, 15, 16), 'by': 25,                   # its mane stands out level in NT's rest; by how much each of its bones hangs lower than the last (degrees)
           'bones': {8: 'neck', 19: 'l_wing2', 22: 'l_wing1', 30: 'l_wing1', 41: 'r_wing2', 44: 'r_wing1', 52: 'r_wing1'}}


def drawn(chain, rest, tick, start, end):
    """The body (bones from the snout to the tail: turns + places seen from the fighter's own place, cm) at one tick -> the same, how much of each bone is there (0 to 1).
    NT brings the dragon in and takes it away by pulling its body out to kilometres or pushing it together, and hides that. Here the body keeps its length on the way
    it lies: it comes out of the end of its tail and goes into the place of its snout."""
    way = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(chain[:, 4:], axis=0), axis=1))])
    soft = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1))
    at = rest * np.clip(way[-1] / rest[-1], 0.85, 1.15)
    ends = min(way[-1], at[-1])
    ahead = at[-1] * soft((tick - end + SLIDE) / SLIDE)
    back = max(at[-1] * soft(1 - (tick - start) / SLIDE), at[-1] - ends)                   # (what is still in there)
    size = np.ones(len(at))
    if back > 1e-3:
        size = np.minimum(size, soft((ends - at - back) / min(TAPER, back)))
    if ahead > 1e-3:
        size = np.minimum(size, soft((at - ahead) / min(TAPER, ahead)))
    at = np.clip(at + back - ahead, 0, ends)
    way = way + 1e-6 * np.arange(len(way))
    return poses.between(chain[:, None], np.interp(at, way, np.arange(len(way))))[:, 0], size


def faults(body):
    """what is wrong with the motion of a body (frames, bones from the snout to the tail, turn + place in m; a turn as long as the bone is big)"""
    size = np.linalg.norm(body[..., :4], axis=-1)
    there, out = size > 0.02, []
    if there[0].any() or there[-1].any():
        out.append('there in the first or last frame')
    step = np.linalg.norm(np.diff(body[..., 4:], axis=1), axis=-1)
    if (np.diff(np.pad(there, ((0, 0), (1, 1))).astype(int), axis=1) > 0).sum(1).max() > 1:
        out.append('in pieces')
    if (step * (there[:, 1:] & there[:, :-1])).max(initial=0) > 1.1:
        out.append('torn: %.1f m from bone to bone' % step.max())
    move = np.linalg.norm(np.diff(body[..., 4:], axis=0), axis=-1) * (there[1:] & there[:-1])
    if move.max(initial=0) > 9.0:                                        # (NT's fastest strike: 8 m in 1/30 s)
        out.append('jumps %.1f m in a frame' % move.max())
    return out


def dragon(nt, disc, recipe, path, log=print):
    from scipy.spatial.transform import Rotation
    from . import g2a, motion, scenes
    from .scenes import nt_worlds
    from .summon import Summon
    code, name, spec = recipe['mod']['code'], os.path.basename(path)[:-4], recipe['summon']
    r = poses.retarget(nt, disc, recipe, path)
    ch, who = r.ch, re.match(r'character/p_([a-z]+\d+)_', recipe['package']).group(1)
    beast = Summon(nt, recipe, who, spec.get('costumes', {}).get(name[-2:]))
    read = lambda q: dict(zip(poses.clip_names(d), (a for _, a in g2a.gapk(d)))) if (d := nt.read(q)) else {}
    own, its = read('character/p_%s/p_%s_mot_00.gapk' % (who, who)), read('character/p_%s/p_%s_item_00_mot_00.gapk' % (who, who))
    bind = np.stack([b.matrix() for b in beast.sk.bones])
    rest = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(bind[BODY][:, :3, 3], axis=0), axis=1))])
    scripts, clips = {}, []
    for script, m in scenes.script_motions(bytes(disc.read('obj/p_%s.objx' % code))).items():
        scripts.setdefault(m, []).append(script)
    for number, m in enumerate(ch.motions):
        n, (names, keys) = int(m.frame_end) + 1, STRIKES.get(m.name.strip('_'), ((), ()))
        if number not in scripts or m.frame_start or not names:
            continue
        W, his = (np.concatenate(x) for x in zip(*((nt_worlds(r.sk, own[q], own[q].frames)[:, [r.idx['bone_%d' % HEAD]]] @ nt_worlds(beast.sk, its[q], its[q].frames) @ beast.inv,
                                                    nt_worlds(r.sk, own[q], own[q].frames)[:, r.hips, :3, 3]) for q in names)))
        ticks = np.arange(n) * 2.0
        at = np.interp(ticks, *zip(*keys))
        hips, theirs = motion.poses(ch, m, np.arange(n, dtype=float))[:, r.names['hip'], :3, 3] / r.k, his[int(at.min()):int(at.max()) + 1]
        shift = hips.mean(0) - theirs.mean(0)                            # (NT's clips in the air have the hips at 0)
        if np.ptp(hips, axis=0).max() * r.k > 5:                         # in his EX Burst he flies metres up: it goes with him
            shift = hips - his[np.round(at).astype(int)]
        M = np.zeros((len(W), len(beast.kept) + len(BODY), 7))
        for i, b in enumerate([*beast.kept, *BODY]):
            M[:, i] = np.c_[poses.turns(W[:, b]), (W[:, b] @ np.r_[bind[b, :3, 3], 1])[:, :3]]     # a bone's own place, not its matrix's
        M = poses.between(M, at)
        M[..., 4:] += np.broadcast_to(shift, (n, 3))[:, None]
        out = np.zeros((n, len(beast.kept), 7))
        for f, t in enumerate(ticks):
            body, size = drawn(M[f, len(beast.kept):], rest, min(max(t, keys[0][0]), keys[-1][0]), keys[0][0], keys[-1][0])
            neck = BODY.index(3)
            was, now = (Rotation.from_quat(x[neck, :4]) for x in (M[f, len(beast.kept):], body))
            for i, b in enumerate(beast.kept):
                if b in BODY:
                    out[f, i], s = body[BODY.index(b)], size[BODY.index(b)]
                else:                                                    # a leg goes with the bone it hangs on
                    turn, s = now * was.inv(), size[neck]
                    out[f, i, :4] = (turn * Rotation.from_quat(M[f, i, :4])).as_quat()
                    out[f, i, 4:] = body[neck, 4:] + s * turn.apply(M[f, i, 4:] - M[f, len(beast.kept) + neck, 4:])
                out[f, i, :4] *= s
        out[..., 4:] *= r.k
        if wrong := faults(out[:, [beast.kept.index(b) for b in BODY if b in beast.kept]]):
            raise ValueError('%s: the dragon is %s' % (m.name.strip('_'), ', '.join(wrong)))
        clips.append((scripts[number], 1, out))
        log('%s: 012 %s (%d frames): the dragon of NT %s' % (name, m.name.strip('_'), n, ' + '.join(names)))
    first = sorted(range(len(beast.kept)), key=lambda i: beast.kept[i] != BODY[0])                         # (cut short, it goes into the first bone's place: the snout)
    return poses.table(len(ch.bones), [b.parent for b in ch.bones], [r.names[beast.names[i]] for i in first], [(a, b, q[:, first]) for a, b, q in clips],
                       pivots=bind[[beast.kept[i] for i in first], :3, 3] * r.k)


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


def write(nt, disc, recipe, folder):
    if recipe['mod']['code'] == 'ten110':
        out = aeon(nt, disc, recipe, VALEFOR, os.path.join(folder, 'install', 'textures'))
        path = os.path.join(folder, 'install', 'obj', VALEFOR['obj'] + '.gmo')
        with open(path, 'wb') as f:
            f.write(out)
        return [os.path.basename(path)]
    return poses.write(nt, disc, recipe, folder, dragon, '.summon') if recipe['mod']['code'] == 'for200' else []


if __name__ == '__main__':
    poses.main(*sys.argv[1:4], write=write)
