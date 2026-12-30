"""The white glow 012 draws over each of Kuja's orbs, as a rim: it hid NT's fire and ice orbs. A texture-pack picture in its place, the game's own data stays.
The same picture is in the Holy balls he throws.   recipe['glow']: the ball's radius in the picture (its quarter is 64 texels wide)"""
import os
import numpy as np


def rim(a, ball):
    """the glow's quarter `a` (h, w, 4; its middle at the lower right corner) with `ball` texels of its middle cleared, at twice the size"""
    from PIL import Image
    h = a.shape[0]
    big = np.asarray(Image.fromarray(a[:, :h]).resize((2 * h, 2 * h), Image.BICUBIC)).astype(float)
    y, x = np.mgrid[:2 * h, :2 * h]
    r = np.hypot(x - 2 * h + 1, y - 2 * h + 1) / 2 / ball
    keep = np.where(r < 1, 0.06 + 0.5 * np.clip(r, 0, 1) ** 8, 0.56)
    big[..., :3] *= keep[..., None]
    out = np.zeros((2 * h, 2 * a.shape[1], 4), np.uint8)
    out[..., 3] = 255
    out[:, :2 * h] = big.round().clip(0, 255)
    return out


def write(nt, disc, recipe, folder):
    """-> the picture's name in the mod's textures, [] for all but Kuja"""
    if not recipe.get('glow'):
        return []
    import charmod_objx
    import texpack_id
    from dfx import fep
    from PIL import Image
    pack = next(b for _, tag, b in charmod_objx.arc_read(bytes(disc.read('obj/p_%s.objx' % recipe['mod']['code'])))[1] if tag == b'effe')
    f = fep.Fep.from_bytes(fep.Mpk.from_bytes(pack).get(0x40))
    glow = next(e for e in f.effects() if (e.name or '').endswith('HOLLY_GLOW_LEAF_0'))
    t = f.refs('TEX')[glow.resources()['TEX'][0]].decode()
    colours = b''.join(bytes(c) for c in t.palette).ljust(1024, b'\0')
    name = '%016x.png' % texpack_id.make_id(t.indices, texpack_id.GE_TFMT_CLUT8, t.w, t.h, colours)
    textures = os.path.join(folder, 'install', 'textures')
    os.makedirs(textures, exist_ok=True)
    path = os.path.join(textures, name)
    if os.path.exists(path):
        os.remove(path)              # (sets of mods share files by hard links)
    Image.fromarray(rim(np.frombuffer(t.to_rgba(), np.uint8).reshape(t.h, t.w, 4), recipe['glow'])).save(path)
    print('the orbs\' glow: %s' % name)
    return [name]
