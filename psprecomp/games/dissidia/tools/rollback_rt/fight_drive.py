#!/usr/bin/env python3
# fight_drive.py <secs> <port>...: random attack / move presses on every port for <secs> seconds (rollback tests)
import socket, sys, random, time, math, os
IDLE = {int(x) for x in os.environ.get('FD_IDLE', '').split(',') if x}   # ports left alone
WALK = {int(x) for x in os.environ.get('FD_WALK', '').split(',') if x}   # ports that only walk around (the stick turning in circles: a new analog value every 0.12 s)
secs = float(sys.argv[1]); ports = [int(p) for p in sys.argv[2:]]
BTN = [0x4000, 0x2000, 0x8000, 0x1000, 0x4000, 0x8000, 0x0100 | 0x4000]   # cross circle square triangle ... (+ R)
rnd = [random.Random(1000 + i) for i in range(len(ports))]
def send(port, line):
    with socket.create_connection(('127.0.0.1', port), timeout=5) as s:
        s.sendall((line + '\n').encode()); s.makefile('rb').readline()
end = time.time() + secs
nxt = [0.0] * len(ports)
while time.time() < end:
    now = time.time()
    for i, p in enumerate(ports):
        if now < nxt[i] or p in IDLE: continue
        r = rnd[i]
        try:
            if p in WALK:
                ang = now * 1.7 + i
                send(p, 'A %d %d %d' % (int(128 + 127 * math.cos(ang)), int(128 + 127 * math.sin(ang)), 200)); nxt[i] = now + 0.12; continue
            if r.random() < 0.6: send(p, 'B %x %d' % (r.choice(BTN), r.randint(60, 220)))
            else: send(p, 'A %d %d %d' % (r.choice([0, 64, 128, 192, 255]), r.choice([0, 64, 128, 192, 255]), r.randint(100, 500)))
        except OSError as e:
            print('port', p, e)
        nxt[i] = now + r.uniform(0.08, 0.4)
    time.sleep(0.01)
