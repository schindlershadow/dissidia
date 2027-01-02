// A viewer who drops as a match ends, a slow replay download, an open tab after a site update, a one-time link somebody else sent.
import http from 'node:http';
let fails = 0; const ok = (c, m) => { if (!c) fails++; console.log(c ? 'ok  ' : 'FAIL', m); };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

/* a DOM just big enough for the page code */
class El {
  constructor(tag) { this.tag = tag; this.nodeType = 1; this.kids = []; this.attrs = {}; this.on = {}; this.style = { setProperty() {} }; this.dataset = {}; this.classList = { add() {}, remove() {}, toggle() {} }; }
  setAttribute(k, v) { this.attrs[k] = v; }
  addEventListener(k, f) { this.on[k] = f; }
  removeEventListener() {}
  append(...k) { this.kids.push(...k); }
  prepend(...k) { this.kids.unshift(...k); }
  replaceChildren(...k) { this.kids = k; }
  querySelector() { return null; }
  querySelectorAll() { return []; }
  remove() {} focus() {}
  text() { return this.kids.map((k) => (k.text ? k.text() : '')).join(' '); }
  find(id) { if (this.attrs.id === id) return this; for (const k of this.kids) { const f = k.find && k.find(id); if (f) return f; } return null; }
}
const store = () => { const m = new Map(); return { getItem: (k) => m.get(k) ?? null, setItem: (k, v) => m.set(k, String(v)), removeItem: (k) => m.delete(k) }; };
let reloads = 0;
globalThis.document = { createElement: (t) => new El(t), createElementNS: (n, t) => new El(t), createTextNode: (t) => ({ nodeType: 3, text: () => String(t) }), body: new El('body'), documentElement: new El('html'), head: new El('head'), addEventListener() {}, querySelector: () => null, title: '' };
globalThis.window = globalThis; globalThis.localStorage = store(); globalThis.sessionStorage = store(); localStorage.setItem('dissidia-art', 'off');
globalThis.addEventListener = () => {}; globalThis.removeEventListener = () => {}; globalThis.matchMedia = () => ({ matches: false, addEventListener() {} });
globalThis.location = { protocol: 'http:', host: 'x', hash: '#/me', search: '', origin: 'http://x', pathname: '/', reload: () => { reloads++; } };
globalThis.history = { replaceState() {}, state: null };
const P = await import('../src/protocol.js');

/* 1. the match is over while the viewer reconnects: the server closes with 4404 */
{
  const made = []; let mode = 'gone';
  globalThis.WebSocket = class { constructor() { made.push(Date.now()); setTimeout(() => { this.onopen && this.onopen(); this.onclose && this.onclose({ code: mode === 'gone' ? 4404 : 1006 }); }, 1); } close() {} };
  const seen = []; let stop = P.subscribeLive('m', (m) => seen.push(m.type + (m.state || '')));
  await sleep(3400); stop();
  ok(made.length <= 3, 'a match that is gone is asked for less and less often: ' + made.length + ' times in 3.4 s');
  ok(seen.includes('gone'), 'the page is told that the server does not have the match');
  mode = 'drop'; made.length = 0; seen.length = 0; stop = P.subscribeLive('m', (m) => seen.push(m.type));
  await sleep(700); stop(); ok(made.length === 2 && !seen.includes('gone'), 'an ordinary drop still reconnects');
}

/* 2. a slow download goes on as long as data arrives; a silent one stops */
{
  const srv = http.createServer((q, r) => {
    const body = JSON.stringify({ id: 'x', total: 0, matches: [], pad: 'y'.repeat(100) }); let i = 0;
    if (/players/.test(q.url)) { r.write(body.slice(0, 5)); return; }
    const t = setInterval(() => { if (i >= 10) { clearInterval(t); return r.end(); } r.write(body.slice(i * body.length / 10 | 0, (i + 1) * body.length / 10 | 0)); i++; }, 60);
  });
  await new Promise((r) => srv.listen(0, '127.0.0.1', r)); const base = P.API.base; P.API.base = 'http://127.0.0.1:' + srv.address().port; P.API.quiet = 250;
  ok(await P.listHistory().then((r) => r.total === 0, (e) => { console.log('   ', e.message); return false; }), 'a download longer than the limit opens while data keeps coming');
  const t0 = Date.now(), silent = await Promise.race([P.listPlayers().then(() => 'done', (e) => e.message), sleep(1500).then(() => 'hangs')]);
  ok(silent === 'The server did not answer in time' && Date.now() - t0 < 1000, 'a silent server is given up on: ' + silent);
  srv.closeAllConnections(); srv.close(); P.API.base = base;
}

/* 3. the tab is older than the site: a part of the page is gone from the server */
{
  const { loadPart } = await import('../src/loadpart.js').catch(() => ({ loadPart: (f) => f() }));
  const lost = () => Promise.reject(new TypeError('Failed to fetch dynamically imported module'));
  let r = await Promise.race([loadPart(lost).then(() => 'loaded', (e) => 'error'), sleep(50).then(() => 'waits')]);
  ok(r === 'waits' && reloads === 1, 'the page is loaded again once: ' + r + ', ' + reloads);
  r = await Promise.race([loadPart(lost).then(() => 'loaded', (e) => 'error'), sleep(50).then(() => 'waits')]);
  ok(r === 'error' && reloads === 1, 'but not again and again: the page gets the error and can show it');
  ok((await loadPart(async () => 7)) === 7, 'a part that loads is passed on');
  const main = (await import('node:fs')).readFileSync(new URL('../src/main.js', import.meta.url), 'utf8');
  ok(!/r\) => import\(/.test(main), 'main.js loads its pages through it');
}

/* 4. a one-time link signs in only after the viewer says so */
{
  const calls = []; globalThis.fetch = async (u, o = {}) => { calls.push((o.method || 'GET') + ' ' + u); return { ok: false, status: 401, json: async () => ({ error: 'not_signed_in' }) }; };
  const { mePage } = await import('../src/ui/me.js'); const root = new El('main');
  mePage(root, new URLSearchParams('code=AAAAA-BBBBB')); await sleep(30);
  ok(!calls.some((c) => /POST .*api\/session/.test(c)), 'opening the link signs nobody in: ' + calls.join(', '));
  const go = root.find('me-signin-now'); ok(go, 'the page asks first');
  if (go) { go.on.click(); await sleep(30); ok(calls.some((c) => /POST .*api\/session/.test(c)), 'a yes signs in'); }
}
process.exit(fails ? 1 : 0);
