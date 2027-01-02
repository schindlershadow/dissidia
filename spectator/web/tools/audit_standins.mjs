// node tools/audit_standins.mjs [anim] [id,id]  -- prints the stand-in audit (see src/view3d/standin_audit.js); N=<n> lines per check, RUN=1 prints run-cycle stats
import * as S from '../src/view3d/standins.js';
import * as D from '../src/view3d/standin_data.js';
import * as A from '../src/view3d/standin_audit.js';
import * as T from 'three';
const only = process.argv[2] && process.argv[2] !== '-' ? process.argv[2] : null, ids = process.argv[3] ? process.argv[3].split(',').map((k) => +k || k) : undefined;
const t0 = Date.now(), { findings, stats } = await A.runAudit(S.createStandIn, T, D.STANDINS, ids, { only });
const by = {}; for (const f of findings) (by[f.check] = by[f.check] || []).push(f);
for (const [k, v] of Object.entries(by)) { console.log('==', k, v.length); for (const f of v.slice(0, +process.env.N || 12)) console.log('  ', f.char, f.name, f.anim, f.msg); }
console.log(stats.chars, 'chars', stats.anims, 'anims', stats.frames, 'frames', (Date.now() - t0) / 1000, 's', findings.length, 'findings'); if (process.env.RUN) console.log(JSON.stringify(stats.run));
