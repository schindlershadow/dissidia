// 2D drawing of the move-effect primitives (fx/movefx.js): thin glowing strokes around the ground x / z anchor of the fighters, additive, capped alpha.
export function drawMovePrims(c, prims, toScreen, scale) {
  c.save(); c.globalCompositeOperation = 'lighter'; c.lineCap = 'round';
  for (const p of prims) {
    const q = toScreen(p.x, p.z), a = Math.max(0, Math.min(.8, p.a)); c.globalAlpha = a; c.strokeStyle = p.col; c.fillStyle = p.col;
    const R = Math.max(4, (p.r || 1) * scale);
    switch (p.k) {
      case 'arc': { const sw = (p.p - .5) * (p.sweep || 1) * 2.2, dir = -p.yaw + Math.PI / 2, mid = dir + sw * .6 + (p.tilt || 0) * .4; c.lineWidth = Math.max(2, R * .22); c.beginPath(); c.arc(q.x + Math.sin(p.yaw) * scale * 1.0, q.y + Math.cos(p.yaw) * scale * 1.0, R, mid - 1, mid + 1); c.stroke(); break; }
      case 'ring': c.lineWidth = Math.max(1.5, R * .08); c.beginPath(); c.arc(q.x, q.y, R, 0, 7); c.stroke(); break;
      case 'glow': { const g = c.createRadialGradient(q.x, q.y, R * .3, q.x, q.y, R * 1.3); g.addColorStop(0, 'rgba(0,0,0,0)'); g.addColorStop(.6, p.col); g.addColorStop(1, 'rgba(0,0,0,0)'); c.fillStyle = g; c.beginPath(); c.arc(q.x, q.y, R * 1.3, 0, 7); c.fill(); break; }
      case 'streak': { const fx = Math.sin(p.yaw), fz = Math.cos(p.yaw), e = toScreen(p.x - fx * p.len, p.z - fz * p.len); c.lineWidth = 2; c.beginPath(); c.moveTo(q.x, q.y); c.lineTo(e.x, e.y); c.stroke(); break; }
      case 'beam': { const e = toScreen(p.x1, p.z1); c.lineWidth = Math.max(2, p.w * scale * 1.2); c.beginPath(); c.moveTo(q.x, q.y); c.lineTo(e.x, e.y); c.stroke(); break; }
      case 'pillar': c.lineWidth = 2; c.beginPath(); c.arc(q.x, q.y, Math.max(6, p.r * scale * (1 - .35 * p.p)), 0, 7); c.stroke(); c.globalAlpha = a * .3; c.fill(); break;
      case 'bolt': { c.lineWidth = 2; c.beginPath(); let x = q.x, y = q.y - R * 1.4; c.moveTo(x, y); for (let i = 1; i < 6; i++) { x += ((i * 37 + (p.seed | 0)) % 11 - 5) * R * .06; y += R * .55 / 1.4; c.lineTo(x, y); } c.stroke(); break; }
      case 'shards': case 'cross': { c.lineWidth = 2; const n = p.k === 'cross' ? 4 : 7; for (let i = 0; i < n; i++) { const an = i / n * Math.PI * 2 + p.p; c.beginPath(); c.moveTo(q.x + Math.cos(an) * R * .3, q.y + Math.sin(an) * R * .3); c.lineTo(q.x + Math.cos(an) * R, q.y + Math.sin(an) * R); c.stroke(); } break; }
      case 'swirl': c.lineWidth = 2; c.beginPath(); c.arc(q.x, q.y, R * (.6 + .3 * Math.sin(p.p * 6)), p.p * 6, p.p * 6 + 4); c.stroke(); c.beginPath(); c.arc(q.x, q.y, R * (.9 - .2 * Math.sin(p.p * 6)), -p.p * 5, -p.p * 5 + 3); c.stroke(); break;
      case 'flame': case 'void': { const g = c.createRadialGradient(q.x, q.y, 0, q.x, q.y, R); g.addColorStop(0, p.k === 'void' ? 'rgba(0,0,0,0)' : p.core); g.addColorStop(1, 'rgba(0,0,0,0)'); c.fillStyle = p.k === 'void' ? p.col : g; c.globalAlpha = a * .5; c.beginPath(); c.arc(q.x, q.y, R, 0, 7); c.fill(); break; }
    }
  }
  c.restore();
}
