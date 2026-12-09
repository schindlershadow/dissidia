import { start, page } from './lib.mjs';
const env = await start({ art: true });
const p = await page(env, {}); await p.route('https://raw.githubusercontent.com/**', (r) => r.fulfill({ status: 404 }));
for (const hash of ['#/players', '#/']) {
  await p.goto(env.url + hash); await p.waitForTimeout(3000);
  console.log(hash, p.errs.slice(0, 5), await p.evaluate(() => ({ layers: document.querySelectorAll('.bg-art').length, html: (document.querySelector('.bg-art') || {}).outerHTML })));
  await p.unroute('https://raw.githubusercontent.com/**'); await p.route('https://raw.githubusercontent.com/**', (r) => r.fulfill({ status: 200, contentType: 'image/png', body: Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==', 'base64') }));
  await p.reload(); await p.waitForTimeout(3000);
  console.log(hash, 'ok-route', p.errs.filter((e) => !e.includes('404')).slice(0, 5), await p.evaluate(() => ({ html: (document.querySelector('.bg-art') || {}).outerHTML, box: [...document.querySelectorAll('.bg-art img')].map((i) => JSON.stringify(i.getBoundingClientRect())) })));
}
await env.stop();
