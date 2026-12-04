// CPU profile of the main thread (CDP Profiler) while a replay plays: top self-time functions. REPLAY=<file> [VIEWER=3d|2d] [CPU=4] [SECONDS=6] [SETTINGS='{"stageDetail":"simple"}'] [GL=gpu]
import { start, page } from './lib2.mjs';
import { openReplay } from './perf_lib.mjs';
const REPLAY = process.env.REPLAY, viewer = process.env.VIEWER || '3d', cpu = +(process.env.CPU || 4), seconds = +(process.env.SECONDS || 6), settings = JSON.parse(process.env.SETTINGS || '{"stageDetail":"simple"}');
const env = await start(); const p = await page(env, { w: 412, h: 915, mobile: true });
try {
  const go = await openReplay(p, REPLAY, { settings, seekK: +(process.env.SEEK || 0.3), viewer }); await go(env.url);
  const cdp = await p.context().newCDPSession(p); await cdp.send('Profiler.enable'); await cdp.send('Profiler.setSamplingInterval', { interval: 500 });
  if (cpu > 1) await cdp.send('Emulation.setCPUThrottlingRate', { rate: cpu });
  await p.evaluate(() => new Promise((r) => setTimeout(r, 2000)));
  await cdp.send('Profiler.start'); await p.evaluate((s) => new Promise((r) => setTimeout(r, s * 1000)), seconds);
  const { profile } = await cdp.send('Profiler.stop'); const dt = new Map(); const nodes = new Map(profile.nodes.map((n) => [n.id, n]));
  for (let i = 0; i < profile.samples.length; i++) dt.set(profile.samples[i], (dt.get(profile.samples[i]) || 0) + (profile.timeDeltas[i] || 0));
  const agg = new Map(); let tot = 0;
  for (const [id, t] of dt) { const n = nodes.get(id), cf = n.callFrame, key = (cf.functionName || '(anon)') + ' ' + (cf.url.split('/').slice(-1)[0].split('?')[0]) + ':' + cf.lineNumber; agg.set(key, (agg.get(key) || 0) + t); tot += t; }
  const idle = [...agg].filter(([k]) => k.startsWith('(idle)')).reduce((s, [, t]) => s + t, 0);
  console.log('total ms', (tot / 1000).toFixed(0), 'idle ms', (idle / 1000).toFixed(0), 'over', seconds, 's at', cpu + 'x');
  for (const [k, t] of [...agg].sort((a, b) => b[1] - a[1]).slice(0, +(process.env.TOP || 14))) console.log(((t / 1000 / seconds)).toFixed(0).padStart(5), 'ms/s', k);
} finally { await env.stop(); }
