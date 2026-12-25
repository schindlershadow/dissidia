// User settings, persisted in localStorage. Tiny observable.
const KEY = 'dissidia-spectator-settings';
const defaults = { renderer: 'auto', fx: 'full', camera: 'follow', delay: 0.4, quality: 'auto', models: 'auto', stageDetail: (typeof matchMedia === 'function' && matchMedia('(pointer: coarse)').matches) ? 'lite' : 'full' };
// stageDetail: 'full' = the disc's stage, everything | 'lite' = the disc's stage with fewer things (phones) | 'simple' = the generated stage, the disc's stage is not used (3D and 2D)
const subs = new Set();
let cur = { ...defaults };
try { cur = { ...defaults, ...JSON.parse(localStorage.getItem(KEY) || '{}') }; } catch (e) { /* private mode */ }
// the camera is a per-SESSION choice: every new visit opens matches with Follow (the all-fighters battle camera) unless the viewer picked another mode in this tab
cur.camera = 'follow'; try { cur.camera = sessionStorage.getItem(KEY + '-camera') || 'follow'; } catch (e) { /* private mode */ }
export const settings = () => cur;
export function set(patch) { cur = { ...cur, ...patch }; try { const { camera, ...persist } = cur; localStorage.setItem(KEY, JSON.stringify(persist)); if (patch.camera) sessionStorage.setItem(KEY + '-camera', patch.camera); } catch (e) { /* ignore */ } subs.forEach((f) => f(cur)); }
export const onSettings = (f) => { subs.add(f); return () => subs.delete(f); };
export const reducedMotion = () => matchMedia('(prefers-reduced-motion: reduce)').matches;
/** effects level: 'full' | 'calm' (no shake / slow-mo / particles) | 'off' */
export const fxLevel = () => (cur.fx === 'off' ? 'off' : (reducedMotion() || cur.fx === 'calm') ? 'calm' : 'full');
let gl;   // asked once: every probe makes a WebGL context, which held the page ~0.1 s each time a plate or list was built
export function webglOK() {
  if (gl !== undefined) return gl;
  try { const c = document.createElement('canvas'); gl = !!(window.WebGL2RenderingContext && c.getContext('webgl2')) || !!(window.WebGLRenderingContext && c.getContext('webgl')); } catch (e) { gl = false; }
  return gl;
}
export const use3D = () => (cur.renderer === '2d' ? false : cur.renderer === '3d' ? webglOK() : webglOK());
