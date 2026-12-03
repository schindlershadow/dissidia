#!/usr/bin/env python3
"""pro_adhoc_server.py - a small standalone port of PPSSPP's pro adhoc server (Core/HLE/proAdhocServer.cpp), for headless tests.

Same protocol as PPSSPP's built-in server (TCP, default port 27312): login (opcode 1: MAC, 128-byte nickname, 9-char product code), connect /
disconnect group (2 / 3), scan (4), chat (7), ping (0); it answers with the S2C packets (connect: nickname + MAC + IPv4 of the player, disconnect:
IPv4, scan: group name + bssid, scan complete, connect-bssid). The same product-code crosslinks as the original (Dissidia 012 EU / PSN -> ULUS10566),
15 s idle time-out, 16 users per IP.

  pro_adhoc_server.py [--host 127.0.0.1] [--port 27312] [--log FILE] [--verbose]

--log writes every packet in both directions as "<ms> rx|tx <ip> <hex>" (wire captures). Several copies on one host log in from different
loopback addresses (127.0.0.2, 127.0.0.3, ... with PSPRECOMP_PRO_BIND); the server tells everyone the IP it saw the TCP connection come from.
"""
import argparse
import selectors
import socket
import struct
import sys
import time

OP_PING, OP_LOGIN, OP_CONNECT, OP_DISCONNECT, OP_SCAN, OP_SCAN_COMPLETE, OP_CONNECT_BSSID, OP_CHAT = range(8)
LOGIN_LEN = 1 + 6 + 128 + 9
CONNECT_C2S_LEN = 1 + 8
CHAT_C2S_LEN = 1 + 64
USER_TIMEOUT = 15
LOGIN_TIMEOUT = 15
MAX_PER_IP = 16
CROSSLINKS = {b'ULES01505': b'ULUS10566', b'NPJH50377': b'ULUS10566'}   # the original's default_crosslinks (the Dissidia 012 rows)


class User:
    def __init__(self, sock, ip):
        self.sock, self.ip = sock, ip
        self.rx = b''
        self.mac = b''
        self.name = b''
        self.game = None
        self.group = None
        self.last_recv = self.connected_at = time.time()


class Server:
    def __init__(self, host, port, logfile=None, verbose=False):
        self.sel = selectors.DefaultSelector()
        self.ls = socket.socket()
        self.ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.ls.bind((host, port))
        self.ls.listen(64)
        self.ls.setblocking(False)
        self.sel.register(self.ls, selectors.EVENT_READ, None)
        self.users = []
        self.games = {}   # product -> {group name -> {'bssid': bytes, 'players': [User]}}
        self.t0 = time.time()
        self.logf = open(logfile, 'w') if logfile else None
        self.verbose = verbose

    def log(self, msg):
        if self.verbose:
            print('[pro-server +%.1fs] %s' % (time.time() - self.t0, msg), file=sys.stderr, flush=True)

    def cap(self, d, u, data):
        if self.logf:
            self.logf.write('%d %s %s %s\n' % (int((time.time() - self.t0) * 1000), d, u.ip, data.hex()))
            self.logf.flush()

    def send(self, u, data):
        self.cap('tx', u, data)
        try:
            u.sock.sendall(data)
        except OSError:
            pass

    def logout(self, u):
        if u not in self.users:
            return
        if u.group:
            self.disconnect(u)
        self.users.remove(u)
        try:
            self.sel.unregister(u.sock)
        except (KeyError, ValueError):
            pass
        u.sock.close()
        self.log('%s (%s) logged out' % (u.name.split(b'\0')[0].decode(errors='replace'), u.ip))

    def login(self, u, pk):
        mac, name, game = pk[1:7], pk[7:135], pk[135:144]
        name = name[:127] + b'\0'
        ok = all(chr(c).isupper() or chr(c).isdigit() for c in game) and game[0:1] != b'\0'
        ok = ok and mac not in (b'\xff' * 6, b'\0' * 6) and name[0] != 0
        if not ok:
            self.log('invalid login from %s' % u.ip)
            return self.logout(u)
        game = CROSSLINKS.get(game, game)
        u.mac, u.name, u.game = mac, name, game
        self.games.setdefault(game, {})
        self.log('%s (%s, %s) started playing %s' % (name.split(b'\0')[0].decode(errors='replace'), mac.hex(), u.ip, game.decode()))

    def connect(self, u, group):
        g = group.rstrip(b'\0')
        if not all(chr(c).isalnum() for c in g) or u.group:
            self.log('invalid / duplicate connect from %s' % u.ip)
            return self.logout(u)
        groups = self.games[u.game]
        gr = groups.get(group)
        if gr is None:
            import os
            b = bytearray(os.urandom(6))
            b[0] = (b[0] & 0xFC) | 0x02
            gr = groups[group] = {'bssid': bytes(b), 'players': []}
        for peer in gr['players']:
            self.send(peer, bytes([OP_CONNECT]) + u.name + u.mac + socket.inet_aton(u.ip))
            self.send(u, bytes([OP_CONNECT]) + peer.name + peer.mac + socket.inet_aton(peer.ip))
        gr['players'].insert(0, u)
        u.group = (group, gr)
        self.send(u, bytes([OP_CONNECT_BSSID]) + gr['bssid'])
        self.log('%s joined %s group %s' % (u.name.split(b'\0')[0].decode(errors='replace'), u.game.decode(), g.decode()))

    def disconnect(self, u):
        if not u.group:
            return self.logout(u)
        group, gr = u.group
        gr['players'].remove(u)
        for peer in gr['players']:
            self.send(peer, bytes([OP_DISCONNECT]) + socket.inet_aton(u.ip))
        if not gr['players']:
            del self.games[u.game][group]
        u.group = None
        self.log('%s left group %s' % (u.name.split(b'\0')[0].decode(errors='replace'), group.decode(errors='replace')))

    def scan(self, u):
        if u.group:
            return self.logout(u)
        for name, gr in self.games[u.game].items():
            self.send(u, bytes([OP_SCAN]) + name + gr['bssid'])
        self.send(u, bytes([OP_SCAN_COMPLETE]))

    def chat(self, u, msg):
        if not u.group:
            return
        msg = msg.split(b'\0')[0][:63].ljust(64, b'\0')
        for peer in u.group[1]['players']:
            if peer is not u:
                self.send(peer, bytes([OP_CHAT]) + msg + u.name)

    def feed(self, u):
        while u in self.users and u.rx:
            op = u.rx[0]
            if u.game is None:
                if op != OP_LOGIN:
                    self.log('bad opcode %d before login' % op)
                    return self.logout(u)
                if len(u.rx) < LOGIN_LEN:
                    return
                pk, u.rx = u.rx[:LOGIN_LEN], u.rx[LOGIN_LEN:]
                self.login(u, pk)
            elif op == OP_PING:
                u.rx = u.rx[1:]
            elif op == OP_CONNECT:
                if len(u.rx) < CONNECT_C2S_LEN:
                    return
                pk, u.rx = u.rx[:CONNECT_C2S_LEN], u.rx[CONNECT_C2S_LEN:]
                self.connect(u, pk[1:9])
            elif op == OP_DISCONNECT:
                u.rx = u.rx[1:]
                self.disconnect(u)
            elif op == OP_SCAN:
                u.rx = u.rx[1:]
                self.scan(u)
            elif op == OP_CHAT:
                if len(u.rx) < CHAT_C2S_LEN:
                    return
                pk, u.rx = u.rx[:CHAT_C2S_LEN], u.rx[CHAT_C2S_LEN:]
                self.chat(u, pk[1:])
            else:
                self.log('bad opcode %d' % op)
                return self.logout(u)

    def run(self):
        while True:
            for key, _ in self.sel.select(0.2):
                if key.data is None:
                    try:
                        s, addr = self.ls.accept()
                    except OSError:
                        continue
                    if sum(1 for u in self.users if u.ip == addr[0]) >= MAX_PER_IP:
                        s.close()
                        continue
                    s.setblocking(False)
                    u = User(s, addr[0])
                    self.users.append(u)
                    self.sel.register(s, selectors.EVENT_READ, u)
                    self.log('new connection from %s' % u.ip)
                else:
                    u = key.data
                    try:
                        d = u.sock.recv(4096)
                    except BlockingIOError:
                        continue
                    except OSError:
                        d = b''
                    if not d:
                        self.logout(u)
                        continue
                    self.cap('rx', u, d)
                    u.last_recv = time.time()
                    u.rx += d
                    self.feed(u)
            now = time.time()
            for u in list(self.users):
                if now - u.last_recv >= USER_TIMEOUT or (u.game is None and now - u.connected_at >= LOGIN_TIMEOUT):
                    self.log('time-out: %s' % u.ip)
                    self.logout(u)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--host', default='127.0.0.1')
    ap.add_argument('--port', type=int, default=27312)
    ap.add_argument('--log')
    ap.add_argument('--verbose', action='store_true')
    a = ap.parse_args(argv)
    srv = Server(a.host, a.port, a.log, a.verbose)
    try:
        srv.run()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main(sys.argv[1:])
