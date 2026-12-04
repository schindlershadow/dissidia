import { start, page, shot } from './lib.mjs';
export { start, page, shot };
/** open the first live match of a given mode; settings via localStorage before load */
export async function openLive(env, p, { mode, settings = {} } = {}) {
  await p.addInitScript((s) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify(s)), settings);
  await p.goto(env.url); await p.waitForSelector('.mcard');
  const hrefs = await p.$$eval('.mcard', (els) => els.map((e) => [e.getAttribute('href'), e.querySelector('.badge:nth-child(2)').textContent]));
  const want = typeof mode === 'number' ? hrefs[mode] : mode ? hrefs.find((h) => h[1].toLowerCase().includes(mode)) : hrefs[0];
  await p.goto(env.url + want[0]);
  await p.waitForSelector('.stage[data-viewer]', { timeout: 90000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 2.5, null, { timeout: 90000 });
}
