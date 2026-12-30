"""NT's summons (Alexander, Bahamut, Ifrit, Leviathan, Odin, Ramuh, Shiva) for 012's battles: they come into the stage when 012's summon of that name is called.
python3 -m ntmod.summoned NT_FOLDER OUT_FOLDER [CODE ..]     # OUT_FOLDER = <mods>/nt-summons

One mod folder for all fighters: mod.json, install/nt_summons/<code>.creature (runtime/nt_creature.h reads it) and install/textures/<texture id>.png, its
pictures at full size. Drawn only (docs/nt-models.md "Summons called in a fight"). 012 has no Shinryu stone, so NT's Shinryu is not here."""
import json
import os
import struct
import sys

import numpy as np

VERSION = 1
FOLDER = 'nt-summons'
RATE = 30                                    # poses a second in the file
SMALL, LARGE = 256, 2048                     # the picture in the file and the one that replaces it, at most
BLEND = 0.25                                 # seconds from one motion into the next
MAX_TRIANGLES = 21000                        # in one draw
# size: NT's centimetres -> 012's metres. at: how far in front of the camera's fighters it stands and how high over the ground (m). show: NT's motions one after
# the other: (name, from, to in seconds, speed). rise: seconds in which it comes up from the ground (NT's own motion has none)
SUMMONS = {
    'bah': {'name': 'Bahamut', 'size': 0.0036, 'up': 0.5, 'show': [('600A', 0, 9, 1), ('600C', 0, 9, 1), ('600D', 0, 9, 1)]},
}


def anim_worlds(sk, clip, at):
    """the skeleton's matrices at the frames `at` (n, bones, 4, 4)"""
    from . import g1m, g2a
    out = np.zeros((len(at), len(sk.bones), 4, 4))
    for i, b in enumerate(sk.bones):
        ch = clip.bones.get(int(b.name[5:]), {})
        M = np.tile(np.eye(4), (len(at), 1, 1))
        value = lambda kind: [clip._value(*ch[kind], f) for f in at]
        M[:, :3, :3] = [g1m.qmat(g2a._axis_angle_quat(v)) for v in value('rot')] if 'rot' in ch else g1m.qmat(b.rot)
        M[:, :3, 3] = value('pos') if 'pos' in ch else b.pos
        if 'scale' in ch and np.abs(np.array(value('scale')) - 1).max() > 0.01:
            raise ValueError('%s: %s changes its size' % (clip, b.name))
        out[:, i] = M if b.parent < 0 else out[:, b.parent] @ M
    return out


def quats(M):
    from .scenes import quats as q
    return q(M)


def mix(a, b, t):
    """poses (.., 7) t of the way from a to b"""
    b = b.copy()
    b[..., :4] *= np.where((a[..., :4] * b[..., :4]).sum(-1, keepdims=True) < 0, -1, 1)
    out = a + (b - a) * t
    out[..., :4] /= np.linalg.norm(out[..., :4], axis=-1, keepdims=True)
    return out


def motion(sk, clips, show, inv, used):
    """the motions of `show` in one: (frames, bones, 7), quaternion xyzw and place, from the place at rest"""
    out = None
    for name, start, end, speed in show:
        c = clips[name]
        end = min(end, (c.frames - 1) / c.rate)
        at = np.arange(start, end + 1e-6, speed / RATE) * c.rate
        M = (anim_worlds(sk, c, at) @ inv)[:, used]
        q = np.concatenate([np.stack([quats(M[:, i, :3, :3]) for i in range(len(used))], 1), M[..., :3, 3]], -1)
        if out is not None:
            n = min(round(BLEND * RATE), len(q))
            t = (np.arange(1, n + 1) / (n + 1))[:, None, None]
            q[:n] = mix(np.broadcast_to(out[-1], q[:n].shape), q[:n], t)
        out = q if out is None else np.concatenate([out, q])
    for f in range(1, len(out)):             # the short way round between two poses
        out[f, :, :4] *= np.where((out[f - 1, :, :4] * out[f, :, :4]).sum(-1, keepdims=True) < 0, -1, 1)
    return out


def batches(joints, weights, limit=8):
    """triangles' bones -> [(bones, triangles)]: draws of at most `limit` bones (the PSP's)"""
    sets = {}
    for t in range(len(joints)):
        sets.setdefault(frozenset(joints[t][weights[t] > 0].tolist()), []).append(t)
    out = []
    for s, ts in sorted(sets.items(), key=lambda x: -len(x[0])):
        fit = [b for b in out if len(b[0] | s) <= limit and len(b[1]) + len(ts) <= MAX_TRIANGLES]
        if fit:
            b = min(fit, key=lambda b: len(b[0] | s) - len(b[0]))
            b[0] = b[0] | s
            b[1] += ts
        else:
            while len(ts) > MAX_TRIANGLES:
                out.append([s, ts[:MAX_TRIANGLES]])
                ts = ts[MAX_TRIANGLES:]
            out.append([s, list(ts)])
    return [(sorted(b), t) for b, t in out]


def limit_weights(joints, weights, keep=4):
    """(n, k) joints and weights -> the `keep` strongest that a triangle's three corners can share a draw with, in 1/128, their sum 128"""
    o = np.argsort(-weights, 1, kind='stable')[:, :keep]
    j, w = np.take_along_axis(joints, o, 1).astype(int), np.take_along_axis(weights, o, 1).astype(float)
    w = np.where(w < 0.01, 0, w)
    w = np.round(w / np.maximum(w.sum(1, keepdims=True), 1e-9) * 128)
    w[:, 0] += 128 - w.sum(1)
    return j, w.astype(int)


def creature(nt, code, folder, spec, log=print):
    """-> the .creature file's bytes; its pictures go into `folder`"""
    from PIL import Image
    import charmod_gim as gim
    import texpack_id
    from . import g2a, poses
    from .build import _weapon_pics, save_png
    model, pics, _, col = _weapon_pics(nt, 'character/b_%s_00/b_%s_00.gmpk' % (code, code), {'ao': 0.8, 'metal': 0.6, 'relief': 0.6})
    data = nt.read('character/b_%s/b_%s_mot_00.gapk' % (code, code))
    clips = dict(zip(poses.clip_names(data), (a for _, a in g2a.gapk(data))))
    sk = model.skeleton
    inv = np.linalg.inv(np.stack([b.matrix() for b in sk.bones]))
    subs = [s for s in model.submeshes if s.lod == 0 and len(s.triangles)]
    skins = [limit_weights(s.joints, s.weights) for s in subs]
    used = sorted({int(b) for j, w in skins for b in np.unique(j[w > 0])})
    place = np.zeros(len(sk.bones), int)
    place[used] = np.arange(len(used))
    P = np.concatenate([s.positions for s in subs])
    mid, half = (P.max(0) + P.min(0)) / 2, float((P.max(0) - P.min(0)).max() / 2 * 1.001)
    UV = np.concatenate([s.uvs[s.triangles].reshape(-1, 2) for s in subs]).astype(float)
    uv0, uv1 = UV.min(0), np.maximum(UV.max(0) - UV.min(0), 1e-6)
    draws, blob = [], bytearray()

    def put(b):
        blob.extend(bytes(-len(blob) % 16))
        blob.extend(b)
        return len(blob) - len(b)

    for tex in range(len(pics)):
        some = [(s, k) for s, k in zip(subs, skins) if col[id(s)] == tex]
        base = np.cumsum([0] + [len(s.positions) for s, _ in some])
        tri = np.concatenate([s.triangles + b for (s, _), b in zip(some, base)])
        pos, nrm, uv = (np.concatenate([np.asarray(getattr(s, a), float)[:, :n] for s, _ in some]) for a, n in (('positions', 3), ('normals', 3), ('uvs', 2)))
        J, W = (np.concatenate([k[i] for _, k in some]) for i in (0, 1))
        J = place[J]
        for bones, ts in batches(J[tri].reshape(len(tri), -1), W[tri].reshape(len(tri), -1)):
            v = tri[ts].reshape(-1)
            slot = np.zeros(len(used), int)
            slot[bones] = np.arange(len(bones))
            n = len(bones)
            w = np.zeros((len(v), n), np.uint8)
            for k in range(W.shape[1]):
                on = W[v, k] > 0
                w[np.nonzero(on)[0], slot[J[v, k][on]]] += W[v, k][on].astype(np.uint8)      # (128 fits)
            row = np.dtype({'names': ['w', 'uv', 'n', 'p'], 'formats': [('u1', n), ('<u2', 2), ('i1', 3), ('<i2', 3)],
                            'offsets': [0, (n + 1) // 2 * 2, (n + 1) // 2 * 2 + 4, (n + 1) // 2 * 2 + 8], 'itemsize': (n + 1) // 2 * 2 + 14})
            out = np.zeros(len(v), row)
            out['w'] = w
            out['uv'] = np.round((uv[v] - uv0) / uv1 * 32768)
            out['n'] = np.round(nrm[v] / np.maximum(np.linalg.norm(nrm[v], axis=1, keepdims=True), 1e-9) * 127)
            out['p'] = np.round((pos[v] - mid) / half * 32767)
            vt = 2 | 1 << 5 | 2 << 7 | 1 << 9 | (n - 1) << 14                                # uv 16 bits, normal 8, place 16, weights 8
            draws.append(struct.pack('<2H8H3I', tex, n, *(bones + [0] * (8 - n)), vt, len(v), put(out.tobytes())))
    textures = []
    for p in pics:
        p[..., 3] = np.where(p[..., 3] >= 128, 255, 0)
        fit = lambda size: np.array(Image.fromarray(p).resize([max(8, round(x * min(1, size / max(p.shape[:2])))) for x in p.shape[1::-1]], Image.LANCZOS))
        small = fit(SMALL)
        h, w = small.shape[:2]
        idx, pal = gim._quantize(small)
        texels, clut = np.asarray(idx, np.uint8).tobytes(), np.zeros((256, 4), np.uint8)
        clut[:len(pal), :np.asarray(pal).shape[1]] = pal
        if np.asarray(pal).shape[1] == 3:
            clut[:, 3] = 255
        textures.append(struct.pack('<4I', w, h, put(texels), put(clut.tobytes())))
        save_png(fit(LARGE), os.path.join(folder, '%016x.png' % texpack_id.make_id(texels, 5, w, h, clut.tobytes())))
    move = motion(sk, clips, spec['show'], inv, used)
    k = spec['size']
    move[..., 4:] *= k
    head = b'NTCR' + struct.pack('<7I', VERSION, 0, len(used), len(draws), len(textures), len(move), RATE)
    head += struct.pack('<10f', half * k, *(mid * k), *uv0, *uv1, spec['up'], spec.get('rise', 0))
    head += b''.join(draws) + b''.join(textures) + move.astype('<f4').tobytes()
    head += bytes(-len(head) % 16)
    head = head[:8] + struct.pack('<I', len(head)) + head[12:]
    log('%s: %d triangles in %d draws, %d bones, %.1f s, %.1f MB' % (spec['name'], sum(len(s.triangles) for s in subs), len(draws), len(used), len(move) / RATE,
                                                                   (len(head) + len(blob)) / 1e6))
    return head + bytes(blob)


def write(nt, out, codes=None, log=print):
    from .build import pngs_done
    folder, textures = (os.path.join(out, 'install', d) for d in ('nt_summons', 'textures'))
    for d in (folder, textures):
        os.makedirs(d, exist_ok=True)
    for code in codes or SUMMONS:
        data = creature(nt, code, textures, SUMMONS[code], log)
        with open(os.path.join(folder, code + '.creature'), 'wb') as f:
            f.write(data)
    pngs_done()
    with open(os.path.join(out, 'mod.json'), 'w') as f:
        json.dump({'name': FOLDER, 'display': 'Dissidia NT summons', 'enabled': True, 'source': 'Dissidia NT install',
                   'about': 'NT\'s summons come into the stage when 012\'s summon of that name is called. Built from your own copy. For your own use only: do not share this folder.'}, f, indent=1)


if __name__ == '__main__':
    from ntmod.archive import NTArchive
    write(NTArchive(sys.argv[1]), sys.argv[2], sys.argv[3:])
