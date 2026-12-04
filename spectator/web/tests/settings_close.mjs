// Settings panel: opens with the Settings button, closes on a press outside it, on Escape, on the button again and on navigation; presses inside keep it open.   node tests/settings_close.mjs
import { start, page } from './lib.mjs';
const env = await start(); let fail = 0;
const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
const p = await page(env); const errs = []; p.on('pageerror', (e) => errs.push(e.message));
await p.goto(env.url + '#/history');
const btn = p.locator('button[aria-label="Settings"]'), panel = p.locator('.plate.settings');
await btn.click(); ok(await panel.isVisible(), 'button opens');
await panel.click({ position: { x: 20, y: 20 } }); ok(await panel.isVisible(), 'press inside keeps it open');
await p.mouse.click(400, 700); ok(!(await panel.isVisible()), 'press outside closes');
await btn.click(); await btn.click(); ok(!(await panel.isVisible()), 'button toggles closed');
await btn.click(); await p.keyboard.press('Escape'); ok(!(await panel.isVisible()), 'Escape closes');
await btn.click(); await p.evaluate(() => { location.hash = '#/players'; }); await p.waitForTimeout(200); ok(!(await panel.isVisible()), 'navigation closes');
ok(errs.length === 0, 'no page errors ' + errs.join(' | '));
await env.stop?.(); console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
