// Move Studio in a headless Chrome / Chromium, opened the way people open it (file://):  node studio/tests/test_studio.mjs
// CHROME=<path> picks the browser. Needs no game files. Exits 77 when there is no browser.
import { spawn } from 'node:child_process';
import { existsSync, mkdtempSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const STUDIO = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
function findChrome() {
  if (process.env.CHROME) return process.env.CHROME;
  const pw = path.join(homedir(), '.cache/ms-playwright');
  for (const d of existsSync(pw) ? readdirSync(pw) : []) {
    if (!d.startsWith('chromium_headless_shell')) continue;
    for (const s of readdirSync(path.join(pw, d))) { const p = path.join(pw, d, s, 'chrome-headless-shell'); if (existsSync(p)) return p; }
  }
  return ['/usr/bin/google-chrome', '/usr/bin/chromium', '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'].find((p) => existsSync(p));
}
const chrome = findChrome();
if (!chrome) { console.log('SKIP: no Chrome or Chromium'); process.exit(77); }

const tmp = mkdtempSync(path.join(tmpdir(), 'studio-test-'));
const proc = spawn(chrome, ['--headless', '--remote-debugging-port=0', '--no-first-run', '--use-gl=angle', '--use-angle=swiftshader',
  '--enable-unsafe-swiftshader', '--window-size=1500,950', '--user-data-dir=' + path.join(tmp, 'profile'), 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
let failures = 0;
function finish(code) { proc.once('exit', () => { rmSync(tmp, { recursive: true, force: true }); process.exit(code); }); proc.kill(); }
setTimeout(() => { console.log('FAIL: timed out'); finish(1); }, 90000).unref();
const check = (name, got, want) => {
  const ok = JSON.stringify(got) === JSON.stringify(want); if (!ok) failures++;
  console.log((ok ? 'ok   ' : 'FAIL ') + name + (ok ? '' : ': got ' + JSON.stringify(got) + ', want ' + JSON.stringify(want)));
};

const wsUrl = await new Promise((res) => { let b = ''; proc.stderr.on('data', (x) => { b += x; const m = b.match(/ws:\/\/\S+/); if (m) res(m[0]); }); });
const ws = new WebSocket(wsUrl); await new Promise((r) => { ws.onopen = r; });
let id = 0; const waiting = new Map(), errors = [];
ws.onmessage = (e) => {
  const m = JSON.parse(e.data);
  if (m.id) { waiting.get(m.id)(m); waiting.delete(m.id); }
  else if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
  else if (m.method === 'Log.entryAdded' && /Security Policy|TrustedHTML|Trusted Type/.test(m.params.entry.text)) errors.push(m.params.entry.text);
};
const send = (method, params = {}, sessionId) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params, sessionId })); });
const { result: { targetId } } = await send('Target.createTarget', { url: 'about:blank' });
const { result: { sessionId } } = await send('Target.attachToTarget', { targetId, flatten: true });
for (const d of ['Runtime', 'Log', 'Page']) await send(d + '.enable', {}, sessionId);
const run = async (fn, ...args) => {
  const r = (await send('Runtime.evaluate', { expression: `(${fn})(...${JSON.stringify(args)})`, awaitPromise: true, returnByValue: true }, sessionId)).result;
  if (r.exceptionDetails) return 'threw ' + (r.exceptionDetails.exception?.description || r.exceptionDetails.text).split('\n')[0];
  return r.result.value;
};
const url = pathToFileURL(path.join(STUDIO, 'index.html')).href;
await send('Page.navigate', { url }, sessionId);
for (let i = 0; i < 100 && (await run(() => document.readyState === 'complete' && typeof lineupOpen !== 'undefined' || document.readyState)) !== 'complete'; i++) await new Promise((r) => setTimeout(r, 100));
await new Promise((r) => setTimeout(r, 800));

// ---- the page itself
check('the page loads with no error and no blocked resource', errors.splice(0), []);
check('its icons and styles work', await run(() => getComputedStyle(document.querySelector('.ic')).maskImage.startsWith('url("data:') || getComputedStyle(document.querySelector('.ic')).webkitMaskImage.startsWith('url("data:')), true);
check('pictures the Studio makes itself show', await run(async () => {
  const c = document.createElement('canvas'); c.width = c.height = 2; const out = [];
  for (const u of [c.toDataURL(), URL.createObjectURL(await new Promise((r) => c.toBlob(r)))]) out.push(await new Promise((r) => { const i = new Image(); i.onload = () => r(true); i.onerror = () => r(false); i.src = u; }));
  return out;
}), [true, true]);

// ---- text of a mod's files never runs
mkdirSync(path.join(tmp, 'mods')); writeFileSync(path.join(tmp, 'mods', 'x.js'), 'top.EVIL = "script file";');
const evil = '"><img src=x onerror="window.EVIL=1"><b class=evil>';
const html = await run((v) => {                       // the Studio's own functions, given text where a mod's JSON should hold a number
  const out = {};
  const keep = { effects: S.effects, comp: S.comp, boneNames: S.boneNames };
  S.effects = new Map(); S.boneNames = [];
  const live = (h) => { const t = document.createElement('template'); t.innerHTML = h; return !!t.content.querySelector('.evil, img'); };
  const t = (n, f) => { try { out[n] = live(f()); } catch (e) { out[n] = 'threw ' + e.message; } };
  t('effect id', () => effectSelect(v, '', false));
  t('layer start', () => compProjLayerHTML({ name: 'Layer', projectile: 5, start: v, life: 1 }));
  t('layer life', () => compProjLayerHTML({ name: 'Layer', projectile: 5, start: 0, life: v }));
  t('layer projectile', () => compProjLayerHTML({ name: 'Layer', projectile: v, start: 0, life: 1 }));
  Object.assign(S, keep);
  return out;
}, evil);
check('text in number fields stays text', html, { 'effect id': false, 'layer start': false, 'layer life': false, 'layer projectile': false });
check('no way to put markup in the page runs script', await run(async (js) => {
  const d = document.createElement('div'); document.body.append(d);
  const tries = ['<img src=x onerror="window.EVIL=1">', '<svg onload="window.EVIL=1"></svg>', '<iframe src="javascript:top.EVIL=1"></iframe>',
    `<iframe srcdoc="<script src='${js}'></scr` + `ipt>"></iframe>`, `<IFRAME\nsrcdoc="<script src='${js}'></scr` + `ipt>"></IFRAME>`,
    `<object data="${js}"></object><embed src="${js}">`, '<details open ontoggle="window.EVIL=1"><summary>x</summary></details>'];
  for (const h of tries) { d.innerHTML = h; await new Promise((r) => setTimeout(r, 150)); if (window.EVIL) return h; }
  d.innerHTML = ''; d.insertAdjacentHTML('beforeend', tries[3]); await new Promise((r) => setTimeout(r, 300));
  const e = window.EVIL; d.remove(); return e || null;
}, pathToFileURL(path.join(tmp, 'mods', 'x.js')).href), null);
errors.splice(0);
check('ordinary markup is untouched', await run(() => {
  const d = document.createElement('div'); d.innerHTML = '<form><input value="a &lt; b"></form><p title="1 < 2">x</p>'; return [d.querySelector('input').value, d.querySelector('p').title, d.children.length];
}), ['a < b', '1 < 2', 2]);

// ---- a save never silently replaces what another program wrote
const save = (how) => run(async (how) => {
  const p = 'c/moveset/m/actions.json', b = 'c/moveset/m/hurt.bin', e = 'c/moveset/m/fx.effe', enc = (s) => new TextEncoder().encode(s);
  const start = wjText({ a: 1 });
  FS.kind = 'mem'; FS.base = ''; FS.readonly = false; FS.written = new Map(); FS.mem = new Map([[p, start], [b, enc('old')], [e, enc('fx')]]);
  S.readOnly = false; S.rig = { ms: 'c/moveset/m' }; S.charDir = 'c/'; S.char = 'c'; S.modPath = null; S.msDir = 'c/moveset/m';
  S.files = { [p]: { obj: { a: 2 }, text: start, dirty: true }, [b]: { bin: enc('mine'), binOrig: enc('old'), dirty: true } };
  S.effe = { path: e, bytes: enc('fx2'), orig: enc('fx'), dirty: true, pkg: null };
  if (how.outside === 'json') FS.mem.set(p, wjText({ a: 7 }));
  if (how.outside === 'bin') FS.mem.set(b, enc('blender'));
  if (how.outside === 'effe') FS.mem.set(e, enc('other'));
  if (how.outside === 'new') { S.files[p].text = ''; S.files[p].created = true; }
  if (how.outside === 'gone') FS.mem.delete(p);
  let asked = null, over = false;
  const saving = save().finally(() => { over = true; });
  while (!over) {                                     // answer the question when it comes up
    const dlg = document.querySelector('.ui-dlg');
    if (dlg) { asked = dlg.querySelector('.ui-dlg-body').textContent; dlg.querySelector(how.answer ? '[type=submit]' : '.ui-cancel').click(); }
    await new Promise((r) => setTimeout(r, 20));
  }
  await saving;
  const dec = (v) => typeof v === 'string' ? v : v ? new TextDecoder().decode(v) : null;
  const r = { asked: asked === null ? null : /actions\.json|hurt\.bin|fx\.effe/.exec(asked)?.[0] || asked, json: JSON.parse(dec(FS.mem.get(p)) || 'null')?.a ?? null, bin: dec(FS.mem.get(b)), effe: dec(FS.mem.get(e)), dirty: S.files[p].dirty };
  for (const f of Object.values(S.files)) f.dirty = false; S.effe = null;
  return r;
}, how);
check('nothing changed outside: saves without asking', await save({}), { asked: null, json: 2, bin: 'mine', effe: 'fx2', dirty: false });
check('JSON changed outside, answer no: nothing written', await save({ outside: 'json', answer: false }), { asked: 'actions.json', json: 7, bin: 'old', effe: 'fx', dirty: true });
check('JSON changed outside, answer yes: saved', await save({ outside: 'json', answer: true }), { asked: 'actions.json', json: 2, bin: 'mine', effe: 'fx2', dirty: false });
check('binary changed outside', await save({ outside: 'bin', answer: false }), { asked: 'hurt.bin', json: 1, bin: 'blender', effe: 'fx', dirty: true });
check('effect package changed outside', await save({ outside: 'effe', answer: false }), { asked: 'fx.effe', json: 1, bin: 'old', effe: 'other', dirty: true });
check('a new file whose name is taken by now', await save({ outside: 'new', answer: false }), { asked: 'actions.json', json: 1, bin: 'old', effe: 'fx', dirty: true });
check('a file deleted outside is written again without asking', await save({ outside: 'gone' }), { asked: null, json: 2, bin: 'mine', effe: 'fx2', dirty: false });

// ---- an edit made while a save is writing stays unsaved
check('edits during a save stay unsaved', await run(async () => {
  const p = 'c/moveset/m/actions.json', q = 'c/moveset/m/late.json', b = 'c/moveset/m/hurt.bin', e = 'c/moveset/m/fx.effe', enc = (s) => new TextEncoder().encode(s), start = wjText({ a: 1 });
  FS.kind = 'mem'; FS.base = ''; FS.readonly = false; FS.written = new Map(); FS.mem = new Map([[p, start], [q, start], [b, enc('old')], [e, enc('fx')]]);
  S.readOnly = false; S.rig = { ms: 'c/moveset/m' }; S.charDir = 'c/'; S.char = 'c'; S.modPath = null; S.msDir = 'c/moveset/m';
  S.files = { [p]: { obj: { a: 2 }, text: start, dirty: true }, [q]: { obj: { a: 1 }, text: start, dirty: false }, [b]: { bin: enc('mine'), binOrig: enc('old'), dirty: true } };
  S.effe = { path: e, bytes: enc('fx2'), orig: enc('fx'), dirty: true, pkg: null };
  const real = FS.write; let n = 0;
  FS.write = async function (...a) { const r = await real.apply(this, a); if (!n++) { S.files[p].obj.a = 3; S.files[p].dirty = true; S.files[q].obj.a = 9; S.files[q].dirty = true; } if (a[0] === b) S.files[b].bin[0] = 77; if (a[0] === e) S.effe.bytes = enc('fx3'); return r; };
  try { await save(); } finally { FS.write = real; }
  const r = [p, q, b].map((x) => fileChanged(S.files[x])).concat(S.effe.dirty, dirtyCount());
  for (const f of Object.values(S.files)) f.dirty = false; S.effe = null;
  return r;
}), [true, true, true, true, 4]);

// ---- requests to the Blender add-on carry the key of the mods folder
check('the Blender link gets the folder key', await run(async () => {
  FS.kind = 'mem'; FS.base = ''; const real = window.fetch, out = [];
  window.fetch = async (u) => { out.push(u); return { json: async () => ({}) }; };
  try { FS.mem = new Map([['studio-link.key', 'abc\n']]); await blFetch('open', { mod: 'x y' }); FS.mem = new Map(); await blFetch('job', { id: '7' }); } finally { window.fetch = real; }
  return out;
}), ['http://127.0.0.1:47612/open?mod=x+y&key=abc', 'http://127.0.0.1:47612/job?id=7&key=']);

console.log(failures ? `${failures} FAILURE(S)` : 'all passed');
finish(failures ? 1 : 0);
