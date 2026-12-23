// What a stage shows and what can break in it. A map GMO holds EVERY layout of its stage on top of each other (World of Darkness: normal, near and far; Pandaemonium: the danger boxes); the game decides
// what is on from two files: map/<stage>.id (magic DES4, the named points; a point's mesh is the GMO bone INS_<point> or DES_<point>) and <stage>_fobj.fobx in map/maparc_<stage>_1.mpk (which points
// start removed, which have an object model f_<stage>NNN, and the conditions that tie points together). Formats: psprecomp/games/dissidia/docs/battle-engine/stage-objects.md. Pure, no three.js.
const str = (u8, o, n) => { let s = ''; for (let i = o; i < o + n && u8[i]; i++) s += String.fromCharCode(u8[i]); return s; };
const view = (u8) => new DataView(u8.buffer, u8.byteOffset, u8.byteLength);

/** member of an MPK archive (or null) */
export function mpkMember(mpk, test) {
  const dv = view(mpk), n = dv.getUint32(8, true);
  for (let i = 0; i < n; i++) { const b = 16 + i * 16, name = str(mpk, dv.getUint32(b, true), 64); if (typeof test === 'string' ? name === test : test(name)) { const o = dv.getUint32(b + 4, true); return mpk.subarray(o, o + dv.getUint32(b + 8, true)); } }
  return null;
}

/** <stage>.id -> [{ name, pos, rot (Euler radians, Rz*Ry*Rx), scale }] */
export function parseStageId(u8) {
  const dv = view(u8); if (str(u8, 0, 4) !== 'DES4') throw new Error('not a stage .id file');
  const c = Array.from({ length: 6 }, (_, i) => dv.getUint32(0x20 + i * 4, true)), base = 0x40 + c[0] * 60 + c[1] * 60 + c[2] * 96 + c[3] * 44 + c[4] * 12;
  const v3 = (o) => [0, 4, 8].map((k) => dv.getFloat32(o + k, true));
  return Array.from({ length: c[5] }, (_, i) => { const o = base + i * 0x4c; return { name: str(u8, o, 0x22), pos: v3(o + 0x28), rot: v3(o + 0x34), scale: v3(o + 0x40) }; });
}

/** <stage>.fin (magic FIN, in map/maparc_<stage>_1.mpk) -> where the winner stands in the victory scene: [{ x, y, z, yaw }], positions of the .id file's first table (docs/battle-engine/finish.md) */
export function parseFinish(fin, id) {
  const a = view(fin), d = view(id); if (str(fin, 0, 3) !== 'FIN' || str(id, 0, 4) !== 'DES4') return [];
  const n = d.getUint32(0x20, true), out = [];
  for (let i = 0; i < a.getUint32(8, true); i++) { const k = a.getUint32(16 + i * 4, true), o = 0x40 + k * 60; if (k < n && d.getInt16(o + 0x20, true)) out.push({ x: d.getFloat32(o + 0x24, true), y: d.getFloat32(o + 0x28, true), z: d.getFloat32(o + 0x2c, true), yaw: d.getFloat32(o + 0x34, true) }); }
  return out;
}

/** <stage>_fobj.fobx -> { types, rows, groups, pairs, conds } */
export function parseFobx(u8) {
  const dv = view(u8); if (str(u8, 0, 4) !== 'fobj') throw new Error('not a .fobx file');
  let o = 8; const i32 = (p) => dv.getInt32(p, true), i16 = (p) => dv.getInt16(p, true);
  const table = (size, read) => { const n = dv.getUint32(o, true), at = o + 4; o = at + n * size; if (o > u8.length) throw new Error('bad .fobx table'); return read ? Array.from({ length: n }, (_, i) => read(at + i * size)) : null; };
  const pair = (p) => [i32(p), i32(p + 4)];
  table(0x14); table(8); table(0x4c); table(8); table(0x48); table(0x20);
  const types = table(0x68, (p) => ({ obj: i32(p), breaks: i32(p + 4), delay: i32(p + 12) }));
  for (let k = 0; k < 4; k++) table(4);
  const rows = table(0x24, (p) => ({ point: i16(p), type: i16(p + 2), flags: dv.getUint16(p + 10, true), regrow: dv.getFloat32(p + 12, true) / 60 }));   // regrow: seconds until it comes back (Crystal World's crystals), 0 = never
  const ranges = table(8, pair), list = table(4, i32), groups = ranges.map(([s, n]) => list.slice(s, s + n));
  const pairs = table(0x10, (p) => [pair(p), pair(p + 8)]), raw = table(0x18, (p) => [pair(p), pair(p + 8), pair(p + 16)]), on = table(8, pair), off = table(8, pair);
  return { types, rows: rows.filter((r) => r.point >= 0), groups, pairs, conds: raw.map(([target, a, b]) => ({ target, on: on.slice(a[0], a[0] + a[1]), off: off.slice(b[0], b[0] + b[1]) })) };
}

const REMOVED = 2, MODEL = 1;
export class StageLayout {
  /** fobx: the Omega fight's table (<stage>00_fobj); normal: the normal fight's (<stage>01_fobj, the same points and conditions, other start flags and types), null when the stage has only one.
   *  masters: names of the points that switch a whole layout; drawn: test for the names of parts the game draws although their flag says gone */
  constructor(points, fobx, masters = [], normal = null, drawn = null) {
    this.points = points; this.fobx = fobx; this.normal = normal; this.index = new Map(); points.forEach((p, i) => { if (!this.index.has(p.name)) this.index.set(p.name, i); });
    this.rows = new Map(fobx.rows.map((r) => [r.point, r])); this.normalRows = normal ? new Map(normal.rows.map((r) => [r.point, r])) : this.rows;
    this.drawn = new Set(drawn ? points.map((p, i) => i).filter((i) => drawn(points[i].name)) : []);
    const by = new Map(); for (const c of fobx.conds) { const k = c.target.join(); if (!by.has(k)) by.set(k, [c.target, []]); by.get(k)[1].push(c); } this.targets = [...by.values()];
    this.phases = masters.map((n) => this.index.get(n)).filter((i) => i != null);   // the points that switch a whole layout (World of Darkness), in the game's phase order
  }
  row(i, omega) { return (omega ? this.rows : this.normalRows).get(i); }
  startsGone(i, omega) { const r = this.row(i, omega); return !!r && !!(r.flags & REMOVED); }
  /** Omega Crystal World: every crystal starts removed and grows (and grows back) around the fighters; a normal fight has a fixed set of them, which stays broken once broken */
  growing(i) { const r = this.rows.get(i); return !!r && !!(r.flags & REMOVED) && r.regrow > 0; }
  /** a break of this point can only happen in an Omega fight / in a normal one: the other starts without it (parts that come during a fight, a stump, do not count) */
  tells(i) { const o = this.startsGone(i, true), n = this.startsGone(i, false); return !this.normal ? 0 : n && (!o || this.growing(i)) ? 1 : o && !n && !this.growing(i) ? -1 : 0; }
  /** seconds after which a broken point is back, 0 = never */
  regrow(i, omega = false) { const r = this.row(i, omega); return r ? r.regrow : 0; }
  members(ref) { return ref[0] === 1 ? this.fobx.groups[ref[1]] || [] : [ref[1]]; }
  /** object model id (objentry) of a point, -1 none; `always` = it stands for the map's own part all the time, else it only plays the break */
  model(i) {
    const of = (r, f) => { const t = r && r.type >= 0 ? f.types[r.type] : null; return { obj: t ? t.obj : -1, always: !!(r && r.flags & MODEL), breaks: t ? t.breaks : 0 }; };
    const n = of(this.normalRows.get(i), this.normal || this.fobx), o = of(this.rows.get(i), this.fobx); return n.obj < 0 || (o.always && !n.always && o.obj >= 0) ? o : n;
  }
  /** Set of the points that are not there: broken = Set of point indices that were destroyed, phase = index into `phases`, omega = an Omega fight */
  hidden(broken = new Set(), phase = 0, omega = false) {
    // A fight starts with the table's flags, less what hangs on a part that is not there. Otherwise the conditions are only looked at when something changes: what they say about the untouched stage does not
    // count, only what a change makes of them (read from the running game, every stage).
    const gone = new Set(); for (const i of this.rows.keys()) if (this.startsGone(i, omega) && !(omega && this.growing(i))) gone.add(i);   // (an old recording of an Omega fight does not say which crystals have grown: all are shown, so that nobody stands on air)
    for (let more = true; more;) { more = false; for (const [target, cs] of this.targets) if (!cs.some((c) => c.on.every((q) => this.members(q).every((i) => !gone.has(i))))) for (const t of this.members(target)) if (!gone.has(t)) { gone.add(t); more = true; } }
    this.phases.forEach((p, k) => { if (k === phase) gone.delete(p); else gone.add(p); });
    if (broken.size || phase) { const was = this.settle(new Set(), 0, omega), now = this.settle(broken, phase, omega); for (let i = 0; i < this.points.length; i++) if (was.has(i) !== now.has(i)) { if (now.has(i)) gone.add(i); else gone.delete(i); } }
    for (const b of broken) gone.add(b); for (const i of this.drawn) gone.delete(i);
    return gone;
  }
  /** the same with every pair and condition worked through */
  settle(broken, phase, omega) {
    const gone = new Set(), start = [...this.rows.keys()].filter((i) => this.startsGone(i, omega) && !(omega && this.growing(i))), driven = new Set();
    for (const c of this.fobx.conds) this.members(c.target).forEach((t) => driven.add(t));
    for (const i of start) if (!driven.has(i)) gone.add(i);
    this.phases.forEach((p, k) => { if (k === phase) gone.delete(p); else gone.add(p); });
    for (const b of broken) gone.add(b);
    // either / or pairs: what replaces a broken part (a floor and its broken half)
    const forced = new Set([...gone].filter((i) => !driven.has(i) || broken.has(i)));
    for (const [a, b] of this.fobx.pairs) for (const [x, y] of [[a, b], [b, a]]) { const X = this.members(x); if (X.some((i) => broken.has(i)) && X.every((i) => gone.has(i))) for (const i of this.members(y)) if (!broken.has(i)) { gone.delete(i); forced.delete(i); } }
    // conditions: the target is there while, in any of its entries, all of `on` are and none of `off` is
    for (let pass = 0; pass < 8; pass++) {
      let moved = false;
      for (const [target, cs] of this.targets) {
        const ok = cs.some((c) => c.on.every((r) => this.members(r).every((i) => !gone.has(i))) && c.off.every((r) => this.members(r).every((i) => gone.has(i))));
        for (const t of this.members(target)) { const want = !ok || forced.has(t); if (want !== gone.has(t)) { if (want) gone.add(t); else gone.delete(t); moved = true; } }
      }
      if (!moved) break;
    }
    return gone;
  }
  /** the same from the game's own list (StageTracker.stateAt); null when it is not this stage's. Points the object table does not know keep the start state */
  hiddenBy(state) {
    if (!state || state.n !== this.points.length) return null; const gone = this.hidden();
    for (const i of this.rows.keys()) if (state.has(i) || this.drawn.has(i)) gone.delete(i); else gone.add(i);
    return gone;
  }
  /** the point a break at x, y, z (game coordinates) belongs to, or -1 */
  at(x, y, z, reach = .6) {
    let best = -1, bd = reach * reach;
    for (const r of this.fobx.rows) { if (r.type < 0) continue; const p = this.points[r.point].pos, d = (p[0] - x) ** 2 + (p[1] - y) ** 2 + (p[2] - z) ** 2; if (d < bd) { bd = d; best = r.point; } }
    return best;
  }
}

const PHASES = { thr00: ['B_normal_02', 'C_near_03', 'D_far_04'] };
const ONE_TABLE = new Set(['fiv00']);   // its Omega fight starts from the normal table as well
const DRAWN = { thn00: (n) => /^(A_sky|B_doom|C_add)_01$/.test(n) };   // Order's Sanctuary's sky and walls: flagged gone from the start, and on screen all the time in the running game
/** the layout of a stage from its map/<name>.id and map/maparc_<name>_1.mpk (or null) */
export function readStageLayout(name, id, mpk) {
  const fobx = mpkMember(mpk, name + '_fobj.fobx') || mpkMember(mpk, (n) => /^\w{5}_fobj\.fobx$/.test(n)), nm = name.endsWith('00') ? mpkMember(mpk, name.slice(0, 3) + '01_fobj.fobx') : null;   // (two05 uses two00's; the archive's other tables, 02 .. and ev, are the story maps')
  return id && fobx ? new StageLayout(parseStageId(id), parseFobx(ONE_TABLE.has(name) && nm || fobx), PHASES[name], nm && parseFobx(nm), DRAWN[name]) : null;
}
