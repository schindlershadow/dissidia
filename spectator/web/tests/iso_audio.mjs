// Decodes one sound effect, one voice line and one music track from the user's own ISO (read-only through a Blob; nothing is written anywhere).
//   ISO=<disc.iso> node tests/iso_audio.mjs        (skipped without ISO)
import fs from 'node:fs';
const iso = process.env.ISO;
if (!iso) { console.log('iso_audio: skipped (no ISO=)'); process.exit(0); }
const { isoOpen } = await import('../src/iso/isofs.js');
const A = await import('../src/audio/isoaudio.js');
const f = await fs.openAsBlob(iso); f.name = 'disc.iso'; await isoOpen(f);
let bad = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) bad++; };
const se = await A.loadCue(100010);                 // snd_battle slot 10 (the whoosh)
ok(se && se.pcm.length > 1000, 'SE 100010: ' + (se ? `${se.bank} slot ${se.slot}, ${(se.pcm.length / se.rate).toFixed(2)} s at ${se.rate} Hz` : 'none'));
const vo = await A.loadCue(1810005);                // Bartz voice bank slot 5
ok(vo && vo.pcm.length > 1000, 'voice 1810005: ' + (vo ? `${vo.bank} slot ${vo.slot}, ${(vo.pcm.length / vo.rate).toFixed(2)} s at ${vo.rate} Hz` : 'none'));
const t = await A.bgmFiles(); ok(t.size > 100, 'bgm table: ' + t.size + ' tracks');
const id = t.has(83) ? 83 : [...t.keys()][3]; const t0 = performance.now(), bg = await A.loadBgm(id); console.log('bgm decode ms', Math.round(performance.now() - t0));
ok(bg && bg.seconds > 20, `BGM ${id} (${t.get(id)}): ` + (bg ? `${bg.channels.length} ch, ${bg.seconds.toFixed(1)} s` : 'none'));
if (bg) { let pk = 0; for (const v of bg.channels[0]) pk = Math.max(pk, Math.abs(v)); ok(pk > 0.05 && pk <= 1.5, 'BGM peak ' + pk.toFixed(2)); }
process.exit(bad ? 1 : 0);
