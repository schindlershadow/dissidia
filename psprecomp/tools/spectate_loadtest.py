#!/usr/bin/env python3
"""Load test: N live matches (UDP publishers at 30 Hz) + M viewers (WebSocket) against a local spectate server it starts itself.
  python3 -I spectate_loadtest.py --matches 50 --viewers 500 --seconds 40
Reports server CPU (user+sys of the server process, % of one core), peak RSS, bandwidth (server tx/rx from /metrics),
viewer-side messages received, and per-viewer message lag spread. Viewers run in worker processes (the Python client is heavier than the server)."""
import argparse, asyncio, json, multiprocessing as mp, os, random, subprocess, sys, tempfile, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "spectate_server")); sys.path.insert(0, HERE)
import psutil
import schema as S
from wsclient import WS
import spectate_fake_pub as FP


def viewer_worker(port, keys, n, seconds, q, seed, compat):
    async def one(k, stats):
        try:
            ws = await WS.connect("127.0.0.1", port, ("/ws/live/" + k) if compat else "/ws/live?match=" + k)
            while True:
                op, p = await ws.recv()
                if op == 2 or (compat and op == 1):
                    stats["msgs"] += 1; stats["bytes"] += len(p)
                elif op == 8: break
        except Exception as e:
            stats["err"] += 1
    async def go():
        stats = {"msgs": 0, "bytes": 0, "keys": 0, "err": 0}
        r = random.Random(seed)
        await asyncio.sleep(4)
        ts = [asyncio.ensure_future(one(r.choice(keys), stats)) for _ in range(n)]
        await asyncio.sleep(seconds + 8)
        for t in ts: t.cancel()
        await asyncio.gather(*ts, return_exceptions=True)
        return stats
    q.put(asyncio.run(go()))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--matches", type=int, default=50); ap.add_argument("--viewers", type=int, default=500)
    ap.add_argument("--seconds", type=float, default=30); ap.add_argument("--procs", type=int, default=5); ap.add_argument("--compat", action="store_true", help="viewers use the web-app JSON endpoint")
    a = ap.parse_args()
    tmp = tempfile.mkdtemp(prefix="spec_load_")
    http, udp = 18800 + os.getpid() % 500, 28500 + os.getpid() % 500
    cfg = {"http_port": http, "udp_host": "127.0.0.1", "udp_port": udp, "db_path": tmp + "/l.db", "max_live_matches": 1000, "max_live_per_pub": 5, "pub_pps": 1000, "pub_burst": 2000, "pub_bps": 1000000, "register_per_ip_hour": 1000000, "idle_timeout_s": 5,
           "max_viewers_per_ip": 100000, "max_viewers": 100000, "ip_pps": 1e6, "ip_burst": 1e6, "log_level": "WARNING"}
    json.dump(cfg, open(tmp + "/c.json", "w"))
    srv = subprocess.Popen([sys.executable, "-I", os.path.join(HERE, "spectate_server", "spectate_server.py"), "serve", "--config", tmp + "/c.json"])
    ps = psutil.Process(srv.pid)
    import socket
    for _ in range(100):
        try: socket.create_connection(("127.0.0.1", http), 0.2).close(); break
        except OSError: time.sleep(0.1)       # startup only
    ms = [FP.gen_match(1000 + i, 1 + i % 9, a.seconds) for i in range(a.matches)]
    keys = ["%016x" % m["mid"] for m in ms]
    q = mp.Queue()
    per = a.viewers // a.procs
    ws_ = [mp.Process(target=viewer_worker, args=(http, keys, per, a.seconds, q, i, a.compat)) for i in range(a.procs)]
    for w in ws_: w.start()
    peak = [0]
    async def run():
        async def mon():
            while True:
                peak[0] = max(peak[0], ps.memory_info().rss); await asyncio.sleep(0.5)
        mt = asyncio.ensure_future(mon())
        async def window():
            await asyncio.sleep(7)                  # publishers + viewers are up; measure from here
            return json.load(urllib.request.urlopen("http://127.0.0.1:%d/metrics" % http)), ps.cpu_times(), time.time()
        wt = asyncio.ensure_future(window())
        await FP.run_publishers(("127.0.0.1", udp), ms, speed=1.0, http="http://127.0.0.1:%d" % http)
        mt.cancel()
        return await wt
    m0, c0, t0 = asyncio.run(run())
    c1, t1 = ps.cpu_times(), time.time()
    m1 = json.load(urllib.request.urlopen("http://127.0.0.1:%d/metrics" % http))
    live_viewers = m1["viewers"]
    cpu = ((c1.user + c1.system) - (c0.user + c0.system)) / (t1 - t0) * 100
    tot = {"msgs": 0, "bytes": 0, "keys": 0, "err": 0}
    for _ in ws_:
        for k, v in q.get(timeout=a.seconds + 60).items(): tot[k] += v
    for w in ws_: w.join(5)
    el = t1 - t0
    print(json.dumps({
        "matches": a.matches, "viewers_connected": m0["viewers"], "seconds": round(el, 1),
        "server_cpu_pct_of_one_core": round(cpu, 1), "server_peak_rss_MB": round(peak[0] / 1048576, 1),
        "ingest_pkts_per_s": round((m1["rx_pkts"] - m0["rx_pkts"]) / el), "ingest_kbit_s": round((m1["rx_bytes"] - m0["rx_bytes"]) * 8 / el / 1000, 1),
        "egress_msgs_per_s": round((m1["tx_msgs"] - m0["tx_msgs"]) / el), "egress_Mbit_s": round((m1["tx_bytes"] - m0["tx_bytes"]) * 8 / el / 1e6, 2),
        "per_viewer_kbit_s": round((m1["tx_bytes"] - m0["tx_bytes"]) * 8 / el / 1000 / max(1, m0["viewers"]), 1),
        "client_msgs": tot["msgs"], "client_errors": tot["err"], "bad": m1["bad"], "rate_drop": m1["rate_drop"], "slow_kicked": m1["slow_kicked"],
        "stored_matches": m1["stored"]}, indent=1))
    srv.terminate(); srv.wait(10)


if __name__ == "__main__":
    main()
