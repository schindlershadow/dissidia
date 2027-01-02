#!/usr/bin/env python3
"""ntmod/same.py: its functions are as good as numpy's, and give the same bits on every PC (the values below are from Linux and Windows).
  test_nt_same.py    (the Python of nt_mod.py's builds: tools/.venv/<platform>/bin/python; some seconds)"""
import hashlib, io, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ.pop('NTMOD_SAME', None)
import nt_fighter                                                        # noqa: F401  (sets what its builds set before numpy is read)
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.spatial import transform

r = np.random.Generator(np.random.PCG64(5)); N = 100000
x, y, u, p = r.uniform(-7, 7, N), r.uniform(-7, 7, N), r.uniform(-1, 1, N), r.uniform(1e-6, 50, N)
M = r.uniform(-1, 1, (400, 4, 4)); S = M + M.transpose(0, 2, 1); B = r.uniform(-1, 1, (300, 20)); q = r.uniform(-1, 1, (4000, 4)); big = r.uniform(-1, 1, (200, 200))
pic = Image.fromarray((np.stack([*np.meshgrid(*[np.linspace(0, 255, 160)] * 2)] + [r.uniform(90, 160, (160, 160)), np.full((160, 160), 255.)], -1)).astype(np.uint8), 'RGBA')
packed = []
far = lambda a, b: float(np.abs(np.asarray(a, float) - b).max())


def results(R, Slerp):
    """what both are asked: name -> (arrays, how far they may be from numpy's)"""
    o = {n: ([getattr(np, n)(x)], 1e-13) for n in ('sin', 'cos', 'arctan', 'cbrt')}
    o['tan'] = [np.tan(u)], 1e-14
    o['exp'] = [np.exp(x) / 1000], 1e-14
    o.update({n: ([getattr(np, n)(p)], 1e-14) for n in ('log', 'log2', 'log10')})
    o.update({n: ([getattr(np, n)(u)], 1e-14) for n in ('arcsin', 'arccos')})
    o['arctan2'], o['hypot'] = ([np.arctan2(x, y)], 1e-14), ([np.hypot(x, y)], 1e-14)
    o['power'] = [np.power(p, .7), np.power(p, u), np.power(p, 1 / 2.4)], 1e-12
    o['math'] = [[math.sin(v) + math.atan2(v, 2) + math.exp(v / 9) for v in x[:500]]], 1e-14
    o['f4'] = [np.sin(x.astype('f4')), np.exp(u.astype('f4'))], 1e-6
    w, v = np.linalg.eigh(S)
    o['eigh'] = [w, v], 1e-9
    a, s, b = np.linalg.svd(M[:, :3, :3])
    o['svd'] = [a, s, b], 1e-8
    o['svd of a flat one'] = [np.einsum('ij,j,jk->ik', *np.linalg.svd(big[:, :2] @ big[:2, :5], False))], 1e-12
    o['det'], o['pinv'], o['cov'] = ([np.linalg.det(M)], 1e-13), ([np.linalg.pinv(B)], 1e-12), ([np.cov(B.T)], 1e-13)
    o['lstsq'] = [np.linalg.lstsq(B, B[:, 0] + 1, rcond=None)[0], np.polyfit(x[:50], y[:50], 3)], 1e-10
    o['matmul'] = [np.matmul(M, M), np.matmul(big, big), np.dot(big, big[0])], 1e-12
    o['fft'] = [np.abs(np.fft.fft2(big)), np.abs(np.fft.rfft(big, axis=0))], 1e-10
    rot = R.from_quat(q)
    o['Rotation'] = [rot.as_matrix(), (rot * rot).as_matrix(), (rot ** .3).as_matrix(), rot.as_rotvec(), rot.as_euler('XYZ'), rot.magnitude(), R.from_rotvec(q[:, :3]).as_matrix(), R.from_euler('yz', q[:, :2]).as_matrix()], 1e-7
    o['Slerp'] = [Slerp(range(50), rot[:50])(np.linspace(0, 49, 999)).as_matrix()], 1e-9
    o['palette'] = [np.asarray(pic.quantize(64, method=2).convert('RGB'), float)], 255
    o['palette by cuts'] = [np.asarray(pic.convert('RGB').quantize(200, method=0, kmeans=4, dither=0).convert('RGB'), float)], 255
    b, t = io.BytesIO(), Image.new('L', (700, 120))
    pic.save(b, 'PNG')
    o['PNG'] = [np.asarray(Image.open(b), float)], 0                     # (its bytes: `packed` below)
    packed.append(np.frombuffer(b.getvalue(), np.uint8))
    ImageDraw.Draw(t).text((5, 5), 'NOCTIS AVATAR Tys', font=ImageFont.load_default(60), fill=255)
    o['text'] = [np.asarray(t, float)], 255
    return o


before = results(transform.Rotation, transform.Slerp)
from ntmod import same
same.install()
after = results(transform.Rotation, transform.Slerp)
KNOWN = {'sin': 'c9a5aeae9c', 'cos': 'f586627e61', 'arctan': 'ac0f62ce57', 'cbrt': '9333e92dc0', 'tan': '070fc84424', 'exp': '18caaf6309', 'log': '27726fbeec', 'log2': '91dadae268', 'log10':
         '342ce8b98c', 'arcsin': '8fe5af26b8', 'arccos': '1444252cb1', 'arctan2': '6815a540ce', 'hypot': 'aaa549ace2', 'power': 'a6da464a2c', 'math': '84415177b1', 'f4': 'c4cc798a48',
         'eigh': '2aa66067d4', 'svd': 'eafc479dc6', 'svd of a flat one': '24dff384b5', 'det': 'ebc6f1203f', 'pinv': '7f89098ec6', 'cov': 'd37a96508a', 'lstsq': '61fffa494c', 'matmul':
         'dab784a62e', 'fft': 'd5edc52965', 'Rotation': '8d72f57be0', 'Slerp': '6e6381c398', 'palette': 'b729b891eb', 'palette by cuts': 'ab87015469', 'PNG': '96886e6f6a', 'text':
         '563e962f58'}
bad = 0
for n, (a, most) in after.items():
    off = max(far(i, j) for i, j in zip(a, before[n][0]))
    h = hashlib.sha1(b''.join(np.ascontiguousarray(i).tobytes() for i in (a if n != 'PNG' else packed[1:]))).hexdigest()[:10]
    ok = off <= most and h == KNOWN.get(n, h)
    bad += not ok
    print('%s %-18s %.1e from numpy, %s' % ('ok  ' if ok else 'FAIL', n, off, h))
a, b = (np.asarray(pic.convert('RGB'), float) - v['palette'][0][0] for v in (before, after))
print('palette: mean distance to the picture, Pillow %.2f, ours %.2f' % (np.abs(a).mean(), np.abs(b).mean()))
bad += np.abs(b).mean() > 1.05 * np.abs(a).mean()
d = same.default_rng(3).normal(size=N)
bad += abs(d.mean()) > .02 or abs(d.std() - 1) > .02
from ntmod import prep                                                   # noqa: E402
ties = prep.brighten(np.array([[[160, 144, 112, 255], [170, 3, 9, 255]]], 'u1'), 1.9).tolist()     # (values on a rounding edge: the order of brighten's steps decides)
print('brighten', ties)
bad += ties != [[[255, 230, 179, 255], [255, 5, 14, 255]]]
sys.exit(bool(bad))
