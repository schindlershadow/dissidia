#!/usr/bin/env python3
"""Smoothness of what a copy drew, from PSPRECOMP_INTERP_TRACE=1 ([IPTRACE] lines: per drawn frame the camera eye and the
biggest skinned draw's position, as blended). A rollback that puts presentation state back shows as the camera / model
stepping backwards against its motion and as jerk (change of step between drawn frames).

usage: rb_view.py run.log [run2.log ...]
"""
import math
import re
import sys

RX = re.compile(r"\[IPTRACE\] seq \d+ gen \d+ phase [-0-9.]+ rec \d+ model (\S+) (\S+) (\S+) eye (\S+) (\S+) (\S+)")


def stats(pts):
    steps = [tuple(b[i] - a[i] for i in range(3)) for a, b in zip(pts, pts[1:])]
    mag = [math.sqrt(sum(c * c for c in s)) for s in steps]
    back, jerk = 0, []
    big = 0
    for i in range(1, len(steps)):
        a, b = steps[i - 1], steps[i]
        ma, mb = mag[i - 1], mag[i]
        if ma > 1e-3 and mb > 1e-3 and sum(x * y for x, y in zip(a, b)) / (ma * mb) < -0.5:
            back += 1
        j = math.sqrt(sum((y - x) ** 2 for x, y in zip(a, b)))
        jerk.append(j)
        if j > 0.15:
            big += 1
    jerk.sort()
    n = len(jerk) or 1
    return dict(frames=len(pts), back=back, big=big, mean=sum(jerk) / n, p99=jerk[int(0.99 * (n - 1))] if jerk else 0, mx=jerk[-1] if jerk else 0)


def main():
    for path in sys.argv[1:]:
        eye, model = [], []
        with open(path, errors="replace") as f:
            for line in f:
                m = RX.search(line)
                if not m:
                    continue
                v = [float(x) for x in m.groups()]
                model.append(tuple(v[0:3]))
                eye.append(tuple(v[3:6]))
        if len(eye) < 3:
            print(f"{path}: no [IPTRACE] lines")
            continue
        for name, pts in (("camera", eye), ("model", model)):
            s = stats(pts)
            print(f"{path}: {name}: {s['frames']} drawn frames, steps against the motion {s['back']}, jerk mean {s['mean']:.4f} p99 {s['p99']:.4f} max {s['mx']:.4f}, jerks > 0.15: {s['big']}")


if __name__ == "__main__":
    main()
