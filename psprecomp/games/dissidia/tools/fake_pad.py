#!/usr/bin/env python3
"""fake_pad.py - a fake game controller through uinput (python-evdev), for testing the controller code without the real thing.

  fake_pad.py PROFILE            # commands on stdin, one per line:  down BTN_A | up BTN_A | tap BTN_A [ms] | axis ABS_Z 255 | hat x y | sleep ms | quit
  from fake_pad import FakePad   # FakePad('ally') ... pad.tap('BTN_A'); pad.close()

PROFILE: xbox (Microsoft X-Box 360 pad 045e:028e), ally (ROG Ally HID 0b05:1abe), ally-x (0b05:1b4c), steam-virtual (Steam Input's virtual gamepad
28de:11ff), deck (the Deck's own pad 28de:1205), ps5 (054c:0ce6), generic (an unknown pad: 1234:5678, joystick-style buttons, no SDL mapping).
All but `generic` use the Xbox / xpad evdev layout (A B X Y = BTN_A BTN_B BTN_X BTN_Y, LB RB = BTN_TL BTN_TR, LT RT = ABS_Z ABS_RZ 0..255,
sticks = ABS_X ABS_Y ABS_RX ABS_RY, D-pad = ABS_HAT0X / ABS_HAT0Y). Needs read / write on /dev/uinput (group input here).
Test hosts: restrict the game to the fake pad with SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x045e/0x028e (the VID/PID of the profile).
"""
import sys
import time
import evdev
from evdev import UInput, AbsInfo, ecodes as e

PROFILES = {
    'xbox':          dict(name='Microsoft X-Box 360 pad', vid=0x045e, pid=0x028e, ver=0x0114, layout='xpad'),
    'ally':          dict(name='ASUSTeK Computer Inc. ROG Ally Gamepad', vid=0x0b05, pid=0x1abe, ver=0x0100, layout='xpad'),
    'ally-x':        dict(name='ASUSTeK Computer Inc. ROG Ally X Gamepad', vid=0x0b05, pid=0x1b4c, ver=0x0100, layout='xpad'),
    'steam-virtual': dict(name='Microsoft X-Box 360 pad 0', vid=0x28de, pid=0x11ff, ver=0x0001, layout='xpad'),
    'deck':          dict(name='Valve Software Steam Deck Controller', vid=0x28de, pid=0x1205, ver=0x0111, layout='xpad'),
    'ps5':           dict(name='Sony Interactive Entertainment DualSense Wireless Controller', vid=0x054c, pid=0x0ce6, ver=0x8111, layout='xpad'),
    'generic':       dict(name='Generic USB Joystick', vid=0x1234, pid=0x5678, ver=0x0100, layout='joy'),
}


class FakePad:
    def __init__(self, profile='xbox', name=None):
        p = dict(PROFILES[profile])
        if name:
            p['name'] = name
        self.profile = profile
        sticks = AbsInfo(0, -32768, 32767, 16, 128, 0)
        trig = AbsInfo(0, 0, 255, 0, 0, 0)
        hat = AbsInfo(0, -1, 1, 0, 0, 0)
        if p['layout'] == 'xpad':
            keys = [e.BTN_A, e.BTN_B, e.BTN_X, e.BTN_Y, e.BTN_TL, e.BTN_TR, e.BTN_SELECT, e.BTN_START, e.BTN_MODE, e.BTN_THUMBL, e.BTN_THUMBR]
            absc = [(e.ABS_X, sticks), (e.ABS_Y, sticks), (e.ABS_Z, trig), (e.ABS_RX, sticks), (e.ABS_RY, sticks), (e.ABS_RZ, trig),
                    (e.ABS_HAT0X, hat), (e.ABS_HAT0Y, hat)]
        else:   # a joystick-style pad: BTN_TRIGGER ... (SDL numbers them from BTN_JOYSTICK), four axes, one hat
            keys = [e.BTN_TRIGGER, e.BTN_THUMB, e.BTN_THUMB2, e.BTN_TOP, e.BTN_TOP2, e.BTN_PINKIE, e.BTN_BASE, e.BTN_BASE2, e.BTN_BASE3, e.BTN_BASE4, e.BTN_BASE5, e.BTN_BASE6]
            absc = [(e.ABS_X, sticks), (e.ABS_Y, sticks), (e.ABS_Z, sticks), (e.ABS_RZ, sticks), (e.ABS_HAT0X, hat), (e.ABS_HAT0Y, hat)]
        self.ui = UInput({e.EV_KEY: keys, e.EV_ABS: absc}, name=p['name'], vendor=p['vid'], product=p['pid'], version=p['ver'], bustype=e.BUS_USB)
        self.vidpid = '0x%04x/0x%04x' % (p['vid'], p['pid'])
        time.sleep(0.4)   # udev + SDL notice the new node

    def code(self, n):
        return getattr(e, n) if isinstance(n, str) else n

    def down(self, btn):
        self.ui.write(e.EV_KEY, self.code(btn), 1); self.ui.syn()

    def up(self, btn):
        self.ui.write(e.EV_KEY, self.code(btn), 0); self.ui.syn()

    def tap(self, btn, ms=120):
        self.down(btn); time.sleep(ms / 1000.0); self.up(btn); time.sleep(0.08)

    def axis(self, name, value):
        self.ui.write(e.EV_ABS, self.code(name), int(value)); self.ui.syn()

    def hat(self, x, y):
        self.ui.write(e.EV_ABS, e.ABS_HAT0X, x); self.ui.write(e.EV_ABS, e.ABS_HAT0Y, y); self.ui.syn()

    def close(self):
        self.ui.close()


def main():
    pad = FakePad(sys.argv[1] if len(sys.argv) > 1 else 'xbox')
    print('READY', pad.profile, pad.vidpid, flush=True)
    try:
        for line in sys.stdin:
            w = line.split()
            if not w:
                continue
            c = w[0]
            if c == 'down': pad.down(w[1])
            elif c == 'up': pad.up(w[1])
            elif c == 'tap': pad.tap(w[1], int(w[2]) if len(w) > 2 else 120)
            elif c == 'axis': pad.axis(w[1], w[2])
            elif c == 'hat': pad.hat(int(w[1]), int(w[2]))
            elif c == 'sleep': time.sleep(int(w[1]) / 1000.0)
            elif c == 'quit': break
    finally:
        pad.close()


if __name__ == '__main__':
    main()
