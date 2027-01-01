"""What hangs on a fighter's weapons (Tidus's tassel, Squall's chain): p_<code>_<costume>.strands next to the model (runtime/nt_cloth.h, NtStrands).
python3 -m ntmod.strands NT_FOLDER DISC MOD_FOLDER

012 swings each on one stiff bone, turned as its own hand moves; drawn in NT's stance, with another hand, that bone spun about. NT has 5 to 9 bones in
the long ones: the build gives them joints of their own (joints.py) and the runtime hangs them from the hand that is drawn."""
import re
import struct
import sys

import numpy as np

from . import poses

PIECE, LONG, MOST = 0.08, 0.15, 8                                # m: a joint every so much; shorter ones stay one piece; at most so many joints
NAME = re.compile(r'strand\d_\d\d')


def springs(objx):
    from dfx import spring
    return {struct.unpack_from('<h', x)[0] for x in spring.parse(spring.arc_entry(bytes(objx)))['records']}


def chains(names, parents, sprung):
    """[(what holds it, [its bones])]: the bones 012 swings that hang on a weapon's, each with what hangs on it in turn"""
    kids = lambda i: [k for k, p in enumerate(parents) if p == i]
    def on_weapon(i):
        while (i := parents[i]) >= 0:
            if re.fullmatch(r'[lr]_wep\d*', names[i]):
                return True
        return False
    out = []
    for i in sorted(sprung):
        if parents[i] in sprung or not on_weapon(i):
            continue
        c = [i]
        while len(k := kids(c[-1])) == 1:
            c.append(k[0])
        out.append((parents[i], c))
    return out


def tip(P, g):
    """the end of the strand of vertices P that hangs from g"""
    P = np.asarray(P, float) - g
    return g + P[np.argsort(np.linalg.norm(P, axis=1))[-max(1, len(P) // 5):]].mean(0)


def points(P, g):
    """the joints and the end of a long strand -> (n + 1, 3), None: short"""
    t = tip(P, g)
    size = np.linalg.norm(t - g)
    return None if size < LONG else g + np.linspace(0, 1, int(np.clip(round(size / PIECE), 2, MOST)) + 1)[:, None] * (t - g)


def table(count, strands):
    """"NTST", u32 version, bones, strands; per strand: i32 what holds it, i32 its bones; f32 its top and which way its side is, as the holder has them; per bone:
    i32 its number, f32 its length, where it goes from there (as the holder has it), its turn (3 x 3, rows) in the piece's axes: along it, side x along, side"""
    out = b'NTST' + struct.pack('<3I', 1, count, len(strands))
    f = lambda x: np.asarray(x, '<f4').tobytes()
    for holder, bones, J, bind in strands:                       # J: their joints and the end; bind: every bone's rest
        way = np.diff(J, axis=0)
        size = np.linalg.norm(way, axis=1)
        way = way / size[:, None]
        H = bind[holder][:3, :3]
        z = np.cross(way[0], np.eye(3)[np.abs(way[0]).argmin()])
        z /= np.linalg.norm(z)
        out += struct.pack('<2i', holder, len(bones)) + f(H.T @ (J[0] - bind[holder][:3, 3])) + f(H.T @ z)
        for k, b in enumerate(bones):
            if k:                                                # the side goes along with the bend
                v, c = np.cross(way[k - 1], way[k]), way[k - 1] @ way[k]
                K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
                z = z + K @ z + K @ K @ z / (1 + c)
            F = np.stack([way[k], np.cross(z, way[k]), z], 1)
            out += struct.pack('<i', b) + f(size[k]) + f(H.T @ way[k]) + f(F.T @ bind[b][:3, :3])
    return out


def bake(nt, disc, recipe, path, log=print):
    from . import motion, weapons
    from .body import Character
    data = open(path, 'rb').read()
    ch = Character.load(data)
    names, bind = [b.name for b in ch.bones], np.linalg.inv(motion.bind_rest(ch))
    parts, _ = weapons.rig_parts(data, lambda n: re.fullmatch(r'wep\d+', n or ''))
    P = np.concatenate([p for _, p, _ in parts.values()]) if parts else np.zeros((0, 3))
    on = [max(w, key=w.get) if w else '' for _, _, W in parts.values() for w in W]
    out = []
    for holder, c in chains(names, [b.parent for b in ch.bones], springs(disc.read('obj/p_%s.objx' % recipe['mod']['code']))):
        own = [b for b in c if NAME.fullmatch(names[b])] or c     # (the joints begin where 012's bone does, which has nothing left)
        mine = P[np.isin(on, [names[b] for b in own])]
        if not len(mine):
            continue
        J = np.array([bind[b][:3, 3] for b in own])
        last = mine if len(own) == 1 else P[np.isin(on, [names[own[-1]]])]
        end = J[-1] + (J[-1] - J[-2]) if len(own) > 1 and (own != c or not len(last)) else tip(last, J[-1])
        J = np.vstack([J, end])
        if np.linalg.norm(np.diff(J, axis=0), axis=1).min() < 0.01:
            continue
        out.append((holder, own, J, bind))
        log('%s: %s hangs on %s, %d pieces, %.0f cm' % (path.split('/')[-1], names[c[0]], names[holder], len(own), 100 * np.linalg.norm(np.diff(J, axis=0), axis=1).sum()))
    return table(len(ch.bones), out) if out else b''


def write(nt, disc, recipe, folder, jobs=1):
    return poses.write(nt, disc, recipe, folder, bake, '.strands', jobs)


if __name__ == '__main__':
    poses.main(*sys.argv[1:4], write=write)
