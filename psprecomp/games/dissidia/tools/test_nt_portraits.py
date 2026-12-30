"""ntmod/portraits.py on made-up pictures: python3 test_nt_portraits.py"""
import numpy as np

from ntmod import portraits as P


def figure(horns=0):
    """a head of 76 px at (386, 230), a body, two thin horns up to row `horns`"""
    a = np.zeros((772, 772, 4), np.float32)
    a[192:268, 356:416] = a[268:760, 300:470] = (90, 90, 90, 255)
    if horns:
        a[horns:200, 360:364] = a[horns:200, 408:412] = (90, 90, 90, 255)
    return a


class Fake:
    def __init__(self, names):
        self.names = names

    def get(self, code, name):
        return self.names.get(name)


def rows(q):
    return np.nonzero(q[..., 3].max(1) > 200)[0]


a = np.zeros((20, 10, 4), np.float32)
a[5:15, 2:8] = 255
assert P.enlarge([a], None)[0].shape == (80, 40, 4)
assert P.enlarge([a], '/nowhere')[0].shape == (80, 40, 4)       # a broken path is not a failed install

k = P.HUD
for horns in (0, 55):                                           # whole up to the tips, nothing over the HP bars, no fade over the head
    big = P.enlarge([figure(horns)], None)[0]
    q = P.fight(big, (386, 230, 76), (0, 0, horns))
    assert q.shape == (128 * k, 128 * k, 4) and 2 * k <= rows(q)[0] and rows(q)[-1] <= 103 * k
    assert q[rows(q)[0] + 2 * k, :, 3].max() > 250
q = P.fight(P.enlarge([figure()], None)[0], (386, 230, 76))
assert 40 * k < rows(q)[-1] - rows(q)[0]                        # as big as 012's
for horns in (0, 55):                                           # the figure fills the slot; long horns run out at the top
    s = P.select(P.enlarge([figure(horns)], None)[0], (386, 230, 76))
    assert s.shape == (256 * P.SELECT, 256 * P.SELECT, 4) and rows(s)[0] <= 12 * P.SELECT and s[-1, :, 3].max() == 255

A, B = np.ones((4, 4, 4)), np.zeros((4, 4, 4))
assert P.form(Fake({'img_form_p_six100_00': A, 'img_form_p_six100_04': B}), 'six100', 2) is B
assert P.form(Fake({'img_form_p_six100_00': A}), 'six100', 2) is A      # no picture of that outfit
assert P.outfit('fiv200', '3p') == ('fiv200', 1, 2) and P.outfit('sev100', '1p') == ('sev100', 0, 0)
assert set(P.HEAD) >= {P.NT_CODE.get(c, c) for c in P.ID}
print('ok')
