// Remembered disc: (1) Chromium file handle in IndexedDB (an OPFS file handle stands in for a picked file: same FileSystemFileHandle API, permission granted),
// (2) browsers without handles: copy into the OPFS, (3) "Forget saved disc". The ISO is a tiny synthetic ISO 9660 image with the three paths the viewer looks up (no game data).
import { start, page, shot } from './lib2.mjs';
const SEC = 2048;
function mkIso() {
  const b = new Uint8Array(SEC * 24), dv = new DataView(b.buffer);
  const rec = (off, name, lba, size, dir) => { const nl = name.length, len = 33 + nl + ((33 + nl) % 2); b[off] = len; dv.setUint32(off + 2, lba, true); dv.setUint32(off + 10, size, true); b[off + 25] = dir ? 2 : 0; b[off + 32] = nl; for (let i = 0; i < nl; i++) b[off + 33 + i] = name.charCodeAt(i); return len; };
  b[16 * SEC] = 1; [...'CD001'].forEach((c, i) => { b[16 * SEC + 1 + i] = c.charCodeAt(0); }); rec(16 * SEC + 156, '\0', 17, SEC, true);
  rec(17 * SEC, 'PSP_GAME', 18, SEC, true); rec(18 * SEC, 'USRDIR', 19, SEC, true); rec(19 * SEC, 'DATA', 20, SEC, true);
  const n = rec(20 * SEC, 'PACKAGE.BIN;1', 22, SEC, false); rec(20 * SEC + n, 'PACKAGE_INFO.BIN;1', 21, SEC, false);
  [...'pack'].forEach((c, i) => { b[21 * SEC + 4 + i] = c.charCodeAt(0); });
  return Buffer.from(b).toString('base64');
}
const iso = mkIso();
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const isoReady = (p) => p.waitForFunction(() => window.__spectator.isoState.ready, null, { timeout: 15000 });
try {
  // 1. handle path
  let p = await page(env); await p.goto(env.url); await p.waitForSelector('#bell');
  await p.evaluate(async (b64) => {
    const bytes = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)), root = await navigator.storage.getDirectory(); await root.removeEntry('picked.iso').catch(() => {});
    const fh = await root.getFileHandle('picked.iso', { create: true }), w = await fh.createWritable(); await w.write(bytes); await w.close();
    await window.__spectator.useIsoFile(await fh.getFile()); await window.__spectator.persist.saveHandle(fh);
  }, iso);
  ok(await p.evaluate(() => window.__spectator.isoState.ready), 'disc loaded once');
  await p.reload(); await isoReady(p);
  ok(await p.evaluate(() => window.__spectator.isoState.via) === 'handle', 'after a reload the saved handle loads the disc without picking');
  ok(await p.$eval('#iso-btn .lbl', (e) => e.textContent) === 'ISO loaded', 'header says ISO loaded');
  await p.evaluate(async () => { const r = await navigator.storage.getDirectory(); await r.removeEntry('picked.iso'); });
  await p.click('.tools #iso-btn').catch(() => {});
  await p.context().close();
  // 2. no-handle path: copy into the OPFS, next visit loads from it
  p = await page(env); await p.addInitScript(() => { delete window.showOpenFilePicker; });
  await p.goto(env.url); await p.waitForSelector('#bell');
  await p.evaluate(async (b64) => {
    const file = new File([Uint8Array.from(atob(b64), (c) => c.charCodeAt(0))], 'Dissidia.iso');
    await window.__spectator.useIsoFile(file); await window.__spectator.keepCopy(file);
  }, iso);
  await p.reload(); await isoReady(p);
  ok(await p.evaluate(() => window.__spectator.isoState.via) === 'opfs', 'without file handles the OPFS copy loads the disc on the next visit');
  await p.click('#bell + * ').catch(() => {}); await p.click('button[aria-label=Settings]'); await shot(p, '14_forget_saved_disc');
  await p.click('#iso-forget'); await p.waitForFunction(() => !window.__spectator.isoState.via, null, { timeout: 5000 });
  await p.reload(); await p.waitForSelector('#bell'); await p.evaluate(() => new Promise((r) => setTimeout(r, 600)));
  ok(!(await p.evaluate(() => window.__spectator.isoState.ready)), 'Forget saved disc: nothing loads after a reload');
  await p.context().close();
} finally { await env.stop(); }
console.log(fails ? fails + ' FAILED' : 'ALL PASSED'); process.exit(fails ? 1 : 0);
