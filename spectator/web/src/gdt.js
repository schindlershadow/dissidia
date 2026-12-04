// Game-time step for per-viewer smoothing (ground envelope): a paused replay must not change what is drawn.
/** elapsed GAME time since the previous sample of this viewer (0 while paused, capped for a late frame); -1 after a seek / jump back (the caller snaps). */
export function gameDt(v, s, dtWall) {
  const t = s && s.t != null ? s.t : null; if (t == null) return dtWall;
  const d = v._lastGt == null ? 0 : t - v._lastGt; v._lastGt = t;
  return (d < -1e-6 || d > 0.6) ? -1 : Math.min(d, Math.max(dtWall, 0) * 4 + 0.05);
}
