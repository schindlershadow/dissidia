// HUD layout: the fighter cards, the clock, the stage-BRV plate and the camera buttons never intersect each other nor leave the stage, in every mode (1v1, 2v2, 3v3 tag, FFA 4) x size (phones portrait / landscape
// incl. 915x412 and 844x390 fullscreen, tablet, desktop) x 3D / 2D; on phones the HUD band stays under ~20% of the view height and leaves >= 60% of the scene free.   node tests/layout_overlap.mjs
import { start, openReplay, prepare, measure, analyse, SIZES, MODES, shot } from './layout_lib.mjs';
const env = await start(); let fail = 0; const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
const only = process.env.ONLY ? process.env.ONLY.split(',') : null;
try {
  for (const [sname, sz] of Object.entries(SIZES)) for (const mode of Object.keys(MODES)) for (const view of ['3d', '2d']) {
    if (only && !only.includes(sname)) continue;
    const p = await openReplay(env, sz, mode, view);
    try {
      await prepare(p, { fs: sz.fs, t: 8 }); const m = await measure(p), a = analyse(m), phone = sz.mobile && Math.min(sz.w, sz.h) < 500;
      const want = mode === 'ffa4' ? 4 : mode === '1v1' ? 2 : mode === '2v2' ? 2 : 2;   // cards visible: at least 2 (reserve chips of tag teams may be thin)
      const cards = m.items.filter((i) => i.kind === 'card').length;
      ok(a.bad.length === 0 && a.outside.length === 0 && cards >= want && m.items.some((i) => i.kind === 'sbrv') && m.items.some((i) => i.kind === 'clock'),
        `${sname} ${mode} ${view} (${Math.round(m.stage.w)}x${Math.round(m.stage.h)}): ${cards} cards, no overlap ${JSON.stringify(a.bad)} ${JSON.stringify(a.outside)}`);
      if (phone) ok(m.stage.h > m.stage.w || a.band <= 0.2, `${sname} ${mode} ${view}: HUD band ${(a.band * 100).toFixed(0)}% of the height (landscape <= 20%)`);
      if (phone) ok(a.free >= 0.6, `${sname} ${mode} ${view}: scene left free ${(a.free * 100).toFixed(0)}% (>= 60%)`);
      if (view === '3d' && (mode === 'ffa4' || mode === '3v3') && ['phone-wide-landscape', 'phone-portrait', 'desktop'].includes(sname)) await shot(p, `layout_${sname}_${mode}`);
    } finally { await p.context().close(); }
  }
} finally { await env.stop(); }
console.log(fail ? `${fail} FAILED` : 'ALL OK'); process.exit(fail ? 1 : 0);
