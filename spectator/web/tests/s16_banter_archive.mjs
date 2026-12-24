// Banter voices in the saved-disc archive (Firefox / no file handle: OPFS archive only).   ISO=<disc> node tests/s16_banter_archive.mjs      (real disc, read only; headless Chromium with the file picker removed)
//  A  extraction stores every battle line the disc has (voice/<lang>/battle/<abbr>_battle_NN.at3) and the 'banter' flag; size reported
//  B  reload with ONLY the archive: loadLine decodes a real line (carta3, in the page) from the archive, ISO.file is null
//  D  through the app, archive only: a replay with a real banter line event plays its voice (real carta3 decode, an AudioBufferSource of the line's length starts)
//  C  an old archive (no banter entries / flag): loadLine -> null, the header says "pick the ISO again"; picking the ISO tops it up and the line plays
import { start, page } from './lib2.mjs';
const ISO_PATH = process.env.ISO; if (!ISO_PATH) { console.error('Set ISO='); process.exit(2); }
const env = await start(); let fail = 0; const ok = (c, m) => { console.log(c ? 'ok  ' : 'FAIL', m); if (!c) fail++; };
const mb = (n) => (n / 1048576).toFixed(1) + ' MB';
const STEM = 'am_battle_08';   // 2.1 s, mono ATRAC3
const pickIso = async (p) => { await p.evaluate(() => { if (!document.getElementById('__iso')) document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); }); await p.setInputFiles('#__iso', ISO_PATH); };
const line = (p) => p.evaluate(async (stem) => { const v = await import('/src/banter/voice.js'); v.clearLineCache(); const r = await v.loadLine(stem); return r ? { seconds: +r.seconds.toFixed(2), n: r.channels[0].length } : null; }, STEM);
try {
  const p = await page(env, { w: 1280, h: 720 }); await p.addInitScript(() => { delete window.showOpenFilePicker; });
  await p.goto(env.url); await p.waitForSelector('#bell', { state: 'attached' });
  await pickIso(p);
  await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); await window.__spectator.keepCopy(); });
  const st = await p.evaluate(async () => { const { ISO } = await import('/src/iso/isofs.js'); const names = Object.keys(JSON.parse(await (await (await (await (await navigator.storage.getDirectory()).getDirectoryHandle('extract_v1')).getFileHandle('meta.json')).getFile()).text()).entries).filter((n) => /^voice\/..\/battle\/.._battle_\d+\.at3$/.test(n)); const m = JSON.parse(await (await (await (await (await navigator.storage.getDirectory()).getDirectoryHandle('extract_v1')).getFileHandle('meta.json')).getFile()).text()); return { n: names.length, bytes: names.reduce((a, x) => a + m.entries[x], 0), flag: !!m.banter }; });
  console.log('banter files', st.n, mb(st.bytes)); ok(st.n > 1900 && st.flag, 'A: the archive holds the banter lines (' + st.n + ' files, ' + mb(st.bytes) + ') and the flag');
  await p.reload(); await p.waitForFunction(() => window.__spectator.isoState.ready && window.__spectator.isoState.via === 'extract', null, { timeout: 30000 });
  ok(await p.evaluate(async () => (await import('/src/iso/isofs.js')).ISO.file === null), 'B: only the archive is loaded (no ISO file)');
  const l = await line(p); ok(!!l && l.seconds > 1.5 && l.seconds < 3, 'B: a real line decodes from the archive alone: ' + JSON.stringify(l));
  ok(!(await p.evaluate(() => window.__spectator.isoState.banterMissing)), 'B: no "missing" hint');
  { // D: the app plays the line (archive only)
    await p.addInitScript(() => { window.__starts = []; const sb = AudioBufferSourceNode.prototype.start; AudioBufferSourceNode.prototype.start = function (...a) { window.__starts.push(this.buffer ? +this.buffer.duration.toFixed(2) : 0); return sb.apply(this, a); }; });
    await p.goto(env.url); await p.waitForSelector('.mcard'); await p.waitForFunction(() => window.__spectator.isoState.ready && window.__spectator.isoState.via === 'extract');
    await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '2d' })));
    const rep = await p.evaluate(async (stem) => {
      const list = await (await fetch('/api/matches?limit=60&mode=duel')).json(), r = await (await fetch('/api/matches/' + list.matches[0].id + '/replay')).json();
      const fr = r.frames[5]; fr.e = (fr.e || []).concat([{ q: 0, t: fr.t, k: 'banter', a: 0, b: 0, v: 0, x: stem }, { q: 0, t: fr.t, k: 'banter_text', a: 0, b: 0, v: 0, x: 'Test caption.' }]); return r;
    }, STEM);
    await p.evaluate(async (rep) => { const m = await import('/src/memory.js'), pr = await import('/src/protocol.js'); m.memory.file = { ...pr.parseReplay(rep), name: 'banter-archive' }; location.hash = '#/file'; }, rep);
    await p.waitForSelector('.stage[data-viewer]', { timeout: 60000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 50, null, { timeout: 60000 });
    await p.mouse.click(5, 5);
    await p.evaluate(() => { const s = window.__spectator.view.session; s.paused = false; s.seek(s.t0); });
    await p.waitForFunction((stem) => (window.__banter.voiceLog || []).includes(stem), STEM, { timeout: 30000 }).catch(() => {});
    const r = await p.evaluate(() => ({ log: window.__banter.voiceLog, starts: window.__starts.filter((d) => d > 1.5 && d < 3), file: window.__spectator.isoState.via }));
    ok(r.log && r.log.includes(STEM) && r.starts.length >= 1, 'D: the app plays the banter line from the archive alone: ' + JSON.stringify(r));
    await p.goto(env.url); await p.waitForSelector('#bell', { state: 'attached' }); await p.waitForFunction(() => window.__spectator.isoState.ready);
  }
  // C: make the archive an old one
  await p.evaluate(async () => {
    const d = await (await navigator.storage.getDirectory()).getDirectoryHandle('extract_v1'), fh = await d.getFileHandle('meta.json'), m = JSON.parse(await (await fh.getFile()).text());
    for (const n of Object.keys(m.entries)) if (/^voice\/..\/battle\/.._battle_\d+\.at3$/.test(n)) { delete m.entries[n]; await d.removeEntry(n.replace(/[^A-Za-z0-9._-]+/g, '_')).catch(() => {}); }
    delete m.banter; const w = await fh.createWritable(); await w.write(JSON.stringify(m)); await w.close();
  });
  await p.reload(); await p.waitForFunction(() => window.__spectator.isoState.ready && window.__spectator.isoState.via === 'extract', null, { timeout: 30000 });
  ok((await line(p)) === null, 'C: old archive: no voice (captions only)');
  await p.waitForFunction(() => window.__spectator.isoState.banterMissing, null, { timeout: 5000 }); await p.mouse.click(5, 5);
  const lbl = await p.$eval('#iso-btn .lbl', (e) => e.textContent); ok(/pick the ISO again/.test(lbl) && /voices/i.test(lbl), 'C: header: "' + lbl + '"');
  await pickIso(p); await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); await window.__spectator.keepCopy(); });
  await p.reload(); await p.waitForFunction(() => window.__spectator.isoState.ready && window.__spectator.isoState.via === 'extract', null, { timeout: 30000 });
  const l2 = await line(p); ok(!!l2 && l2.seconds > 1.5, 'C: after picking the ISO again the archive was topped up: ' + JSON.stringify(l2));
  await p.evaluate(async () => { const a = await import('/src/iso/state.js'); await a.forgetDisc(); });
  console.log('errors', p.errs); ok(p.errs.length === 0, 'no page errors');
} finally { await env.stop(); }
process.exit(fail ? 1 : 0);
