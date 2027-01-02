// Renders every stand-in to deploy/homepage/fighters/<id>.webp (the homepage's no-disc fighters) and public/fighters (the viewer's); an added fighter (id = his key) also gets public/fighters/<id>-face.webp, his icon. POSE=idle T=1.2 OUT=dir IDS=1,2 node tools/home_figures/render.mjs
import { start, page } from '../../tests/lib.mjs';
import fs from 'node:fs'; import path from 'node:path'; import { execFileSync } from 'node:child_process';
const outs = process.env.OUT ? [process.env.OUT] : ['../../psprecomp/tools/spectate_server/deploy/homepage/fighters', 'public/fighters'].map((d) => path.resolve(d)); outs.forEach((d) => fs.mkdirSync(d, { recursive: true }));
const env = await start();
try {
  const p = await page(env, { w: 700, h: 950 });
  await p.goto(env.url + 'tools/home_figures/index.html'); await p.waitForFunction(() => window.ready, null, { timeout: 60000 });
  const ids = process.env.IDS ? process.env.IDS.split(',').map((k) => +k || k) : await p.evaluate(() => window.ids);
  for (const id of ids) {
    for (const face of typeof id === 'string' ? [false, true] : [false]) {
      const url = await p.evaluate((a) => window.render(...a), [id, process.env.POSE || 'idle', +(process.env.T || 1.2), face]);
      for (const out of face ? outs.slice(-1) : outs) {
        const png = path.join(out, id + (face ? '-face' : '') + '.png'); fs.writeFileSync(png, Buffer.from(url.split(',')[1], 'base64'));
        execFileSync('cwebp', ['-quiet', '-q', '82', '-alpha_q', '90', png, '-o', png.replace(/png$/, 'webp')]); fs.unlinkSync(png);
      }
    }
  }
  console.log('rendered', ids.length, 'errors', p.errs.slice(0, 5));
} finally { await env.stop(); }
