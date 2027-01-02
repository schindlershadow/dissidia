// A fighter added by a mod: his look goes by the NAME (his id differs per install, statistics use the server's id >= 1000 + `char_names`), his HP attacks by the stream's flag.
//   node tests/s32_added_fighter.mjs        pictures: shots/added_*.png
import fs from 'node:fs';
import * as P from '../src/protocol.js';
import { MoveFxPlayer } from '../src/fx/movefx.js';
import { STANDINS } from '../src/view3d/standin_data.js';
import { start, page, shot } from './lib.mjs';
let fail = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fail++; };

// ---- names and keys
const two = (id, n) => P.fromWireMatch({ id: 'x' + n, mode: 1, fighters: [{ fid: 0, char: id, char_name: n }, { fid: 1, char: 13 }] });
const a = two(35, 'NOCTIS'), b = two(35, 'Goofy'), c = two(41, 'Noctis');
ok(P.charKey(35) === null && P.charKey(35, a.fighters[0].charName) === 'noctis' && P.charKey(41) === 'noctis' && P.charKey(13) === 13 && P.charKey(23) === null, 'the key goes by name: one id with two names has none, another id with the same name has it');
ok(['constructor', '__proto__', 'toString'].every((n, i) => { two(50 + i, n); return P.charKey(50 + i) === null; }), 'a name from a stranger only ever finds a table entry');
const close = P.nameScope(b); ok(P.charKey(35) === null, 'in the match where 35 is somebody else'); close();
ok([...P.ADDED.keys()].every((k) => STANDINS[k] && k === k.toLowerCase() && ['', '-face'].every((s) => fs.existsSync(new URL(`../public/fighters/${k}${s}.webp`, import.meta.url)))), 'every added fighter has a figure and both pictures');
const home = fs.readFileSync(new URL('../../../psprecomp/tools/spectate_server/deploy/homepage/index.html', import.meta.url), 'utf8');
ok([...P.ADDED.keys()].every((k) => home.includes(`'${k}'`) && fs.existsSync(new URL(`../../../psprecomp/tools/spectate_server/deploy/homepage/fighters/${k}.webp`, import.meta.url))), 'the homepage knows them too');

// ---- the HP flag
const tick = (s, fl) => ({ t: 1, f: [{ i: 0, x: 0, y: 0, z: 0, yaw: 0, s, mo: 5, mt: 0, hp: 100, brv: 10, fl, tg: 1 }, { i: 1, x: 2, y: 0, z: 0, yaw: 0, s, mo: 5, mt: 0, hp: 100, brv: 10, fl: 0, tg: 0 }] });
const kinds = (m, fr) => fr.fighters.map((f, i) => P.attackKind(f.script, true, P.hpFlag(m.fighters[i].charId, f))).join();
ok(kinds(c, P.fromWireTick(tick(12345, 32768), c)) === 'hp,brv' && kinds(c, P.fromWireTick(tick(10075, 0), c)) === 'brv,hp', 'an added fighter: the flag alone decides; a retail one: the script id');
const rep = (...fl) => P.parseReplay({ format: P.REPLAY_FORMAT, match: { id: 'r', fighters: [{ fid: 0, char: 41, char_name: 'Noctis' }, { fid: 1, char: 13 }] }, frames: fl.map((x) => tick(10075, x)) });
{ const old = rep(0, 0), neu = rep(0, 32768); ok(kinds(old.match, old.frames[0]) === 'hp,hp' && kinds(neu.match, neu.frames[0]) === 'brv,hp', 'a replay from before the flag keeps the script ranges');
  const again = P.parseReplay(JSON.parse(P.serialiseReplay(neu.match, neu.frames))); ok(again.frames[1].fighters[0].hpAtk === true && !again.frames[0].fighters[0].hpAtk, 'a saved replay keeps the flag'); }
{ const fx = new MoveFxPlayer(c); fx.frame({ ...P.fromWireTick(tick(12345, 32768), c), ents: [] }, () => ({ x: 0, y: 0, z: 0 })); ok(fx.st[0].inst.hp === true && fx.st[1].inst.hp === false, 'the move effects use it'); }

// ---- the pages: the mock server's answers with Cloud turned into Noctis the way the real server sends him (id 35 or 36 in a match, 1000 in the statistics)
const env = await start({ art: true });
const X = 13, hdr = (m) => { const id = 35 + (parseInt(String(m.id).slice(1), 10) % 2); for (const f of m.fighters) if (f.char_id === X) { f.char_id = id; f.char_name = 'Noctis'; } else if (f.char_id === 14) { f.char_id = 71 - id; f.char_name = 'Goofy'; } return m; };
const keys = (o) => Object.fromEntries(Object.entries(o || {}).map(([k, v]) => [k.replace(/^13(?=:|$)/, '1000'), v]));
const stat = (p) => { if (p.chars) p.chars = keys(p.chars); if (p.costumes) p.costumes = keys(p.costumes); if (p.top_costume && p.top_costume.char === X) p.top_costume.char = 1000; if (p.top_chars) p.top_chars = p.top_chars.map((x) => (x === X ? 1000 : x)); return p; };
let asked = '';
const serve = async (r) => {
  const u = new URL(r.request().url()); if (u.searchParams.get('char') === '1000') { asked = '1000'; u.searchParams.set('char', String(X)); }
  const res = await r.fetch({ url: u.href }), j = await res.json();
  if (j.players) j.players.forEach(stat); if (j.chars && !Array.isArray(j.chars)) { stat(j); for (const q of j.rivals || []) q.players.forEach(stat); }
  if (Array.isArray(j.chars)) j.chars = j.chars.map((x) => (x === X ? 1000 : x)); for (const q of Array.isArray(j.rivals) ? j.rivals : []) q.players.forEach(stat);
  for (const m of [...(j.matches || []), ...(j.recent || [])]) hdr(m); if (j.match && j.match.fighters) hdr(j.match); if (j.fighters) hdr(j);
  return r.fulfill({ response: res, json: { ...j, char_names: { 1000: 'Noctis' } } });
};
try {
  const p = await page(env, { w: 2400, h: 1000 });   // (the background picture needs a wide window)
  await p.route(/\/api\/(?!live)/, serve);
  await p.goto(env.url + '#/history'); await p.waitForSelector('select[aria-label="Character"] option[value="1000"]', { state: 'attached' });
  ok(await p.$eval('select[aria-label="Character"] option[value="1000"]', (e) => e.textContent) === 'Noctis', 'the filter names him');
  await p.selectOption('select[aria-label="Character"]', '1000'); await p.waitForSelector('.bg-art img[src*="fighters/noctis.webp"]', { state: 'attached' });
  await p.waitForFunction(() => { const r = [...document.querySelectorAll('.hrow')]; return r.length && r.every((e) => [...e.querySelectorAll('.side span')].some((s) => s.textContent.startsWith('Noctis') && s.querySelector('.ci canvas'))); });
  ok(asked === '1000', 'every row of the filtered list shows his name and face, the page his picture'); await p.waitForFunction(() => document.querySelector('.bg-art img').naturalWidth > 0); await shot(p, 'added_history');
  const href = await p.$$eval('.hrow', (l) => (l.find((e) => e.textContent.includes('1 vs 1')) || l[0]).getAttribute('href'));

  const list = await (await fetch(`http://127.0.0.1:${env.mockPort}/api/players?limit=100`)).json(), pl = list.players.find((x) => x.top_costume && x.top_costume.char === X) || list.players.find((x) => x.chars[X]);
  if (pl.top_costume.char !== X) { const t = pl.top_costume.char; await p.route(/\/api\/players\//, async (r) => { const res = await r.fetch(), j = await res.json(); j.top_costume.char = X; j.chars[X] = j.chars[t] + 1; stat(j); j.recent.forEach(hdr); r.fulfill({ response: res, json: { ...j, char_names: { 1000: 'Noctis' } } }); }); }
  await p.goto(env.url + '#/player/' + encodeURIComponent(pl.id)); await p.waitForSelector('#hero[data-models="standin"]', { timeout: 60000 });
  ok((await p.$eval('.hero-caption', (e) => e.textContent)).startsWith('Plays Noctis'), 'the player page: ' + await p.$eval('.hero-caption', (e) => e.textContent));
  ok(!(await p.$eval('body', (e) => e.innerText)).includes('Modded fighter'), 'no nameless fighter on it'); await p.evaluate(() => new Promise((r) => setTimeout(r, 1200))); await shot(p, 'added_player');

  await p.setViewportSize({ width: 1360, height: 860 });
  await p.route(/\/api\/players\?/, async (r) => { const res = await r.fetch(), j = await res.json(); j.players.slice(0, 3).forEach((x, i) => { x.top_costume = { char: 1000, costume: i + 1 }; x.chars = { 1000: 9 }; }); r.fulfill({ response: res, json: { ...j, char_names: { 1000: 'Noctis' } } }); });
  await p.goto(env.url + '#/players'); await p.waitForSelector('#podium[data-models="standin"]', { timeout: 60000 }); await p.evaluate(() => new Promise((r) => setTimeout(r, 1500))); await shot(p, 'added_podium');
  ok((await p.$eval('.prow .pr-plays', (e) => e.textContent)).includes('Noctis'), 'the list and the podium');

  await p.goto(env.url + href); await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 90000 });
  await p.waitForFunction(() => { const v = window.__spectator.view; return v && v.viewer.fighters.every((f) => f.rig) && v.session.clock > 3; }, null, { timeout: 90000 });
  const rigs = await p.evaluate(async () => { const D = await import('/src/view3d/standin_data.js'); return window.__spectator.view.viewer.fighters.map((f) => [f.f.charName || f.f.charId, f.rig.tpl.def === D.STANDINS.noctis, f.rig.body]); });
  ok(rigs.some((r) => r[0] === 'Noctis') && rigs.every((r) => (r[0] === 'Noctis') === r[1]) && rigs.every((r) => r[0] !== 'Goofy' || r[2] === 'generic'), 'the match: he has his figure, nobody else has it ' + JSON.stringify(rigs));
  await p.waitForFunction(() => [...document.querySelectorAll('.mono-c .ci')].some((e) => /^3[56]$/.test(e.dataset.char) && e.querySelector('canvas'))); ok(true, 'his face is in the HUD'); await shot(p, 'added_match');
  await p.click('button:has-text("2D map")'); await p.waitForSelector('.stage[data-viewer="2d"]'); await p.evaluate(() => new Promise((r) => setTimeout(r, 600))); await shot(p, 'added_match2d');
  { const e = p.errs.filter((x) => x.startsWith('pageerror')); ok(!e.length, 'no errors ' + e.slice(0, 3)); }
} finally { await env.stop(); }
process.exit(fail ? 1 : 0);
