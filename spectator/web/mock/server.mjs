// Mock spectator server: live WebSocket + REST history from the synthetic simulator (mock/sim.js). Dev only.
//   node mock/server.mjs [port]      (default 8787; vite proxies /api and /ws to it)
// Speaks the draft browser API described at the top of src/protocol.js: spec-shaped match headers and per-tick JSON (SPECTATOR_PROTOCOL section 9).
import http from 'node:http';
import { WebSocketServer } from 'ws';
import { simulate, makeInfo, createSim, header, FPS } from './sim.js';
import { toWireTick, fromWireMatch } from '../src/protocol.js';

const PORT = +(process.argv[2] || process.env.PORT || 8787);
const MODES = ['duel', 'tag2', 'ffa', 'tag3', 'group', 'party'];

/* history: pre-simulated, summary kept, frames regenerated from the seed on request */
const history = [];
const now = Date.now();
for (let i = 0; i < 90; i++) {
  const seed = 1000 + i * 17, mode = MODES[(i * 5 + (i >> 2)) % MODES.length];
  const opts = { id: 'h' + (90 - i), seed, mode, length: 150 + (i % 4) * 60, startedAt: now - (i + 1) * 47 * 60e3 - (i % 7) * 3e5, teams: mode === 'ffa' && i % 3 === 0 ? [0, 0, 1, 2] : undefined };
  const m = simulate(opts);
  history.push({ opts, info: { ...m.info, live: false } });
}
const find = (id) => history.find((h) => h.info.id === id);

/* live matches */
let nextId = 1;
const live = [];
const gone = new Map();      // finished live ids -> stored in history or not (test hooks make both cases)
let historyMode = 'normal';  // test hook: 'empty' | 'error'
function startLive(k) {
  const mode = MODES[k % MODES.length], seed = 7000 + nextId * 31, id = 'L' + nextId++;
  const info = makeInfo({ id, seed, mode, length: 300, live: true, viewers: 2 + (k * 3) % 11, startedAt: Date.now() });
  live.push({ info, sim: createSim(info, seed), frames: [], subs: new Set(), last: null, endedAt: 0, seed, mode, model: fromWireMatch(header(info)) });
}
for (let k = 0; k < 6; k++) startLive(k);
setInterval(() => {
  for (const m of [...live]) {
    if (m.sim.over) {
      if (!m.endedAt) { m.endedAt = Date.now(); const res = m.noResult ? { winner_team: 255, end_kind: 0, end_tick: m.frames.length, fighters: [] } : header({ ...m.info, result: m.sim.result, endedAt: 1, duration: m.frames.length / FPS }).result; for (const ws of m.subs) ws.send(JSON.stringify({ type: 'end', result: res })); }
      else if (Date.now() - m.endedAt > (m.quick ? 1500 : 12000)) {
        const info = { ...m.info, live: false, endedAt: Date.now(), duration: m.frames.length / FPS, result: m.sim.result };
        if (!m.noStore) history.unshift({ opts: { id: info.id, seed: m.seed, mode: m.mode, length: 300, startedAt: info.startedAt }, info, frames: m.frames });
        gone.set(info.id, !m.noStore);
        live.splice(live.indexOf(m), 1); for (const ws of m.subs) ws.close(); if (!m.quick) startLive(+m.info.id.slice(1));
      }
      continue;
    }
    const fr = m.sim.step(); m.frames.push(fr); m.last = fr;
    if (m.subs.size) { const msg = JSON.stringify(toWireTick(fr, m.model, m.info.id)); for (const ws of m.subs) ws.send(msg); }
  }
}, 1000 / FPS);
const snapOf = (m) => (m.last ? { timer: m.last.timer, fighters: m.last.fighters.map((s) => ({ hp: Math.round(s.hp), brv: Math.round(s.brv), ko: s.ko, out: s.out, ex: s.exMode })) } : null);
const liveList = () => live.map((m) => ({ ...header(m.info), viewers: m.subs.size + 2 + (m.info.viewers % 5), snap: snapOf(m), elapsed: m.frames.length / FPS }));

const playerIndex = () => {
  const map = new Map();
  for (const h of history) for (const f of h.info.fighters) if (f.human && f.player) {
    const p = map.get(f.player) || { name: f.player, matches: 0, wins: 0, chars: {}, last: 0 };
    p.matches++; if (h.info.result && h.info.result.winner === f.team) p.wins++; p.chars[f.char] = (p.chars[f.char] || 0) + 1; p.last = Math.max(p.last, h.info.startedAt); map.set(f.player, p);
  }
  return map;
};

const json = (res, code, obj) => { res.writeHead(code, { 'content-type': 'application/json', 'access-control-allow-origin': '*' }); res.end(JSON.stringify(obj)); };
const server = http.createServer((req, res) => {
  const u = new URL(req.url, 'http://x'), p = u.pathname, q = u.searchParams;
  if (req.method === 'OPTIONS') { res.writeHead(204, { 'access-control-allow-origin': '*' }); return res.end(); }
  if (p === '/__test/start' && req.method === 'POST') { startLive(live.length + nextId); return json(res, 200, { id: live[live.length - 1].info.id }); }   // test hook: a new match begins
  if (p === '/__test/finish' && req.method === 'POST') {   // test hook: run a live match to its end now (store=0: not saved, result=0: no RESULT received)
    const lm = live.find((x) => x.info.id === q.get('id')); if (!lm) return json(res, 404, { error: 'no such live match' });
    lm.quick = true; lm.noStore = q.get('store') === '0'; lm.noResult = q.get('result') === '0';
    while (!lm.sim.over && lm.frames.length < 20000) { const fr = lm.sim.step(); lm.frames.push(fr); lm.last = fr; for (const ws of lm.subs) ws.send(JSON.stringify(toWireTick(fr, lm.model, lm.info.id))); }
    return json(res, 200, { ok: true });
  }
  if (p === '/__test/history' && req.method === 'POST') { historyMode = q.get('mode') || 'normal'; return json(res, 200, { ok: true }); }
  let ls = p.match(/^\/api\/live\/([^/]+)$/);
  if (ls) {
    const id = decodeURIComponent(ls[1]), lm = live.find((x) => x.info.id === id);
    if (lm && !lm.endedAt) return json(res, 200, { state: 'live', id });
    const h = find(id); if (h) return json(res, 200, { state: 'finished', stored: true, id, match: { ...header(h.info), duration: h.info.duration } });
    if (gone.has(id) || lm) return json(res, 410, { state: 'ended', stored: false, error: 'ended_not_saved' });
    return json(res, 404, { state: 'unknown', error: 'not_found' });
  }
  if (p === '/api/live') return json(res, 200, { matches: liveList() });
  if (p === '/api/matches') {
    if (historyMode === 'error') return json(res, 500, { error: 'boom' });
    if (historyMode === 'empty') return json(res, 200, { total: 0, matches: [] });
    let list = history.map((h) => h.info);
    const mode = q.get('mode'), ch = q.get('char'), pl = (q.get('player') || '').toLowerCase(), stage = q.get('stage');
    if (mode) list = list.filter((m) => m.mode === mode);
    if (ch) list = list.filter((m) => m.fighters.some((f) => f.char === +ch));
    if (pl) list = list.filter((m) => m.fighters.some((f) => f.player.toLowerCase().includes(pl)));
    if (stage) list = list.filter((m) => m.stage === +stage);
    if (q.get('result') === 'time') list = list.filter((m) => m.result && m.result.reason === 'time');
    if (q.get('sort') === 'long') list = [...list].sort((a, b) => b.duration - a.duration);
    const total = list.length, off = +(q.get('offset') || 0), lim = +(q.get('limit') || 24);
    return json(res, 200, { total, matches: list.slice(off, off + lim).map(header).map((x, i) => ({ ...x, duration: list[off + i].duration })) });
  }
  let m = p.match(/^\/api\/matches\/([^/]+)(\/replay)?$/);
  if (m) {
    const id = decodeURIComponent(m[1]), h = find(id), lm = live.find((x) => x.info.id === id);
    if (!h && !lm) return json(res, 404, { error: 'no such match' });
    const info = h ? h.info : lm.info, hdr = { ...header(info), duration: info.duration };
    if (!m[2]) return json(res, 200, hdr);
    let frames = h ? h.frames : lm.frames;
    if (!frames) { frames = simulate(h.opts).frames; h.frames = frames; }
    const model = fromWireMatch(hdr);
    return json(res, 200, { format: 'dissidia-spectator-replay', version: 1, match: hdr, frames: frames.map((f) => toWireTick(f, model, info.id)) });
  }
  if (p === '/api/players') {
    const f = (q.get('q') || '').toLowerCase();
    return json(res, 200, { players: [...playerIndex().values()].filter((x) => x.name.toLowerCase().includes(f)).sort((a, b) => b.matches - a.matches) });
  }
  m = p.match(/^\/api\/players\/([^/]+)$/);
  if (m) {
    const name = decodeURIComponent(m[1]), pi = playerIndex().get(name);
    if (!pi) return json(res, 404, { error: 'unknown player' });
    const recent = history.map((h) => h.info).filter((x) => x.fighters.some((f) => f.player === name)).slice(0, 12).map((x) => ({ ...header(x), duration: x.duration }));
    return json(res, 200, { ...pi, losses: pi.matches - pi.wins, recent });
  }
  json(res, 404, { error: 'not found' });
});
const wss = new WebSocketServer({ noServer: true });
server.on('upgrade', (req, sock, head) => {
  const p = new URL(req.url, 'http://x').pathname;
  wss.handleUpgrade(req, sock, head, (ws) => {
    const m = p.match(/^\/ws\/live\/([^/]+)$/);
    if (m) {
      const lm = live.find((x) => x.info.id === decodeURIComponent(m[1]));
      if (!lm) return ws.close(4404, 'no such live match');
      ws.send(JSON.stringify({ type: 'info', match: header(lm.info) }));
      for (const fr of lm.frames.slice(-90)) ws.send(JSON.stringify(toWireTick(fr, lm.model, lm.info.id)));    // catch-up: 6 s
      lm.subs.add(ws); ws.on('close', () => lm.subs.delete(ws));
    } else if (p === '/ws/lobby') {
      const send = () => ws.readyState === 1 && ws.send(JSON.stringify({ type: 'lobby', matches: liveList() }));
      send(); const iv = setInterval(send, 1000); ws.on('close', () => clearInterval(iv));
    } else ws.close();
  });
});
server.listen(PORT, () => console.log(`mock spectator server on :${PORT}, ${live.length} live, ${history.length} in history`));
