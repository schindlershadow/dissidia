// A synthetic "Dissidia 012" disc image for the audio tests: a real ISO 9660 + PACKAGE.BIN layout holding generated tones only (no game data):
//   snd_battle bank (cue 100010..), a voice bank (cue 1810005..), bgm_entry.bin (track 83 -> MOCK.AT3) and that track as a real ATRAC3plus file made with carta5's encoder.
import SB from '../src/audio/vendor/sndbank.js';
import SS from '../src/audio/vendor/sharedsnd.js';
import { encodeWavePcm } from '../src/audio/vendor/carta5/codec/index.js';

const SEC = 2048, u32 = (v) => [v & 255, (v >> 8) & 255, (v >> 16) & 255, (v >>> 24) & 255];
const cat = (parts) => { const n = parts.reduce((a, p) => a + p.length, 0), o = new Uint8Array(n); let k = 0; for (const p of parts) { o.set(p, k); k += p.length; } return o; };
const tone = (f, secs, rate) => Int16Array.from({ length: Math.floor(secs * rate) }, (_, i) => Math.round(Math.sin(2 * Math.PI * f * i / rate) * 12000 * Math.min(1, (secs * rate - i) / 400)));
function bank(id, n, rate, base) {
  const h = new Uint8Array(0x20); h.set([0x53, 0x53, 0x43, 0x46, 0x10, 0x02, 0x07, 0x02]); h.set(u32(0x20), 8); h[0x10] = 1; h[0x12] = id & 255; h[0x13] = id >> 8;
  const b = SB.parseBank(h); for (let i = 0; i < n; i++) SB.addSound(b, [tone(base + 40 * i, 0.3, rate)], { rate, volume: 90 }); return SB.bankToBytes(b);
}
function mpk(members) {   // "MPK " 06 06 07 20, n @8, 16-byte {name offset, offset, size, 0}
  const n = members.length; let pos = 16 + 16 * n; const names = [], nameOff = [];
  for (const m of members) { nameOff.push(pos); const nb = new TextEncoder().encode(m.name + '\0'); names.push(nb); pos += nb.length; }
  pos = (pos + 15) & ~15; const head = new Uint8Array(16 + 16 * n); head.set([0x4D, 0x50, 0x4B, 0x20, 6, 6, 7, 0x20]); head.set(u32(n), 8);
  const body = []; members.forEach((m, i) => { head.set([...u32(nameOff[i]), ...u32(pos), ...u32(m.data.length), 0, 0, 0, 0], 16 + 16 * i); body.push(m.data); pos += (m.data.length + 15) & ~15; });
  const out = [head, ...names]; let cur = 16 + 16 * n + names.reduce((a, p) => a + p.length, 0); const pad = (k) => new Uint8Array(((k + 15) & ~15) - k);
  out.push(pad(cur)); body.forEach((d) => { out.push(d, pad(d.length)); }); return cat(out);
}
function bent() {
  const ids = [83, 98], d = new Uint8Array(0x10 + 44 * ids.length); d.set([0x42, 0x45, 0x4E, 0x54]); d.set(u32(ids.length), 8);   // 83 and 98 (match 6's track) both play MOCK.AT3
  ids.forEach((id, i) => { d[0x10 + 44 * i] = id; d.set(new TextEncoder().encode('MOCK.AT3'), 0x10 + 44 * i + 0x1C); }); return d;
}
export function mockAt3() {
  const n = 44100 * 3, L = new Float32Array(n), R = new Float32Array(n); for (let i = 0; i < n; i++) { L[i] = Math.sin(2 * Math.PI * 330 * i / 44100) * 0.4; R[i] = Math.sin(2 * Math.PI * 495 * i / 44100) * 0.4; }
  return encodeWavePcm([L, R], { bitrateKbps: 96, channels: 2, sampleRate: 44100 });
}
export function buildMockIso() {
  const files = [
    ['map/maparc_one00_2.mpk', mpk([{ name: 'map_se_one00-msnd.mpk', data: mpk([{ name: 'snd_battle.scd', data: bank(1000, 14, 15000, 300) }]) }])],
    ['voice/en/battle/voice_p_fiv100_00.scd', bank(18100, 8, 16000, 500)],
    ['general_archive/main/main.bin', mpk([{ name: 'bgm_entry.bin', data: bent() }])],
  ];
  // PACKAGE.BIN = the files back to back on sector boundaries; PACKAGE_INFO.BIN = 'pack', count, {hash, sector, size}
  const parts = []; let sec = 0; const info = new Uint8Array(16 + 12 * files.length); info.set([0x70, 0x61, 0x63, 0x6B], 4); info.set(u32(files.length), 8);
  files.forEach(([p, d], i) => { info.set([...u32(SS.pathHash(p)), ...u32(sec), ...u32(d.length)], 16 + 12 * i); const n = Math.ceil(d.length / SEC); parts.push(d, new Uint8Array(n * SEC - d.length)); sec += n; });
  const pkg = cat(parts), at3 = mockAt3();
  // ISO 9660: sector 16 PVD, root 18, PSP_GAME 19, USRDIR 20, DATA 21, BGM 22, files after
  const ext = {}; let next = 24; const place = (name, d) => { ext[name] = { lba: next, size: d.length }; next += Math.ceil(d.length / SEC); return d; };
  place('PACKAGE.BIN', pkg); place('PACKAGE_INFO.BIN', info); place('MOCK.AT3', at3);
  const rec = (name, lba, size, dir) => { const nm = new TextEncoder().encode(name), len = 33 + nm.length + ((33 + nm.length) & 1); const r = new Uint8Array(len); r[0] = len; r.set([...u32(lba), ...u32(lba).reverse()], 2); r.set([...u32(size), ...u32(size).reverse()], 10); r[25] = dir ? 2 : 0; r[28] = 1; r[31] = 1; r[32] = nm.length; r.set(nm, 33); return r; };
  const dirs = { 18: [rec('PSP_GAME', 19, SEC, true)], 19: [rec('USRDIR', 20, SEC, true)], 20: [rec('DATA', 21, SEC, true)],
    21: [rec('PACKAGE.BIN;1', ext['PACKAGE.BIN'].lba, pkg.length), rec('PACKAGE_INFO.BIN;1', ext['PACKAGE_INFO.BIN'].lba, info.length), rec('BGM', 22, SEC, true)], 22: [rec('MOCK.AT3;1', ext['MOCK.AT3'].lba, at3.length)] };
  const iso = new Uint8Array(next * SEC);
  const pvd = iso.subarray(16 * SEC, 17 * SEC); pvd[0] = 1; pvd.set([0x43, 0x44, 0x30, 0x30, 0x31, 1], 1); pvd.set(rec('\0', 18, SEC, true).subarray(0, 34), 156); pvd[156] = 34; pvd[156 + 32] = 1;
  for (const [lba, rs] of Object.entries(dirs)) { let o = lba * SEC; for (const r of rs) { iso.set(r, o); o += r.length; } }
  iso.set(pkg, ext['PACKAGE.BIN'].lba * SEC); iso.set(info, ext['PACKAGE_INFO.BIN'].lba * SEC); iso.set(at3, ext['MOCK.AT3'].lba * SEC);
  return iso;
}
