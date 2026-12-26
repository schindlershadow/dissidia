#!/usr/bin/env python3
"""Input delay with frame generation: from a key press to the first present whose picture shows it.
  fg_delay.py --work <work folder> --mako <MAKO FG folder> [--settings off@60 fill@120/7:1 ...] [--presses 100] [--rounds 4]
              [--proof MS] [--env K=V ...] [--out DIR]
Run it on an X display of its own (fg_check's Xvfb; a headless gamescope through BT_DISPLAY): it reads the game's
window, found by its size (--window), because a rootless X server such as gamescope's has no readable root. A setting is MODE@FRAMERATE[/PSPRECOMP_GE_SLOW]; MODE is off, fill, 2, 3 or 4. Each round plays every setting
once (one game per block) in a new random order, until each has --presses presses.

One press: a standing fight (frozen dummy), Cross (jump) sent with XTEST to the game's X server at a random moment (so it falls
anywhere in the 30 Hz logic tick), while a region of the screen is read every 1-2 ms. A picture "shows the press" when more
than its own idle noise plus MARGIN of the pixels that stood still while idle differ from every idle picture (one per 50 ms;
MARGIN is the same for every setting). Not a fixed share: the camera differs from one game start to the next, and where the fighter
is half out of view the start of the jump moves few pixels, which read as 65 ms of extra delay. results.json keeps each press's
curve [present ms after the key, share, real], so another threshold can be tried without measuring again. The first faint
pixels of the jump are about the size of MARGIN, and whether they count differs from boot to boot (50 ms in one setting): to
compare settings or builds, read the differences at the FIXED shares printed after them. Each read picture is matched to the last present before it ([PRESENT_T] lines, PSPRECOMP_PRESENT_STATS=2: the time of
vkQueuePresentKHR and real / generated). Reported per setting, in ms from the key event: "first changed" (the present of the
first changed picture, real or generated) and "first real" (the first real frame with it), each with a bootstrap interval over
blocks and presses, each setting's difference to Off at the same frame rate and slowdown, and 2@60 minus off@30 (the same
real frame rate). A block that gives up is made up by up to SPARE more per setting; a setting still short of --presses is named
and the exit status is not 0. In 2x/3x/4x and slowed Fill a
press with no generated present in the second before it is left out and counted. Checks: every tenth trial sends no key (a change
there is a false positive), and the median read - present time must be below half a present gap (else the matching is off).
--proof MS: every second press is sent MS late while the clock starts on time; the two medians must differ by MS."""
import argparse, ctypes as C, json, os, random, re, signal, sys, tempfile, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fg_check as fg

# the fighters stay where the stage puts them (a `home` there can leave the camera looking at the floor); after the intro the live
# keyboard is the pad
SCRIPT = '14000 padlive\n'
LIB_S, WATCH_S, HOLD_S, SETTLE_S = 1.5, 1.0, 0.1, 1.6   # idle time, watched after a press, key held, jump landed
STEP_S, HELD = 0.05, 10   # one idle picture per STEP_S; the last HELD of them measure the noise, the others are the library
# Shares of the still pixels. A picture shows the press above the idle period's own noise plus MARGIN; an idle period whose
# held-out pictures differ by more than NOISY is not used. MARGIN 0.001 still took twinkling stars for the press in 2x at 60.
# shortcut: in a start whose camera leaves the fighter mostly under the rows read, the jump shows 60 ms late (1 to 3 of 8
# starts); more --rounds keeps the median in the usual starts. Read more of him if the figure has to be exact.
MARGIN, NOISY = 0.0015, 0.0025
FIXED = (0.01, 0.03)   # shares of changed picture that do not depend on a boot's idle noise: compare builds with these
GEN_S = 1.0   # generated presents are counted in this long before a press
SPARE = 3     # extra blocks a setting short of presses gets


class XImage(C.Structure):
    _fields_ = [('width', C.c_int), ('height', C.c_int), ('xoffset', C.c_int), ('format', C.c_int), ('data', C.c_void_p),
                ('byte_order', C.c_int), ('bitmap_unit', C.c_int), ('bitmap_bit_order', C.c_int), ('bitmap_pad', C.c_int),
                ('depth', C.c_int), ('bytes_per_line', C.c_int), ('bits_per_pixel', C.c_int)]


class Screen:
    """One X connection: the fighter's part of the game's window (as thumbnails) and fake key events."""

    def __init__(self, display, size):
        x, t = C.CDLL('libX11.so.6'), C.CDLL('libXtst.so.6')
        P, U, I = C.c_void_p, C.c_ulong, C.c_int
        for f, res, args in ((x.XOpenDisplay, P, [C.c_char_p]), (x.XDefaultRootWindow, U, [P]),
                             (x.XQueryTree, I, [P, U, C.POINTER(U), C.POINTER(U), C.POINTER(C.POINTER(U)), C.POINTER(C.c_uint)]),
                             (x.XGetGeometry, I, [P, U, C.POINTER(U), C.POINTER(I), C.POINTER(I)] + [C.POINTER(C.c_uint)] * 4),
                             (x.XFree, I, [P]), (x.XFlush, I, [P]), (x.XSync, I, [P, I]),
                             (x.XGetImage, C.POINTER(XImage), [P, U, I, I, C.c_uint, C.c_uint, U, I]), (x.XDestroyImage, I, [P]),
                             (x.XKeysymToKeycode, C.c_ubyte, [P, U]), (x.XDefaultScreen, I, [P]),
                             (x.XDisplayWidth, I, [P, I]), (x.XDisplayHeight, I, [P, I]), (t.XTestFakeKeyEvent, I, [P, C.c_uint, I, U])):
            f.restype, f.argtypes = res, args
        self.x, self.t = x, t
        self.d = x.XOpenDisplay(display.encode())
        if not self.d:
            raise RuntimeError('no X display %s' % display)
        ww, wh = (int(v) for v in size.split('x'))
        if wh < 412:   # XGetImage outside the window: Xlib exits the process, and no `finally` stops the game
            raise RuntimeError('cannot read the window: %s, 412 rows or more are needed' % size)
        s = x.XDefaultScreen(self.d)
        sw, sh = x.XDisplayWidth(self.d, s), x.XDisplayHeight(self.d, s)
        if sw < ww or sh < wh:   # the same: a window that reaches past the screen
            raise RuntimeError('cannot read the window: %s is %dx%d, smaller than the window %s' % (display, sw, sh, size))
        # the window's picture without the HUD rows at its top and bottom (their numbers move)
        self.win, self.w, self.h, self.left, self.top = self.window(ww, wh), ww, 380, 0, 32
        self.key_code = x.XKeysymToKeycode(self.d, ord('x'))   # Cross in the default keyboard layout

    def window(self, w, h):
        """The window of w x h on this display."""
        x, U, u = self.x, C.c_ulong, C.c_uint
        todo = [x.XDefaultRootWindow(self.d)]
        for win in todo:   # grows while walked
            root, parent, kids, n = U(), U(), C.POINTER(U)(), u()
            if x.XQueryTree(self.d, win, C.byref(root), C.byref(parent), C.byref(kids), C.byref(n)):
                todo += kids[:n.value]
                if kids:
                    x.XFree(kids)
            gx, gy, gw, gh, border, depth = C.c_int(), C.c_int(), u(), u(), u(), u()
            x.XGetGeometry(self.d, win, C.byref(root), C.byref(gx), C.byref(gy), C.byref(gw), C.byref(gh), C.byref(border), C.byref(depth))
            if (gw.value, gh.value) == (w, h) and parent.value:
                return win
        raise RuntimeError('no %dx%d window on the display' % (w, h))

    def grab(self):
        """(time the read finished, thumbnail of the green channel)"""
        p = self.x.XGetImage(self.d, self.win, self.left, self.top, self.w, self.h, 0xFFFFFFFF, 2)
        now = time.monotonic()
        if not p:
            raise SystemExit('cannot read the screen: XGetImage failed')
        i = p.contents
        a = np.frombuffer((C.c_ubyte * (i.bytes_per_line * i.height)).from_address(i.data), np.uint8)
        a = a.reshape(i.height, i.bytes_per_line // 4, 4)[::4, :i.width:4, 1].astype(np.int16)
        self.x.XDestroyImage(p)
        return now, a

    def key(self, down):
        self.t.XTestFakeKeyEvent(self.d, self.key_code, int(down), 0)
        self.x.XFlush(self.d)


def still(lib):
    """The pixels that stay the same over the idle pictures: the rest (idle sway, lock-on marker) says nothing about a press."""
    return lib.max(axis=0) - lib.min(axis=0) <= 24


def novelty(pic, lib, mask):
    """Share of the still pixels that differ from the closest picture of `lib` (a stack)."""
    return float((np.abs(lib - pic)[:, mask] > 24).mean(axis=1).min())


def distinct(grabs):
    """The reads that show another picture than the read before."""
    out = []
    for t, a in grabs:
        if not out or not np.array_equal(out[-1][1], a):
            out.append((t, a))
    return out


def spaced(grabs, seconds):
    """One picture per STEP_S over `seconds` from the first read: the one on screen at that moment."""
    at = np.array([t for t, _ in grabs])
    return [grabs[max(0, np.searchsorted(at, at[0] + i * STEP_S, side='right') - 1)][1] for i in range(int(round(seconds / STEP_S)))]


def generated_before(presents, t_ms):
    return sum(1 for p, real in presents if not real and t_ms - GEN_S * 1000 <= p < t_ms)


def interval(blocks_a, blocks_b=None, n=2000):
    """95 % bootstrap interval of the median (of the difference of two medians): blocks drawn with replacement, then presses
    within each. blocks = a list of lists of numbers."""
    rng = np.random.default_rng(1)

    def draw(blocks):
        blocks = [np.asarray(b, float) for b in blocks if b]
        pick = [blocks[i] for i in rng.integers(len(blocks), size=len(blocks))]
        return np.median(np.concatenate([b[rng.integers(len(b), size=len(b))] for b in pick]))

    v = [draw(blocks_a) - (draw(blocks_b) if blocks_b else 0) for _ in range(n)]
    return float(np.percentile(v, 2.5)), float(np.percentile(v, 97.5))


def match(presents, t_ms):
    """The last present at or before t_ms: (ms, real) or None."""
    i = np.searchsorted([p[0] for p in presents], t_ms, side='right')
    return presents[i - 1] if i else None


def selftest():
    p = [(10.0, 1), (18.0, 0), (27.0, 1)]
    assert match(p, 9) is None and match(p, 10) == (10.0, 1) and match(p, 26.9) == (18.0, 0)
    a, b = np.zeros((10, 10), np.int16), np.zeros((10, 10), np.int16)
    b[:5] = 100
    every = np.ones((10, 10), bool)
    assert novelty(b, np.stack([a, b]), every) == 0 and novelty(b, np.stack([a]), every) == 0.5
    assert still(np.stack([a, b])).mean() == 0.5 and novelty(b, np.stack([a]), still(np.stack([a, b]))) == 0
    assert [t for t, _ in distinct([(1, a), (2, a), (3, b), (4, b)])] == [1, 3]
    s = spaced([(0.0, 'a'), (0.07, 'b'), (0.2, 'c')], 0.2)
    assert s == ['a', 'a', 'b', 'b'], s   # 0, 50, 100, 150 ms
    assert generated_before([(100.0, 0), (900.0, 1), (950.0, 0), (1200.0, 0)], 1101) == 1
    c = [(5, 0.001, 1), (10, 0.009, 0), (20, 0.01, 0), (30, 0.01, 1)]
    assert onset(c, 0.002) == (1, 10, 30) and onset(c, 0.5) == (None, None, None) and onset(c[:3], 0.002) == (1, 10, None)
    lo, hi = interval([[10] * 20, [10] * 20])
    assert lo == hi == 10 and interval([[10] * 9], [[4] * 9]) == (6, 6)
    one = lambda late, v: {'phantom': False, 'late': late, 'block': 0, 'changed': v, 'real': v}
    assert proof_line([one(0, 10), one(50, None)], 50) == 'proof: no answered presses sent late'
    assert proof_line([], 50) == 'proof: no answered presses sent on time or late'
    assert proof_line([one(0, 10), one(50, 60)], 50).startswith('proof: late - on time = 50.0 ms')
    d = differences({'off@30': [one(0, 40)], 'off@60': [one(0, 30)], '2@60': [one(0, 70)]})
    assert [(a, b, key, v) for a, b, key, v, _ in d] == [('2@60', 'off@60', 'changed', 40), ('2@60', 'off@30', 'changed', 30),
                                                        ('2@60', 'off@30', 'real', 30)]
    assert short({'a': [one(0, 1), dict(one(0, 1), phantom=True)], 'b': [one(0, None)] * 2}, 2) == {'a': 1}


class Presents:
    def __init__(self, path):
        self.f, self.tail, self.all = open(path, errors='replace'), '', []

    def read(self):
        self.tail += self.f.read()
        cut = self.tail.rfind('\n') + 1
        self.all += [(float(t), int(r)) for t, r in re.findall(r'\[PRESENT_T\] ([\d.]+) ([01])', self.tail[:cut])]
        self.tail = self.tail[cut:]
        return self.all


def read_for(scr, seconds, into):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        into.append(scr.grab())


def trial(scr, presents, late_ms, send):
    """One press (or, with send False, the same without the key). A string: why the idle period was not used."""
    idle = []
    read_for(scr, LIB_S + random.uniform(0, 0.1), idle)
    if len(distinct(idle)) < 4:
        return 'still'
    pics = spaced(idle, LIB_S)
    lib = np.stack(pics[:-HELD])
    mask = still(lib)
    noise = max(novelty(a, lib, mask) for a in pics[-HELD:])
    if noise > NOISY:   # a fade, the last jump not over
        return 'noisy'
    got, t0 = [], time.monotonic()
    if late_ms:
        read_for(scr, late_ms / 1000.0, got)
    if send:
        scr.key(True)
    read_for(scr, t0 + HOLD_S + late_ms / 1000.0 - time.monotonic(), got)
    if send:
        scr.key(False)
    read_for(scr, t0 + WATCH_S - time.monotonic(), got)
    end = time.monotonic() + 2   # the log comes through a pipe: wait until it is past the last read
    log = presents.read()
    while (not log or log[-1][0] < got[-1][0] * 1000) and time.monotonic() < end:
        time.sleep(0.02)
        log = presents.read()
    curve, lags, gap = [], [], None
    for t, a in distinct([idle[-1]] + got)[1:]:
        p = match(log, t * 1000)
        if p:
            curve.append((round(p[0] - t0 * 1000, 1), round(novelty(a, lib, mask), 5), p[1]))
            lags.append(t * 1000 - p[0])
    k, changed, real = onset(curve, noise + MARGIN)
    lag = None if k is None else lags[k]
    near = [p[0] for p in log if t0 * 1000 - GEN_S * 1000 <= p[0] < t0 * 1000]
    if len(near) > 1:
        gap = float(np.median(np.diff(near)))
    read_for(scr, SETTLE_S, [])
    return {'changed': changed, 'real': real, 'lag': lag, 'gap': gap, 'noise': noise, 'curve': curve,
            'gen': generated_before(log, t0 * 1000)}


def onset(curve, limit):
    """(index, ms) of the first picture above limit and the ms of the first real one from there on; None where there is none."""
    k = next((i for i, c in enumerate(curve) if c[1] > limit), None)
    if k is None:
        return None, None, None
    return k, curve[k][0], next((c[0] for c in curve[k:] if c[2]), None)


def parse(setting):
    m = re.fullmatch(r'(off|fill|2|3|4)@(\d+)(?:/(.+))?', setting)
    if not m:
        raise SystemExit('not a setting: %s' % setting)
    return m.group(1), int(m.group(2)), m.group(3)


def needs_generation(setting):
    mode, _, slow = parse(setting)
    return mode in ('2', '3', '4') or (mode == 'fill' and slow is not None)


def against(setting):
    """The Off setting a setting is compared with (None for Off itself)."""
    mode, fps, slow = parse(setting)
    return None if mode == 'off' else 'off@%d%s' % (fps, '/' + slow if slow else '')


def block(a, setting, n, rnd, results, skipped, first=False):
    mode, fps, slow = parse(setting)
    env = {'PSPRECOMP_DYNAMIC_RES': '0', 'PSPRECOMP_FRAME_GEN': mode, 'PSPRECOMP_PRESENT_STATS': '2', 'PSPRECOMP_KEY_LOG': '1',
           'PSPRECOMP_TEST_PLAYER_CHAR': '15',   # Squall is the player (close to the camera); the freeze holds the other one
           'PSPRECOMP_TEST_FB_STAGE': '4'}       # a still floor: the idle noise is 0.6 % of the region, 6 % on the default stage
    if slow:
        env['PSPRECOMP_GE_SLOW'] = slow
    r = fg.Run(a, '%s_%d' % (re.sub(r'[@/:]', '_', setting), rnd), 0, env=env, window=a.window, fps=fps, extra_script=SCRIPT)
    try:
        r.wait(r'pad is live from here', timeout=300)
        time.sleep(8)
        scr = Screen(r.display, a.window)
        presents = Presents(r.g.log)
        done = k = 0
        lost = dict.fromkeys(('still', 'noisy', 'not generating'), 0)
        while done < n:
            if not r.g.alive():
                raise RuntimeError('the game is gone')
            phantom = k % 10 == 9
            late = a.proof if a.proof and not phantom and done % 2 else 0
            res = trial(scr, presents, late, not phantom)
            k += 1
            if isinstance(res, str):
                lost[res] += 1
                if first and k == lost['still'] == 3:   # a fight never stands still: these are not the game's pictures
                    raise SystemExit('cannot read the screen: the first three idle periods showed no change (%s on %s)' % (setting, r.display))
            elif not phantom and needs_generation(setting) and not res['gen']:
                lost['not generating'] += 1
            else:
                res.update(phantom=phantom, late=late, block=rnd)
                results.append(res)
                done += not phantom
            if sum(lost.values()) > 5 + n:
                print('  %s block %d: given up after %d of %d presses' % (setting, rnd, done, n), flush=True)
                break
        if done and not re.search(r'\[KEYS\] key X down', r.log()):
            raise RuntimeError('the game received no key')
        for why, count in lost.items():
            skipped[why] = skipped.get(why, 0) + count
        lines = re.findall(r'\[FG\] (real \d+ shown \d+ generated \d+).*?added delay ([\d.]+) ms', r.log())
        print('  %s block %d: %d presses, not used %s; last [FG]: %s' % (setting, rnd, done, lost, lines[-1] if lines else 'none'), flush=True)
    finally:
        r.close()


def pct(v, q):
    return '%6.1f' % np.percentile(v, q) if v else '     -'


def by_block(res, key, late=0):
    out = {}
    for r in res:
        if not r['phantom'] and r['late'] == late and r[key] is not None:
            out.setdefault(r['block'], []).append(r[key])
    return list(out.values())


def differences(results):
    """(setting, the other one, "changed" or "real", median difference, interval) for every pair that has answered presses."""
    pairs = [(s, against(s), 'changed') for s in results if against(s)] + [('2@60', 'off@30', key) for key in ('changed', 'real')]
    out = []
    for s, o, key in pairs:
        a, b = by_block(results.get(s, []), key), by_block(results.get(o, []), key)
        if a and b:
            d = float(np.median(np.concatenate(a)) - np.median(np.concatenate(b)))
            out.append((s, o, key, d, interval(a, b)))
    return out


def proof_line(res, proof):
    late, on = by_block(res, 'changed', proof), by_block(res, 'changed')
    if not (late and on):
        return 'proof: no answered presses sent %s' % ' or '.join(w for w, g in (('on time', on), ('late', late)) if not g)
    d = np.median(np.concatenate(late)) - np.median(np.concatenate(on))
    return 'proof: late - on time = %.1f ms (%d ms put in), interval [%.1f, %.1f]' % ((d, proof) + interval(late, on))


def short(results, presses):
    """The settings with fewer presses than asked for: {setting: how many it has}."""
    have = {s: sum(not r['phantom'] for r in res) for s, res in results.items()}
    return {s: n for s, n in have.items() if n < presses}


def report(setting, res, skipped, proof):
    press = [r for r in res if not r['phantom']]
    groups = [(0, 'sent on time')] + ([(proof, 'sent %d ms late' % proof)] if proof else [])
    for late, label in groups:
        g = [r for r in press if r['late'] == late]
        parts = []
        for key, name in (('changed', 'first changed'), ('real', 'first real')):
            v = [r[key] for r in g if r[key] is not None]
            ci = '[%.1f, %.1f]' % interval(by_block(res, key, late)) if v else ''
            parts.append('%s median %s %s p95 %s (unanswered %d)' % (name, pct(v, 50), ci, pct(v, 95), len(g) - len(v)))
        print('%-16s %-14s n %3d | %s | %s' % (setting, label if proof else '', len(g), parts[0], parts[1]))
    ph = [r for r in res if r['phantom']]
    lags = [r['lag'] for r in press if r['lag'] is not None]
    gaps = [r['gap'] for r in press if r['gap']]
    if lags and gaps:   # a read matched to the present before its own would be late by about a whole gap
        lag, half = np.median(lags), np.median(gaps) / 2
        print('%-16s matching: median read - present %.1f ms against half a present gap %.1f ms: %s' % ('', lag, half, 'ok' if lag < half else 'NOT OK'))
    print('%-16s false positives %d / %d, idle periods not used: still %d, noisy %d; presses without generation left out: %d; '
          'idle noise p95 %.4f (margin %.4f), generated presents before a press median %s' %
          ('', sum(r['changed'] is not None for r in ph), len(ph), skipped.get('still', 0), skipped.get('noisy', 0),
           skipped.get('not generating', 0), np.percentile([r['noise'] for r in res], 95) if res else 0, MARGIN,
           '%.0f' % np.median([r['gen'] for r in press]) if press else '-'))
    if proof:
        print('%-16s %s' % ('', proof_line(res, proof)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--mako', required=True)
    # fill without a slowdown generates nothing by design: not in the default set
    ap.add_argument('--settings', nargs='+', default=['off@30', 'off@60', '2@60', 'off@60/14:1', 'fill@60/14:1',
                                                      'off@120', '2@120', 'off@120/7:1', 'fill@120/7:1'])
    ap.add_argument('--presses', type=int, default=100)
    ap.add_argument('--rounds', type=int, default=4)
    ap.add_argument('--proof', type=int, default=0)
    ap.add_argument('--window', default='960x544')
    ap.add_argument('--env', action='append', default=[])
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    selftest()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit('terminated'))   # `timeout`: the game and its X server are still stopped
    a.out = os.path.abspath(a.out or tempfile.mkdtemp(prefix='fg_delay_', dir='/var/tmp'))   # not /tmp, a RAM disk
    for s in a.settings:
        parse(s)
    results, skipped = {s: [] for s in a.settings}, {s: {} for s in a.settings}
    def play(s, n, rnd, first=False):
        block(a, s, n, rnd, results[s], skipped[s], first)
        with open(os.path.join(a.out, 'results.json'), 'w') as f:   # a long run that dies keeps its blocks
            json.dump({'results': results, 'skipped': skipped}, f)

    first = True
    for rnd in range(a.rounds):
        for s in random.sample(a.settings, len(a.settings)):   # another order each round: a drift of the machine hits no setting alone
            n = a.presses // a.rounds + (rnd < a.presses % a.rounds)
            if n:
                play(s, n, rnd, first)
                first = False
    for rnd in range(a.rounds, a.rounds + SPARE):
        lacking = short(results, a.presses)
        for s in random.sample(list(lacking), len(lacking)):
            play(s, min(a.presses - lacking[s], -(-a.presses // a.rounds)), rnd)
    for s in a.settings:
        report(s, results[s], skipped[s], a.proof)
    for s, o, key, d, (lo, hi) in differences(results):
        print('%s - %s: first %s %+.1f ms, interval [%+.1f, %+.1f]' % (s, o, key, d, lo, hi))
    for th in FIXED:   # "first changed" again, at a threshold that is the same in every boot
        at = {s: [dict(r, changed=onset(r['curve'], th)[1]) for r in res] for s, res in results.items()}
        for s, o, key, d, (lo, hi) in differences(at):
            if key == 'changed':
                print('%s - %s: %g of the picture changed %+.1f ms, interval [%+.1f, %+.1f]' % (s, o, th, d, lo, hi))
    print('logs in', a.out)
    lacking = short(results, a.presses)
    if lacking:
        sys.exit('SHORT of %d presses after %d extra blocks: %s' % (a.presses, SPARE, ', '.join('%s has %d' % x for x in lacking.items())))


if __name__ == '__main__':
    main()
