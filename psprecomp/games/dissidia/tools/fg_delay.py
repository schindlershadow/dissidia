#!/usr/bin/env python3
"""Input delay with frame generation: from a key press to the first present whose picture shows it.
  fg_delay.py --work <work folder> --mako <MAKO FG folder> [--settings off@60 fill@120/7:1 ...] [--presses 100] [--rounds 4]
              [--proof MS] [--env K=V ...] [--out DIR]
Run it on a display of 1280x720 or more with the window in the middle (fg_check's Xvfb; a headless gamescope through
BT_DISPLAY). A setting is MODE@FRAMERATE[/PSPRECOMP_GE_SLOW]; MODE is off, fill, 2, 3 or 4. Settings are played in turn, --rounds times each
(one game per block), until each has --presses presses.

One press: a standing fight (frozen dummy), Cross (jump) sent with XTEST to the game's X server at a random moment (so it falls
anywhere in the 30 Hz logic tick), while a region of the screen is read every 1-2 ms. A picture "shows the press" when it differs
from every picture of the idle period just before by more than that period's own noise. Each read picture is matched to the last
present before it ([PRESENT_T] lines, PSPRECOMP_PRESENT_STATS=2: the time of vkQueuePresentKHR and real / generated). Reported per
setting (a change is at least 0.2 % of the pixels that stand still while idle), in ms from the key event: "first changed" (the present of the first changed picture, real or generated) and "first real"
(the first real frame with it). Checks printed with them: every tenth trial sends no key (a change there is a false positive),
presses nothing answered, and read time minus present time (it must stay below the gap between two presents, else the matching
is off by a picture).
--proof MS: every second press is sent MS late while the clock starts on time; the two medians must differ by MS."""
import argparse, ctypes as C, json, os, random, re, signal, sys, tempfile, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fg_check as fg

# the fighters stay where the stage puts them (a `home` there can leave the camera looking at the floor); after the intro the live
# keyboard is the pad
SCRIPT = '14000 padlive\n'
LIB_S, WATCH_S, HOLD_S, SETTLE_S = 1.5, 1.0, 0.1, 1.6   # idle pictures kept, watched after a press, key held, jump landed
FIXED, BUSY = 0.002, 0.02   # share of pixels: the least difference that counts as the press; more than BUSY between idle pictures = not idle


class XImage(C.Structure):
    _fields_ = [('width', C.c_int), ('height', C.c_int), ('xoffset', C.c_int), ('format', C.c_int), ('data', C.c_void_p),
                ('byte_order', C.c_int), ('bitmap_unit', C.c_int), ('bitmap_bit_order', C.c_int), ('bitmap_pad', C.c_int),
                ('depth', C.c_int), ('bytes_per_line', C.c_int), ('bits_per_pixel', C.c_int)]


class Screen:
    """One X connection: the fighter's part of the screen (as thumbnails) and fake key events."""

    def __init__(self, display):
        x, t = C.CDLL('libX11.so.6'), C.CDLL('libXtst.so.6')
        P, U, I = C.c_void_p, C.c_ulong, C.c_int
        for f, res, args in ((x.XOpenDisplay, P, [C.c_char_p]), (x.XDefaultRootWindow, U, [P]), (x.XDefaultScreen, I, [P]),
                             (x.XDisplayWidth, I, [P, I]), (x.XDisplayHeight, I, [P, I]), (x.XFlush, I, [P]), (x.XSync, I, [P, I]),
                             (x.XGetImage, C.POINTER(XImage), [P, U, I, I, C.c_uint, C.c_uint, U, I]), (x.XDestroyImage, I, [P]),
                             (x.XKeysymToKeycode, C.c_ubyte, [P, U]), (t.XTestFakeKeyEvent, I, [P, C.c_uint, I, U])):
            f.restype, f.argtypes = res, args
        self.x, self.t = x, t
        self.d = x.XOpenDisplay(display.encode())
        if not self.d:
            raise RuntimeError('no X display %s' % display)
        s = x.XDefaultScreen(self.d)
        sw, sh = x.XDisplayWidth(self.d, s), x.XDisplayHeight(self.d, s)
        # the picture of a 960x544 window in the middle of the screen, without the HUD rows at its top and bottom (their numbers move)
        self.root, self.w, self.h = x.XDefaultRootWindow(self.d), 960, 380
        self.left, self.top = (sw - self.w) // 2, sh // 2 - 240
        self.key_code = x.XKeysymToKeycode(self.d, ord('x'))   # Cross in the default keyboard layout

    def grab(self):
        """(time the read finished, thumbnail of the green channel)"""
        p = self.x.XGetImage(self.d, self.root, self.left, self.top, self.w, self.h, 0xFFFFFFFF, 2)
        now = time.monotonic()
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
    """One press (or, with send False, the same without the key). None: the idle period was unusable (under 8 different pictures, or busy)."""
    idle = []
    read_for(scr, LIB_S + random.uniform(0, 0.1), idle)
    pics = distinct(idle)
    if len(pics) < 8:
        return None
    lib = np.stack([a for _, a in pics[:len(pics) * 2 // 3]])
    mask = still(lib)
    noise = max(novelty(a, lib, mask) for _, a in pics[len(pics) * 2 // 3:])   # the last third is not in the library
    if noise > BUSY:   # a fade, the last jump not over
        return None
    limit = max(FIXED, 2 * noise)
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
    changed = real = lag = None
    for t, a in distinct([idle[-1]] + got)[1:]:
        p = match(log, t * 1000)
        if p is None:
            continue
        if changed is None:
            if novelty(a, lib, mask) <= limit:
                continue
            changed, lag = p[0] - t0 * 1000, t * 1000 - p[0]
        if p[1]:
            real = p[0] - t0 * 1000
            break
    read_for(scr, SETTLE_S, [])
    return {'changed': changed, 'real': real, 'lag': lag, 'noise': noise,
            'gap': float(np.median(np.diff([p[0] for p in log[-60:]]))) if len(log) > 60 else 0.0}


def block(a, setting, n, rnd, results):
    m = re.fullmatch(r'(off|fill|2|3|4)@(\d+)(?:/(.+))?', setting)
    mode, fps, slow = m.group(1), int(m.group(2)), m.group(3)
    env = {'PSPRECOMP_FRAME_GEN': mode, 'PSPRECOMP_PRESENT_STATS': '2', 'PSPRECOMP_KEY_LOG': '1',
           'PSPRECOMP_TEST_PLAYER_CHAR': '15',   # Squall is the player (close to the camera); the freeze holds the other one
           'PSPRECOMP_TEST_FB_STAGE': '4'}       # a still floor: the idle noise is 0.6 % of the region, 6 % on the default stage
    if slow:
        env['PSPRECOMP_GE_SLOW'] = slow
    r = fg.Run(a, '%s_%d' % (re.sub(r'[@/:]', '_', setting), rnd), 0, env=env, window=a.window, fps=fps, extra_script=SCRIPT)
    try:
        r.wait(r'pad is live from here', timeout=300)
        time.sleep(8)
        scr = Screen(r.display)
        presents = Presents(r.g.log)
        done = k = bad = 0
        while done < n:
            if not r.g.alive():
                raise RuntimeError('the game is gone')
            phantom = k % 10 == 9
            late = a.proof if a.proof and not phantom and done % 2 else 0
            res = trial(scr, presents, late, not phantom)
            k += 1
            if res is None:
                bad += 1
                if bad > 5 + n // 5:
                    raise RuntimeError('no quiet idle period: the screen stands still (nothing is read) or never settles (%s)' % r.display)
                continue
            res.update(phantom=phantom, late=late)
            results.append(res)
            done += not phantom
        if not re.search(r'\[KEYS\] key X down', r.log()):
            raise RuntimeError('the game received no key')
        lines = re.findall(r'\[FG\] (real \d+ shown \d+ generated \d+).*?added delay ([\d.]+) ms', r.log())
        print('  %s block %d: %d presses; last [FG]: %s' % (setting, rnd, done, lines[-1] if lines else 'none'), flush=True)
    finally:
        r.close()


def pct(v, q):
    return '%6.1f' % np.percentile(v, q) if v else '     -'


def report(setting, res, proof):
    press = [r for r in res if not r['phantom']]
    groups = [(0, 'sent on time')] + ([(proof, 'sent %d ms late' % proof)] if proof else [])
    med = []
    for late, label in groups:
        g = [r for r in press if r['late'] == late]
        c, f = [r['changed'] for r in g if r['changed'] is not None], [r['real'] for r in g if r['real'] is not None]
        print('%-16s %-14s n %3d | first changed median %s p95 %s | first real median %s p95 %s | unanswered %d' %
              (setting, label if proof else '', len(g), pct(c, 50), pct(c, 95), pct(f, 50), pct(f, 95), len(g) - len(c)))
        med.append(np.median(c) if c else float('nan'))
    ph = [r for r in res if r['phantom']]
    lags = [r['lag'] for r in press if r['lag'] is not None]
    print('%-16s checks: false positives %d / %d, read - present median %s p95 %s ms, present gap %.1f ms, idle noise p95 %.4f' %
          ('', sum(r['changed'] is not None for r in ph), len(ph), pct(lags, 50).strip(), pct(lags, 95).strip(),
           np.median([r['gap'] for r in res]), np.percentile([r['noise'] for r in res], 95)))
    if proof:
        print('%-16s proof: late - on time = %.1f ms (%d ms put in)' % ('', med[1] - med[0], proof))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--mako', required=True)
    ap.add_argument('--settings', nargs='+', default=['off@60', 'fill@60', '2@60', 'off@60/14:1', 'fill@60/14:1',
                                                      'off@120', 'fill@120', '2@120', 'off@120/7:1', 'fill@120/7:1'])
    ap.add_argument('--presses', type=int, default=100)
    ap.add_argument('--rounds', type=int, default=4)
    ap.add_argument('--proof', type=int, default=0)
    ap.add_argument('--window', default='960x544')
    ap.add_argument('--env', action='append', default=[])
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    selftest()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit('terminated'))   # `timeout`: the game and its X server are still stopped
    a.out = os.path.abspath(a.out or tempfile.mkdtemp(prefix='fg_delay_'))
    results = {s: [] for s in a.settings}
    for rnd in range(a.rounds):
        for s in a.settings:
            n = a.presses // a.rounds + (rnd < a.presses % a.rounds)
            if n:
                block(a, s, n, rnd, results[s])
                with open(os.path.join(a.out, 'results.json'), 'w') as f:   # a long run that dies keeps its blocks
                    json.dump(results, f)
    for s in a.settings:
        report(s, results[s], a.proof)
    print('logs in', a.out)


if __name__ == '__main__':
    main()
