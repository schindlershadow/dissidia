// The real stage from the viewer's own disc: static meshes in game coordinates (the same frame as the fighters), the sky and the far ground (they stand still, as in the game),
// see-through parts, light added on top, scrolling surfaces, the map's own fog; drawn in the game's order (docs/battle-engine/stage-objects.md "How a stage is drawn"). detail 'full' = everything, 'lite' = fewer draws for phones (no added light, less blending, no scrolling, far scenery trimmed).
import * as THREE from 'three';
import { loadStageData } from '../iso/stageload.js';
import { visibleIndex } from '../iso/stagemodel.js';
import { StageTime, floorBelow as floorOf } from '../iso/stagetime.js';

// Scenery between the camera and a fighter is dithered away (screen-door) so fighters stay visible on real stages:
// gears, pillars and railings in front of a fighter fade to a ghost while they cover it. One cheap test per fragment
// against at most 4 fighter rays.
const FADE_MAX = 4;
function fadeMaterial(mat, U) {
  mat.onBeforeCompile = (sh) => {
    Object.assign(sh.uniforms, U);
    sh.vertexShader = sh.vertexShader.replace('#include <common>', '#include <common>\nvarying vec3 vWp;').replace('#include <fog_vertex>', '#include <fog_vertex>\nvWp = (modelMatrix * vec4(transformed, 1.0)).xyz;');
    sh.fragmentShader = sh.fragmentShader.replace('#include <common>', '#include <common>\nvarying vec3 vWp; uniform vec4 uFp[' + FADE_MAX + ']; uniform vec3 uCam; uniform int uN;')
      .replace('#include <clipping_planes_fragment>', `#include <clipping_planes_fragment>
      { vec3 rv = vWp - uCam; for (int i = 0; i < ${FADE_MAX}; i++) { if (i >= uN) break; vec3 f = uFp[i].xyz - uCam; float fl = length(f); float t = dot(rv, f) / fl;
        if (t > 0.4 && t < fl - 0.9) { float ang = length(rv - f / fl * t) / max(t, 0.001); if (ang < uFp[i].w) { float hh = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453); if (hh > 0.2) discard; } } } }`);
  };
  mat.customProgramCacheKey = () => 'rsfade' + FADE_MAX;
}
/** The map's fog, by depth in front of the camera, on the finished colour (the PSP works on what it shows, not on light) */
function fogMaterial(mat, fog) {
  const was = mat.onBeforeCompile, key = mat.customProgramCacheKey(), F = { uFogC: { value: new THREE.Vector3(...fog.rgb).multiplyScalar(1 / 255) }, uFogR: { value: new THREE.Vector2(fog.near, Math.max(fog.far, fog.near + 1e-3)) } };
  mat.onBeforeCompile = (sh, r) => {
    was.call(mat, sh, r); Object.assign(sh.uniforms, F);
    sh.vertexShader = sh.vertexShader.replace('#include <common>', '#include <common>\nvarying float vFz;').replace('#include <project_vertex>', '#include <project_vertex>\nvFz = -mvPosition.z;');
    sh.fragmentShader = sh.fragmentShader.replace('#include <common>', '#include <common>\nvarying float vFz; uniform vec3 uFogC; uniform vec2 uFogR;').replace('#include <fog_fragment>', 'gl_FragColor.rgb = mix(uFogC, gl_FragColor.rgb, clamp((uFogR.y - vFz) / (uFogR.y - uFogR.x), 0.0, 1.0));');
  };
  mat.customProgramCacheKey = () => key + '|fog';
}
const lin = (x) => (x <= 0.04045 ? x / 12.92 : ((x + 0.055) / 1.055) ** 2.4);   // vertex colours are screen values like the pictures; three multiplies in linear light

export async function buildRealStage(stageId, { detail = 'full', baseY = 0, centre = [0, 0], radius = 40, onProgress = () => {} } = {}) {
  const { data, texs, layout, objects } = await loadStageData(stageId, onProgress);
  const simple = detail === 'lite';
  const main = new THREE.Group(), sky = new THREE.Group(), anim = [], mats = [], geos = [], owned = [];
  const U = { uFp: { value: Array.from({ length: FADE_MAX }, () => new THREE.Vector4()) }, uCam: { value: new THREE.Vector3() }, uN: { value: 0 } };
  const cullR = simple ? Math.max(radius * 2.4, 90) : Infinity;
  let calls = 0, tris = 0; const parts = [];
  for (const g of data.groups) {
    const t = g.tex >= 0 ? texs[g.tex] : null, add = g.alphaFlag, holes = !add && !!(g.al || (t && (t.blend || t.cut)));
    // add: light laid onto the scene (clouds, fire, shimmer). holes: anything the texture or the vertices make see-through; the game blends it in drawing order and still writes depth
    if (simple && (add || g.glow)) continue;   // skipped in the simple look
    const cn = g.al ? 4 : 3, col = new Float32Array(g.pos.length / 3 * cn); for (let i = 0; i < g.pos.length / 3; i++) { for (let k = 0; k < 3; k++) col[i * cn + k] = lin(g.col[i * 3 + k]); if (g.al) col[i * 4 + 3] = g.al[i]; }
    const { pos, uv } = g;
    let idx = g.idx, own = g.own;
    if (cullR < Infinity && g.layer !== 'sky') {   // trim far scenery: keep triangles whose first vertex is within cullR of the stage centre
      const keep = [], mine = []; for (let i = 0; i < idx.length; i += 3) { const a = idx[i] * 3; if (Math.hypot(pos[a] - centre[0], pos[a + 2] - centre[1]) <= cullR) { keep.push(idx[i], idx[i + 1], idx[i + 2]); if (own) mine.push(own[i / 3]); } }
      if (!keep.length) continue; idx = new Uint32Array(keep); if (own) own = new Int16Array(mine);
    }
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3)); geo.setAttribute('uv', new THREE.BufferAttribute(uv, 2)); geo.setAttribute('color', new THREE.BufferAttribute(col, g.al ? 4 : 3));
    geo.setIndex(new THREE.BufferAttribute(idx, 1)); geo.computeBoundingSphere(); geos.push(geo); if (own && own.some((p) => p >= 0)) { geo.index.array = idx.slice(); parts.push({ geo, idx, own }); }
    let map = t ? t.tx.clone() : null;   // own copy: the cached decode is shared between viewers / detail levels
    const scroll = !simple && g.scroll && map;
    if (map) { if (simple) { map.generateMipmaps = false; map.minFilter = THREE.LinearFilter; } map.needsUpdate = true; owned.push(map); }
    const seen = add || (simple ? !!g.al : holes);   // (reduced: only what fades out by its vertices is blended, holes in a picture are cut out)
    const mat = new THREE.MeshBasicMaterial({ map, vertexColors: true, side: g.two ? THREE.DoubleSide : THREE.FrontSide, transparent: seen, blending: add ? THREE.AdditiveBlending : THREE.NormalBlending, alphaTest: !add && !holes ? 0 : simple && !g.al ? 0.4 : ((g.alphaRef >= 0 ? g.alphaRef : 4) + .5) / 255, depthWrite: !add, fog: false, toneMapped: false, color: map || g.tex < 0 ? 0xffffff : 0x8890b8,
      polygonOffset: true, polygonOffsetFactor: 0, polygonOffsetUnits: -g.order / 2 });   // surfaces at one height: the one drawn later wins, as on the PSP
    if (g.layer !== 'sky') fadeMaterial(mat, U); if (g.fog && data.env && data.env.fog) fogMaterial(mat, data.env.fog);
    mats.push(mat);
    const mesh = new THREE.Mesh(geo, mat); mesh.frustumCulled = true;
    mesh.renderOrder = (seen ? 9 : 0) + g.order * 1e-3;
    if (g.layer === 'sky') { mat.transparent = true; mesh.frustumCulled = false; mesh.renderOrder = g.order; sky.add(mesh); }   // (all in one list, so that the order holds)
    else main.add(mesh);
    if (scroll) anim.push([map, g.scroll]);
    calls++; tris += idx.length / 3;
  }
  const time = new StageTime(data, layout), acting = new Map();   // acting: point -> the break being drawn
  /** takes the triangles of the points that are gone out */
  const show = () => { for (const p of parts) { const v = visibleIndex(p, time.gone); p.geo.index.array.set(v); p.geo.index.needsUpdate = true; p.geo.setDrawRange(0, v.length); } };
  /** the stage as it was at time t: log = the session's StageTracker */
  const setTime = (log, t) => {
    if (!layout) return; if (time.set(log, t)) show(); const acts = time.acts;
    for (const [p, b] of acts) {
      const age = t - b.t0; let a = acting.get(p);
      if (a === undefined) { if (age > 8 && t > b.t1) continue; try { a = objects.breaking(p); } catch (e) { console.warn('stage object', e.message); a = null; } acting.set(p, a); if (a) main.add(a.object); }
      if (a) { a.object.visible = age <= a.len || t <= b.t1; const at = Math.min(age, a.len); if (a.object.visible && at !== a.posed) { a.posed = at; a.pose(at); } }
    }
    for (const [p, a] of acting) if (!acts.has(p)) { if (a) a.dispose(); acting.delete(p); }
  };
  if (layout) show();
  main.position.y = -baseY;
  sky.position.y = -baseY;
  /** highest walkable surface at or below y under (x, z) in game coordinates (tests / diagnostics; scans the main layer's triangles) */
  const floorBelow = (x, z, y, without = time.gone) => floorOf(data, x, z, y, without);
  return {
    floorBelow, setTime, layout, get gone() { return time.gone; }, main, sky, calls, tris, stats: { groups: data.groups.length, tris: data.tris }, clearColor: data.env && data.env.clear, hasSky: sky.children.length > 0, bounds: data.bounds,
    /** fighters (scene metres, body centre) the scenery must not hide, and the camera */
    setFocus(pts, camPos) { const n = Math.min(FADE_MAX, pts.length); U.uN.value = n; U.uCam.value.copy(camPos); for (let i = 0; i < n; i++) { const p = pts[i], d = Math.max(1, Math.hypot(p.x - camPos.x, p.y - camPos.y, p.z - camPos.z)); U.uFp.value[i].set(p.x, p.y, p.z, 1.5 / d); } },
    update(dt, camPos) { for (const [m, s] of anim) { m.offset.x = (m.offset.x + s[0] * 60 * dt) % 1; m.offset.y = (m.offset.y + s[1] * 60 * dt) % 1; } },
    dispose() { for (const a of acting.values()) if (a) a.dispose(); acting.clear(); geos.forEach((g) => g.dispose()); mats.forEach((m) => m.dispose()); owned.forEach((m) => m.dispose()); },
  };
}
