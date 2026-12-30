"""ntmod/portraits.py on made-up pictures: python3 test_nt_portraits.py"""
import numpy as np

from ntmod import portraits as P

rng = np.random.default_rng(1)


def rows(q):
    return np.nonzero(q[..., 3].max(1) > 200)[0]


# one drawing (560 x 760, a figure with a horn), as NT has it: icon_chr = its middle in colour, load_stl = all of it, 1.25 x, one colour, dots, edges fading
art = np.zeros((760, 560, 4), np.float32)
art[200:, 60:500] = art[20:210, 260:300] = (200, 60, 40, 255)
noise = np.repeat(np.repeat(rng.uniform(.5, 1.2, (76, 56)), 10, 0), 10, 1)[..., None]
art[..., :3] *= noise
a = art[80:756, 100:460].copy()
b = P.place(art, (760, 968), 1.25, (0, 0), (30, 10))
yy, xx = np.mgrid[:968, :760]
b[..., :3] = b[..., :3].mean(2, keepdims=True) + 20 * (np.cos(2 * np.pi * (xx + yy) / 9) + np.cos(2 * np.pi * (xx - yy) / 9))[..., None]
b[..., :3] = b[..., :3].clip(0, 255)
top = np.interp(np.arange(968), [0, 8, 24, 56, 88, 136], [6, 18, 50, 125, 197, 255]) / 255
b[..., 3] *= top[:, None]
f = np.abs(np.fft.fft2(P.clean(b)[400:850, 200:560, 0]))
assert f[50, 40] < .2 * np.abs(np.fft.fft2(b[400:850, 200:560, 0]))[50, 40]           # the dots (period 9 both ways) are gone
q, (px, py) = P.whole(a, b)
horn = q[py - 20, px + 180]                                                             # above the close view: there, and in its colour
assert horn[3] > 200 and horn[0] > 1.5 * horn[2], horn
assert q[py + 300, px + 345 + 20, 3] > 200                                              # beside it too
assert abs(q[py + 300, px + 100:px + 200, :3] - a[300, 100:200, :3]).max() < 1          # the close view itself stays as it is

k, face = P.HUD, (px + 180, py + 180)
for horns in (False, True):                                                             # nothing over the HP numbers
    h = P.fight(q.copy(), face, horns)
    assert h.shape == (128 * k, 128 * k, 4) and rows(h)[-1] <= 103 * k and rows(h)[0] < 40 * k
s = P.select(q, face, P.FIGURE)
assert s.shape == (256 * P.SELECT, 256 * P.SELECT, 4) and rows(s)[0] <= 40 * P.SELECT and s[235 * P.SELECT, :, 3].max() == 255
assert P.outfit('fiv200', '3p') == ('fiv200', 1) and P.outfit('sev100', '1p') == ('sev100', 0)
assert set(P.FACE) >= {P.NT_CODE.get(c, c) for c in P.ID}
print('ok')
