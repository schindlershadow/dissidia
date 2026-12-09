import fs from 'node:fs';
const { isoOpen, isoGet } = await import('../src/iso/isofs.js'); const { parseGMO } = await import('../src/iso/gmo.js');
const blob = await fs.openAsBlob('/mnt/14TBHDD2/Games/ROMs/PSP/Dissidia 012 - Duodecim Final Fantasy (USA) (En,Fr,De,Es,It).iso'); blob.name='d.iso'; await isoOpen(blob);
const g = parseGMO(await isoGet('obj/p_for100_1p.gmo'));
console.log(Object.keys(g)); console.log(g.bones.map((b,i)=>i+':'+b.name+':'+b.drawPart).join(' ')); console.log((g.meshes||g.parts||[]).length, g.materials && g.materials.length, g.motions.length);
const o = g.parts || g.meshes; if (o) console.log(o.map((m,i)=>i+':'+(m.name||'')+':'+(m.draws? m.draws.length : (m.arrays||'')))); 
console.log('tex', g.textures.length, g.textures.map(t=>t.name||t.id), 'mats', g.materials.map(m=>JSON.stringify(m).slice(0,160)));
console.log(g.parts[0].draws? 0:Object.keys(g.parts[0]), JSON.stringify(g.parts[0].draws||g.parts[0].arrays).slice(0,700));
