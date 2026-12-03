#!/usr/bin/env python3
"""pro_wire_check.py - decode a PSPRECOMP_PRO_CAPTURE file (psp_adhoc_pro.cpp) and check every packet against PPSSPP's wire layouts.

  pro_wire_check.py CAPTURE [--port-offset 10000] [--matching-port 104] [-v]

Capture lines: "<ms> <dir> <ip>:<port> <len> <hex>" with dir pdp-tx / pdp-rx (raw UDP payloads, no header), srv-tx / srv-rx (the TCP stream to the pro adhoc server,
read as it came off the socket) and ptp-connect. Checks (from PPSSPP's sceNetAdhocMatching.cpp / proAdhoc.h / proAdhocServer.cpp):
  matching (UDP port matching-port + offset): byte 0 opcode 0..9; PING / BYE 1 byte; HELLO / JOIN / CANCEL 5 + optlen, BULK 5 + len, ACCEPT 9 + optlen + 6 * siblings,
  BIRTH / DEATH 7; the int32 at byte 1 (little endian) matches the payload size;
  server: LOGIN 144 bytes (opcode 1, MAC, 128-byte nickname, 9-char product code), CONNECT 9, DISCONNECT / SCAN / PING 1, S2C CONNECT 139, DISCONNECT 5, SCAN 15, BSSID 7.
Prints a per-opcode count and the first example of each; exit status 1 when a packet breaks a layout."""
import argparse
import collections
import struct
import sys

NAMES = {0: 'PING', 1: 'HELLO', 2: 'JOIN', 3: 'ACCEPT', 4: 'CANCEL', 5: 'BULK', 6: 'BULK_ABORT', 7: 'BIRTH', 8: 'DEATH', 9: 'BYE'}


def check_matching(p):
    if not p:
        return 'empty'
    op = p[0]
    if op not in NAMES:
        return 'unknown opcode %d' % op
    if op in (0, 9):
        return None if len(p) == 1 else 'PING / BYE must be 1 byte, got %d' % len(p)
    if op in (7, 8):
        return None if len(p) == 7 else 'BIRTH / DEATH must be 7 bytes, got %d' % len(p)
    if len(p) < 5:
        return 'short header'
    n = struct.unpack_from('<i', p, 1)[0]
    if op in (1, 2, 4, 5):
        return None if n >= 0 and len(p) == 5 + n else 'int32 length %d does not match payload %d' % (n, len(p) - 5)
    if op == 3:
        if len(p) < 9:
            return 'ACCEPT shorter than 9'
        sib = struct.unpack_from('<i', p, 5)[0]
        return None if n >= 0 and sib >= 0 and len(p) == 9 + n + 6 * sib else 'ACCEPT length %d != 9 + %d + 6 * %d' % (len(p), n, sib)
    return None


def check_server(d, p):
    op = p[0]
    if d == 'srv-tx':
        want = {1: 144, 2: 9, 3: 1, 4: 1, 0: 1, 7: 65}.get(op)
    else:
        want = {2: 139, 3: 5, 4: 15, 5: 1, 6: 7, 7: 193}.get(op)
    if want is None:
        return 'unknown server opcode %d' % op
    # a capture line is one send() / recv(): coalesced packets are several of them back to back
    off, pk = 0, 0
    while off < len(p):
        w = {'srv-tx': {1: 144, 2: 9, 3: 1, 4: 1, 0: 1, 7: 65}, 'srv-rx': {2: 139, 3: 5, 4: 15, 5: 1, 6: 7, 7: 193}}[d].get(p[off])
        if w is None:
            return 'unknown opcode %d at offset %d' % (p[off], off)
        if off + w > len(p):
            return 'truncated packet at offset %d (want %d)' % (off, w)
        off += w
        pk += 1
    return None


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('capture')
    ap.add_argument('--port-offset', type=int, default=10000)
    ap.add_argument('--matching-port', type=int, default=104)
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args(argv)
    mport = (a.matching_port + a.port_offset) & 0xffff
    counts, first, bad = collections.Counter(), {}, []
    other = collections.Counter()
    for ln in open(a.capture):
        f = ln.split()
        if len(f) < 4:
            continue
        d, addr, n = f[1], f[2], int(f[3])
        data = bytes.fromhex(f[4]) if len(f) > 4 else b''
        port = int(addr.rsplit(':', 1)[1])
        if d.startswith('pdp') and port == mport:
            err = check_matching(data)
            k = 'matching %s' % NAMES.get(data[0], '?') if data else 'matching ?'
            counts[k] += 1
            first.setdefault(k, (addr, data[:24].hex(), len(data)))
            if err:
                bad.append((ln.strip()[:100], err))
        elif d.startswith('srv') and data:
            err = check_server(d, data)
            k = '%s opcode %d' % (d, data[0])
            counts[k] += 1
            first.setdefault(k, (addr, data[:16].hex(), len(data)))
            if err:
                bad.append((ln.strip()[:100], err))
        elif d.startswith('pdp'):
            other['pdp port %d (len %d)' % (port, n)] += 1
    for k in sorted(counts):
        print('%-24s %6d   e.g. %s' % (k, counts[k], first[k]))
    for k, c in other.most_common(8):
        print('other datagrams: %-28s %d' % (k, c))
    for l, e in bad[:10]:
        print('BAD:', e, '|', l)
    print('%d layout violations' % len(bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
