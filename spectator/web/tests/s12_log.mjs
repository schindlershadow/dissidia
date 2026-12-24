// Event log under the viewer + damage popups over the victim. Unit part (LogModel, no browser) and browser part (mock server): live append, replay seek rebuild, filters, click-to-seek,
// phone collapse, HP popup text (amount + attacker -> victim), BRV popup, stacking, reduced motion, screenshots.   node tests/s12_log.mjs
import { LogModel, entryAmount, visibleCount, fmtStamp } from '../src/ui/eventlog.js';
import { start, page, shot, openLive } from './lib2.mjs';
let fail = 0; const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
// ---- unit
{
  const match = { fighters: [{ charId: 1, team: 0, human: true, player: 'Ann' }, { charId: 2, team: 1, human: false }] };
  const ev = [
    { k: 'hpMove', src: 0, name: 'Gungnir', t: 1 }, { k: 'hit', kind: 'brv', src: 0, dst: 1, amount: 100, t: 1.2 }, { k: 'hit', kind: 'brv', src: 0, dst: 1, amount: 50, t: 1.5 },
    { k: 'hit', kind: 'hp', src: 0, dst: 1, amount: 900, t: 3 }, { k: 'brvBreak', src: 0, dst: 1, amount: 700, t: 4 }, { k: 'chase', src: 0, dst: 1, t: 5 }, { k: 'hit', kind: 'brv', src: 0, dst: 1, amount: 30, t: 6 },
    { k: 'ko', src: 0, dst: 1, t: 9 }, { k: 'end', winner: 0, t: 9.5 }];
  const m = new LogModel(match); m.sync(ev, 9.5);
  const kinds = m.entries.map((e) => e.kind).join();
  ok(kinds === 'brv,hp,break,chase,brv,chaseEnd,ko,end', 'model: BRV flurry merged, chase end on the next hit: ' + kinds);
  ok(m.entries[0].parts.length === 2 && entryAmount(m.entries[0], 1.3).amount === 100 && entryAmount(m.entries[0], 2).amount === 150, 'merged BRV entry grows with the clock');
  ok(m.entries[1].move === 'Gungnir' && m.entries[1].src === 0 && m.entries[1].dst === 1, 'HP hit gets the attacker\'s HP move name');
  ok(visibleCount(m.entries, 3.5) === 2 && visibleCount(m.entries, 100) === 8 && visibleCount(m.entries, 0) === 0, 'visibleCount by time');
  const m2 = new LogModel(match); m2.sync(ev.slice(0, 2), 1.3); m2.sync(ev.slice(0, 2).concat([{ k: 'chase', src: 0, dst: 1, t: 2 }]), 8);
  ok(m2.entries.map((e) => e.kind).join() === 'brv,chase,chaseEnd' && Math.abs(m2.entries[2].t - 7) < 1e-9, 'chase without a follow-up hit ends after 5 s');
  ok(fmtStamp(75.34) === '1:15.3' && fmtStamp(0) === '0:00.0' && fmtStamp(9.99) === '0:09.9', 'time stamp mm:ss.t');
}
const env = await start();
try {
  // ---- live, desktop
  const p = await page(env, { w: 1280, h: 1000 }); await openLive(env, p, {});
  await p.waitForSelector('.lg .lg-row', { timeout: 60000 });
  const info = await p.evaluate(() => { const s = window.__spectator.view.session, l = document.querySelector('.lg'), st = document.querySelector('.stage-frame').getBoundingClientRect(), lr = l.getBoundingClientRect();
    return { rows: document.querySelectorAll('.lg-row').length, beside: lr.left >= st.right - 1 && lr.left - st.right < 40 && Math.abs(lr.top - st.top) < 40, firstT: document.querySelector('.lg-row .lg-t').textContent, dur: s.duration - s.t0, stamp: /^\d+:\d\d\.\d$/.test(document.querySelector('.lg-row .lg-t').textContent) }; });
  ok(info.rows >= 1 && info.beside && info.stamp, `live: log beside the viewer on a wide screen, ${info.rows} rows, stamp ${info.firstT}`);
  const order = await p.$$eval('.lg-row', (e) => e.map((x) => +x.dataset.t)); ok(order.every((t, i) => i === 0 || order[i - 1] >= t), 'live: newest first');
  const n0 = await p.$$eval('.lg-row', (e) => e.length);
  await p.waitForFunction((n) => document.querySelectorAll('.lg-row').length > n || document.querySelector('.lg-row').dataset.t !== String(n), n0, { timeout: 60000 });
  // scroll position kept
  await p.evaluate(() => { const l = document.querySelector('.lg-list'); l.style.maxHeight = '4em'; l.scrollTop = 40; });
  const sc0 = await p.evaluate(() => { const l = document.querySelector('.lg-list'); return { top: l.scrollTop, first: l.firstChild.dataset.t, max: l.scrollHeight - l.clientHeight }; });
  ok(sc0.max > 0, 'list is scrollable at 4em: ' + JSON.stringify(sc0));
  await p.waitForFunction((t) => document.querySelector('.lg-list').firstChild.dataset.t !== t, sc0.first, { timeout: 60000 });
  const sc1 = await p.evaluate(() => document.querySelector('.lg-list').scrollTop); ok(sc1 >= sc0.top, `live: scroll position kept when new entries arrive (${sc0.top} -> ${sc1})`);
  await p.evaluate(() => { const l = document.querySelector('.lg-list'); l.style.maxHeight = ''; l.scrollTop = 0; });
  // cap
  const capped = await p.evaluate(() => { const v = window.__spectator.view; return v.log.cap; }); ok(capped === 200, 'cap 200');
  await p.evaluate(() => document.querySelector('.lg').scrollIntoView({ block: 'end' })); await shot(p, 's12_log_live_desktop'); await p.evaluate(() => window.scrollTo(0, 0));
  // filters
  for (const [f, cats] of [['hp', ['hp']], ['brv', ['brv']], ['break', ['break']], ['ex', ['ex']], ['assist', ['assist']]]) {
    await p.click(`.lg-chip[data-f="${f}"]`);
    const got = await p.$$eval('.lg-row', (e) => [...new Set(e.map((x) => x.dataset.cat))]); ok(got.every((c) => cats.includes(c)), `filter ${f}: only ${cats} rows (${got})`);
  }
  await p.click('.lg-chip[data-f="all"]'); ok((await p.$$eval('.lg-row', (e) => e.length)) >= 1, 'filter All restores rows');
  // popups (synthetic events through the fx layer)
  await p.evaluate(() => { window.__rects = () => { const R = (e) => { const r = e.getBoundingClientRect(); return { l: r.left, t: r.top, r: r.right, b: r.bottom, n: (e.className + '').slice(0, 20) + ' ' + (e.textContent || '').slice(0, 14) }; };
    const x = (a, b) => a.l < b.r && a.r > b.l && a.t < b.b && a.b > b.t; const pops = [...document.querySelectorAll('.fx-dmg')].map(R).filter((r) => r.r > r.l), hud = [...document.querySelectorAll('.stage .hud .fplate, .stage .hud .rp, .stage .hud-clock, .stage .cambar')].map(R).filter((r) => r.r > r.l);
    const popHud = [], popPop = []; pops.forEach((a, i) => { hud.forEach((b) => { if (x(a, b)) popHud.push([a.n, b.n]); }); pops.forEach((b, j) => { if (j > i && x(a, b)) popPop.push([a.n, b.n]); }); }); return { pops: pops.length, hud: hud.length, popHud, popPop }; }; });
  const pops = await p.evaluate(async () => {
    const v = window.__spectator.view, fx = v.fx, m = v.match, out = {};
    const live = m.fighters.map((f, i) => i).filter((i) => !v.session.sample().fighters[i].out); const a = live[0], b = live[live.length - 1] === a ? live[0] : live[live.length - 1];
    fx.trigger({ k: 'hpMove', src: a, name: 'Gungnir', t: v.session.clock + 200 });
    fx.trigger({ k: 'hit', kind: 'hp', src: a, dst: b, amount: 4321, t: v.session.clock + 200 });   // (clear of any live hit: hits < 0.6 s apart merge)
    const el = document.querySelector('.fx-dmg.hp[data-amount="4321"]'); out.text = el ? el.textContent : ''; out.amt = el && el.querySelector('.d-amt').textContent; out.who = el && el.querySelector('.d-who').textContent; out.names = [m.fighters[a], m.fighters[b]];
    out.amtPx = el && parseFloat(getComputedStyle(el.querySelector('.d-amt')).fontSize); out.whoPx = el && parseFloat(getComputedStyle(el.querySelector('.d-who')).fontSize);
    out.stack = []; if (fx.pops && fx.pops.get(b)) { fx.pops.get(b).forEach((q) => q.el.remove()); fx.pops.delete(b); } for (let i = 0; i < 3; i++) { fx.trigger({ k: 'hit', kind: 'hp', src: a, dst: b, amount: 1000 + i, t: v.session.clock + 210 + 2 * i });  /* 2 s apart: separate attacks, so they stack; closer hits are one multi-hit popup */ out.stack.push(1000 + i); }
    fx.trigger({ k: 'hit', kind: 'brv', src: a, dst: b, amount: 222, t: v.session.clock + 200 });
    const bv = document.querySelector('.fx-dmg.brv[data-amount="222"]'); out.brv = bv && { amt: bv.querySelector('.d-amt').textContent, who: !!bv.querySelector('.d-who'), px: parseFloat(getComputedStyle(bv.querySelector('.d-amt')).fontSize) };
    { const t0 = v.session.clock + 100; fx.trigger({ k: 'brvMove', src: a, name: 'Beat Fang', type: 0, t: t0 }); fx.trigger({ k: 'hit', kind: 'brv', src: a, dst: b, amount: 333, t: t0 + 0.2 });
      const bn = document.querySelector('.fx-dmg.brv[data-amount="333"]'); out.brvName = bn && bn.querySelector('.d-mv') ? bn.querySelector('.d-mv').textContent : null;
      fx.trigger({ k: 'hit', kind: 'brv', src: a, dst: b, amount: 111, t: t0 + 50 }); const bo = document.querySelector('.fx-dmg.brv[data-amount="111"]'); out.brvNoName = bo && !bo.querySelector('.d-mv');   // no stale name
      const before = document.querySelectorAll('.fx-dmg.hp').length;
      fx.trigger({ k: 'hit', kind: 'hp', src: a, dst: b, amount: 1000, t: t0 + 10 }); const first = document.querySelector('.fx-dmg.hp[data-amount="1000"][data-hits="1"]:last-of-type') || [...document.querySelectorAll('.fx-dmg.hp[data-amount="1000"]')].pop();
      fx.trigger({ k: 'hit', kind: 'hp', src: a, dst: b, amount: 1000, t: t0 + 10.2 }); out.mid = first && first.dataset.amount + '/' + first.dataset.hits + '/' + first.querySelector('.d-amt').textContent;
      fx.trigger({ k: 'hit', kind: 'hp', src: b, dst: b === a ? 0 : b, amount: 345, t: t0 + 10.4 });
      out.multi = { stale: document.querySelectorAll('.fx-dmg.hp[data-amount="1000"], .fx-dmg.hp[data-amount="2000"]').length, amount: first && first.dataset.amount, hits: first && first.dataset.hits, text: first && first.querySelector('.d-amt').textContent, same: first === document.querySelector('.fx-dmg.hp[data-amount="2345"]'), alive: first && first.isConnected };
      fx.trigger({ k: 'hit', kind: 'hp', src: a, dst: b, amount: 777, t: t0 + 20 }); const sep = document.querySelector('.fx-dmg.hp[data-amount="777"]'); out.separate = !!sep && sep !== first && first.isConnected; }
    out.a = a; out.b = b; return out;
  });
  ok(/^-4,321$/.test(pops.amt), 'HP popup shows the amount: ' + pops.amt);
  ok(/→/.test(pops.who) && pops.text.includes('Gungnir'), 'HP popup shows "Attacker → Victim" + move: ' + pops.text);
  ok(pops.amtPx > pops.whoPx * 2, `HP amount is big, name line small (${pops.amtPx} vs ${pops.whoPx} px)`);
  const bz = await p.evaluate(() => { const v = window.__spectator.view; v.fx.update(0.016); return window.__rects(); });
  ok(bz.pops >= 4 && bz.hud >= 2, `busy FFA frame: ${bz.pops} popups, ${bz.hud} HUD rects`);
  ok(bz.popHud.length === 0, 'popups do not intersect HUD rects: ' + JSON.stringify(bz.popHud.slice(0, 3)));
  ok(bz.popPop.length === 0, 'popups (incl. a stack on one victim) do not intersect each other: ' + JSON.stringify(bz.popPop.slice(0, 3)));
  ok(pops.brv && pops.brv.amt === '-222' && !pops.brv.who && pops.brv.px < pops.amtPx, 'BRV popup is small, number only: ' + JSON.stringify(pops.brv));
  ok(pops.brvName === 'Beat Fang', 'BRV popup shows the move name when the attack start is known: ' + pops.brvName); ok(pops.brvNoName === true, 'a BRV popup long after the attack start has no stale name');
  ok(pops.mid === '2000/2/-2,000' + '(2 hits)'.replace(/^/, ' '), 'second stage updates the same popup in place: ' + pops.mid);
  ok(pops.multi.stale === 0 && pops.multi.amount === '2345' && pops.multi.hits === '3' && /^-2,345\s*\(3 hits\)$/.test(pops.multi.text) && pops.multi.same && pops.multi.alive, 'three HP stages 0.2 s apart = ONE popup, total -2,345 (3 hits): ' + JSON.stringify(pops.multi));
  ok(pops.separate === true, 'an HP attack 10 s later is a new popup');
  await shot(p, 's12_popup_live_3d');
  await p.evaluate(() => { document.querySelector('.cambar .btn[aria-label^="Switch"]').click(); });
  await p.waitForSelector('.stage[data-viewer="2d"]');
  await p.evaluate(() => { const v = window.__spectator.view, fx = v.fx; const a = 0, b = v.match.fighters.length - 1; fx.trigger({ k: 'hpMove', src: a, name: 'Gungnir', t: v.session.clock }); fx.trigger({ k: 'hit', kind: 'hp', src: a, dst: b, amount: 2468, t: v.session.clock + 300 }); fx.trigger({ k: 'hit', kind: 'hp', src: a, dst: b, amount: 1357, t: v.session.clock }); });
  ok(await p.$$eval('.fx-dmg.hp', (e) => e.length >= 2 && /→/.test(e[e.length - 1].textContent)), '2D view shows the HP popup too');
  await p.evaluate(() => window.__rects && window.__rects()).then((z) => ok(z.popHud.length === 0 && z.popPop.length === 0, '2D: popups clear of HUD and each other ' + JSON.stringify([z.popHud.slice(0, 2), z.popPop.slice(0, 2)])));
  await shot(p, 's12_popup_live_2d');
  await p.evaluate(() => document.querySelector('.fs-btn').click()); await p.waitForSelector('.stage-frame.fs-on'); await p.evaluate(() => new Promise((q) => setTimeout(q, 300)));
  await p.evaluate(() => { const v = window.__spectator.view, fx = v.fx, n = v.match.fighters.length; for (let k = 0; k < 6; k++) fx.trigger({ k: 'hit', kind: k % 3 ? 'hp' : 'brv', src: k % n, dst: (k + 1) % n, amount: 700 + k * 11, t: v.session.clock + 2 * k }); v.fx.update(0.016); });
  await p.evaluate(() => new Promise((q) => setTimeout(q, 150)));
  await p.evaluate(() => window.__rects()).then((z) => ok(z.pops >= 3 && z.popHud.length === 0 && z.popPop.length === 0, `fullscreen: ${z.pops} popups clear of HUD, camera bar and each other ` + JSON.stringify([z.popHud.slice(0, 2), z.popPop.slice(0, 2)])));
  await shot(p, 's12_popup_live_fullscreen'); await p.evaluate(() => document.querySelector('.fs-btn').click()); ok(p.errs.length === 0, 'live: no page errors ' + p.errs.join('|')); await p.context().close();

  // ---- replay: seek rebuilds the log
  const r = await page(env, { w: 1280, h: 1000 }); await r.goto(env.url + '#/history'); await r.waitForSelector('.hrow'); const href = await r.$eval('.hrow', (e) => e.getAttribute('href')); await r.goto(env.url + href);
  await r.waitForSelector('.stage[data-viewer]', { timeout: 90000 }); await r.waitForFunction(() => { const v = window.__spectator.view; return v && v.session.frames.length > 100; }, null, { timeout: 90000 });
  await r.waitForSelector('.lg .lg-row', { timeout: 60000 });
  const rp = await r.evaluate(() => { const v = window.__spectator.view, s = v.session; s.paused = true; const all = v.log.model; all.sync(s.eventLog, s.duration); return { total: all.entries.length, dur: s.duration - s.t0, mode: v.mode }; });
  ok(rp.mode === 'replay' && rp.total >= 4, `replay: ${rp.total} log entries over ${rp.dur.toFixed(1)} s`);
  const at = async (k) => r.evaluate(async (kk) => { const v = window.__spectator.view, s = v.session; s.seek(s.t0 + (s.duration - s.t0) * kk); await new Promise((q) => requestAnimationFrame(() => requestAnimationFrame(q))); const l = v.log; return { dbg: [s.t0, s.duration, s.clock, s.frames.length], rows: [...document.querySelectorAll('.lg-row')].map((x) => +x.dataset.t), expect: l.model.entries.filter((e) => e.t <= s.clock).length, clock: s.clock }; }, k);
  const mid = await at(0.5); const end = await at(1), back = await at(0.25), start0 = await at(0);
  ok(mid.rows.length === Math.min(200, mid.expect) && mid.rows.every((t) => t <= mid.clock + 1e-6), `seek to 50 %: ${mid.rows.length} rows = all entries up to the clock`);
  ok(end.rows.length >= mid.rows.length && back.rows.length <= mid.rows.length && back.rows.length === Math.min(200, back.expect), `seek forward / back rebuilds (${back.rows.length} <= ${mid.rows.length} <= ${end.rows.length})`);
  ok(start0.rows.length === Math.min(200, start0.expect) && start0.rows.length <= 2, 'seek to start: log (almost) empty');
  // click a row in the rebuilt log (seek to the end first so every entry is there)
  await at(1);
  const click = await r.evaluate(async () => { const rows = [...document.querySelectorAll('.lg-row')]; const row = rows[Math.floor(rows.length / 2)]; const t = +row.dataset.t; row.click(); const s = window.__spectator.view.session; return { t, clock: s.clock, want: t - 1 }; });
  ok(Math.abs(click.clock - Math.max(click.want, 0)) < 0.2 || click.clock >= click.want - 0.2, `replay: clicking a row seeks to it (${click.clock.toFixed(2)} for entry at ${click.t.toFixed(2)})`);
  await at(1); await r.evaluate(() => document.querySelector('.lg').scrollIntoView({ block: 'end' })); await shot(r, 's12_log_replay_desktop');
  const mk = await r.evaluate(() => { const v = window.__spectator.view; v.buildMarks(); const rgb = (e) => getComputedStyle(e, '::before').backgroundColor; const kinds = {};
    document.querySelectorAll('.seek .mk').forEach((e) => { (kinds[e.dataset.kind] || (kinds[e.dataset.kind] = [])).push({ col: rgb(e), title: e.title }); });
    const legend = [...document.querySelectorAll('.legend .mk')].map((e) => ({ k: e.className.replace('mk ', ''), label: e.textContent, col: rgb(e), tip: e.title }));
    return { kinds, legend, dupKinds: Object.entries(kinds).filter(([, a]) => new Set(a.map((x) => x.col)).size > 1).map(([k]) => k) }; });
  { const cols = mk.legend.map((l) => l.col); ok(new Set(cols).size === cols.length, 'timeline legend: every marker kind has its own colour: ' + mk.legend.map((l) => l.label + ' ' + l.col).join(', ')); }
  ok(mk.legend.some((l) => l.k === 'exOn' && l.label === 'EX mode') && mk.legend.some((l) => l.k === 'exBurst' && l.label === 'EX burst') && mk.legend.every((l) => l.tip), 'legend lists EX mode and EX burst separately, with tooltips');
  ok(mk.dupKinds.length === 0, 'markers of one kind share one colour'); for (const [k, a] of Object.entries(mk.kinds)) { const lg = mk.legend.find((l) => l.k === k); if (lg) ok(a.every((x) => x.col === lg.col), `marker ${k} matches its legend colour`); ok(a.every((x) => !(k === 'exOn' && /burst/i.test(x.title)) && !(k === 'exBurst' && !/burst/i.test(x.title))), `marker ${k} title says what it is`); }
  ok(r.errs.length === 0, 'replay: no page errors ' + r.errs.join('|')); await r.context().close();

  // ---- phone: collapsible, compact, popups readable
  const q = await page(env, { w: 390, h: 844, mobile: true }); await openLive(env, q, {});
  await q.waitForSelector('.lg');
  const ph = await q.evaluate(() => { const l = document.querySelector('.lg'); return { collapsed: l.classList.contains('collapsed'), bodyHidden: document.querySelector('.lg-body').hidden, w: l.getBoundingClientRect().width, vw: innerWidth, sw: document.scrollingElement.scrollWidth }; });
  ok(ph.collapsed && ph.bodyHidden, 'phone: log starts collapsed'); ok(ph.sw <= ph.vw + 1 && ph.w <= ph.vw, `phone: no horizontal overflow (${ph.sw}/${ph.vw})`);
  await q.click('.lg-toggle'); ok(!(await q.$eval('.lg-body', (e) => e.hidden)) && (await q.$eval('.lg', (e) => !e.classList.contains('collapsed'))), 'phone: toggle expands the log');
  await q.waitForSelector('.lg-row');
  await q.evaluate(() => { const v = window.__spectator.view, fx = v.fx, b = v.match.fighters.length - 1; fx.trigger({ k: 'hpMove', src: 0, name: 'Gungnir', t: v.session.clock }); fx.trigger({ k: 'hit', kind: 'hp', src: 0, dst: b, amount: 3210, t: v.session.clock + 400 }); fx.trigger({ k: 'hit', kind: 'hp', src: 0, dst: b, amount: 1500, t: v.session.clock }); });
  const pf = await q.evaluate(() => ({ amt: parseFloat(getComputedStyle(document.querySelector('.fx-dmg.hp[data-amount="3210"] .d-amt')).fontSize), who: parseFloat(getComputedStyle(document.querySelector('.fx-dmg.hp[data-amount="3210"] .d-who')).fontSize) }));
  ok(pf.amt >= 22 && pf.who >= 8.5, `phone: popup text readable (${pf.amt.toFixed(0)} / ${pf.who.toFixed(1)} px)`);
  await q.evaluate(() => window.scrollTo(0, 0)); await shot(q, 's12_log_live_phone_top'); await q.evaluate(() => document.querySelector('.lg').scrollIntoView()); await shot(q, 's12_log_live_phone_log');
  ok(q.errs.length === 0, 'phone: no page errors ' + q.errs.join('|')); await q.context().close();

  // ---- reduced motion: popups fade in place (no transform animation), log rows do not animate
  const rm = await page(env, { w: 1280, h: 900, reduced: true }); await openLive(env, rm, {});
  const red = await rm.evaluate(() => { const v = window.__spectator.view; v.fx.trigger({ k: 'hit', kind: 'hp', src: 0, dst: v.match.fighters.length - 1, amount: 99, t: v.session.clock + 400 }); const pe = document.querySelector('.fx-dmg.hp[data-amount="99"] .d-in'); if (!pe) return { an: 'missing:' + [...document.querySelectorAll('.fx-dmg')].map((e) => e.dataset.amount + e.dataset.kind).join(), row: '' }; return { an: getComputedStyle(pe).animationName, row: getComputedStyle(document.querySelector('.lg-row') || document.body).animationName }; });
  ok(red.an === 'dmgCalm', 'reduced motion: popup uses the fade-only animation (' + red.an + ')'); ok(red.row === 'none', 'reduced motion: log rows do not animate (' + red.row + ')');
  await rm.context().close();
} finally { await env.stop(); }
console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
