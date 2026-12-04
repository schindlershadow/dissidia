// EX Burst camera: a close, low, orbiting shot of the burster and the victim. Phases follow the burster's scripts (8000 intro, 8101/8102 hits, 8500 finish, 8600 release).
export function cineShot(A, B, cine) {
  const t = cine.gt;
  const mx = (A.x + B.x) / 2, mz = (A.z + B.z) / 2, my = (A.y + B.y) / 2 + 1.25, sep = Math.hypot(A.x - B.x, A.z - B.z), th = Math.atan2(B.z - A.z, B.x - A.x);
  const side = th + Math.PI / 2 * (cine.a % 2 ? 1 : -1);
  const ph = cine.phase; let dist, h, orbit, wB = 0;
  if (ph === 0) { dist = 8.2 - 3.2 * Math.min(1, (t - cine.t0) / 2.2) ; h = 1.8; orbit = .25; }
  else if (ph === 1) { dist = Math.max(4.4, sep * 1.05 + 3.6); h = .8 + Math.sin(t * .8) * .35; orbit = Math.sin(t * .45) * .55; }
  else if (ph === 2) { dist = 4.2; h = .9; orbit = .75; wB = .55; }
  else { dist = 8.5; h = 2.4; orbit = 1.1; }
  const a = side + orbit, ly = my + (B.y - A.y) * wB * .5;
  return { px: mx + Math.cos(a) * dist, py: my - 1.25 + h + dist * .05, pz: mz + Math.sin(a) * dist, lx: mx + (B.x - mx) * wB, ly, lz: mz + (B.z - mz) * wB };
}
