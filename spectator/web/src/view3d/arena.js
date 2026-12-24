// Procedural arena (no game art): a runed crystal disc, floating shards, light beams and a gradient sky, coloured per stage id.
import * as THREE from 'three';
import { crystalPoint } from './crystal.js';
import { stagePalette } from '../stagepal.js';

export const ARENA_M = 26;
function canvasTex(size, draw) {
  const c = document.createElement('canvas'); c.width = c.height = size; draw(c.getContext('2d'), size);
  const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 4; return t;
}
export function buildArena(scene, stageId, { quality = 1 } = {}) {
  const pal = stagePalette(stageId), col = (l, s = 60) => new THREE.Color().setHSL(pal.hue / 360, s / 100, l / 100);
  const g = new THREE.Group(); scene.add(g);
  scene.background = new THREE.Color().setHSL(pal.base / 360, .6, .06); scene.fog = new THREE.FogExp2(new THREE.Color().setHSL(pal.base / 360, .6, .09).getHex(), 0.008);
  // sky dome gradient
  const sky = canvasTex(256, (c, s) => { const gr = c.createLinearGradient(0, 0, 0, s); gr.addColorStop(0, pal.bg0); gr.addColorStop(.55, pal.bg1); gr.addColorStop(1, pal.floor); c.fillStyle = gr; c.fillRect(0, 0, s, s);
    for (let i = 0; i < 160; i++) { c.fillStyle = `rgba(255,255,255,${Math.random() * .8})`; c.fillRect(Math.random() * s, Math.random() * s * .6, 1.2, 1.2); } });
  const dome = new THREE.Mesh(new THREE.SphereGeometry(180, 24, 16), new THREE.MeshBasicMaterial({ map: sky, side: THREE.BackSide, fog: false })); g.add(dome);
  // floor texture: rings, spokes, rune ticks
  const tex = canvasTex(1024, (c, s) => {
    const h = s / 2; c.fillStyle = `hsl(${pal.base} 55% 11%)`; c.fillRect(0, 0, s, s);
    const rg = c.createRadialGradient(h, h, 0, h, h, h); rg.addColorStop(0, 'rgba(255,255,255,.12)'); rg.addColorStop(1, 'rgba(0,0,0,.4)'); c.fillStyle = rg; c.fillRect(0, 0, s, s);
    c.strokeStyle = pal.lineDim; c.lineWidth = 2; for (let r = 1; r <= 6; r++) { c.beginPath(); c.arc(h, h, h * r / 6.2, 0, 7); c.stroke(); }
    c.strokeStyle = pal.line; c.lineWidth = 3; c.beginPath(); c.arc(h, h, h * .96, 0, 7); c.stroke(); c.lineWidth = 1.4; c.beginPath(); c.arc(h, h, h * .88, 0, 7); c.stroke();
    c.lineWidth = 1.2; c.strokeStyle = pal.lineDim; for (let i = 0; i < 24; i++) { const a = i * Math.PI / 12; c.beginPath(); c.moveTo(h + Math.cos(a) * h * .2, h + Math.sin(a) * h * .2); c.lineTo(h + Math.cos(a) * h * .96, h + Math.sin(a) * h * .96); c.stroke(); }
    c.strokeStyle = pal.line; c.lineWidth = 2; for (let i = 0; i < 72; i++) { const a = i * Math.PI / 36, r0 = h * .89, r1 = h * (i % 3 ? .92 : .95); c.beginPath(); c.moveTo(h + Math.cos(a) * r0, h + Math.sin(a) * r0); c.lineTo(h + Math.cos(a) * r1, h + Math.sin(a) * r1); c.stroke(); }
    c.save(); c.translate(h, h); c.globalAlpha = .55; c.strokeStyle = pal.accent; c.lineWidth = 2; c.beginPath(); for (let i = 0; i < 4; i++) { const a = i * Math.PI / 2 - Math.PI / 2; c.lineTo(Math.cos(a) * h * .22, Math.sin(a) * h * .22); c.lineTo(Math.cos(a + Math.PI / 4) * h * .07, Math.sin(a + Math.PI / 4) * h * .07); } c.closePath(); c.stroke(); c.restore();
  });
  const floor = new THREE.Mesh(new THREE.CircleGeometry(ARENA_M, 96), new THREE.MeshStandardMaterial({ map: tex, roughness: .6, metalness: .1, emissive: new THREE.Color(0xffffff), emissiveMap: tex, emissiveIntensity: .42 }));
  floor.rotation.x = -Math.PI / 2; g.add(floor);
  const rim = new THREE.Mesh(new THREE.RingGeometry(ARENA_M - 0.2, ARENA_M + 0.5, 128), new THREE.MeshBasicMaterial({ color: col(62, 85), transparent: true, opacity: .85, blending: THREE.AdditiveBlending, depthWrite: false, fog: false }));
  rim.rotation.x = -Math.PI / 2; rim.position.y = 0.03; g.add(rim);
  const under = new THREE.Mesh(new THREE.CylinderGeometry(ARENA_M + .5, ARENA_M * .7, 3, 64, 1, true), new THREE.MeshStandardMaterial({ color: col(8, 40), roughness: .8, side: THREE.DoubleSide })); under.position.y = -1.5; g.add(under);
  // crystal shards around the rim + beams
  const n = quality > .6 ? 22 : 12, shard = new THREE.OctahedronGeometry(1, 0), mat = new THREE.MeshStandardMaterial({ color: col(55, 70), emissive: col(40, 90), emissiveIntensity: .9, roughness: .15, metalness: .2, flatShading: true });
  const shards = new THREE.InstancedMesh(shard, mat, n), m4 = new THREE.Matrix4(), q = new THREE.Quaternion(), e = new THREE.Euler(), data = [];
  for (let i = 0; i < n; i++) { const a = (i / n) * Math.PI * 2 + Math.random() * .2, r = ARENA_M + 3 + Math.random() * 9, s = 1.2 + Math.random() * 2.6; data.push({ a, r, s, y: 2 + Math.random() * 8, ph: Math.random() * 6 }); }
  shards.userData.data = data; g.add(shards);
  const beams = new THREE.Group(); const bm = new THREE.MeshBasicMaterial({ color: col(70, 95), transparent: true, opacity: .07, blending: THREE.AdditiveBlending, depthWrite: false, fog: false, side: THREE.DoubleSide });
  for (let i = 0; i < 9; i++) { const a = (i / 9) * Math.PI * 2 + .3, b = new THREE.Mesh(new THREE.CylinderGeometry(.4, 2.2, 90, 12, 1, true), bm); b.position.set(Math.cos(a) * (ARENA_M + 10), 40, Math.sin(a) * (ARENA_M + 10)); b.rotation.set(Math.sin(a) * .2, 0, -Math.cos(a) * .2); beams.add(b); }
  g.add(beams);
  // dust motes
  const N = quality > .6 ? 260 : 120, pos = new Float32Array(N * 3); for (let i = 0; i < N; i++) { const a = Math.random() * 7, r = Math.random() * ARENA_M * 1.2; pos[i * 3] = Math.cos(a) * r; pos[i * 3 + 1] = Math.random() * 14; pos[i * 3 + 2] = Math.sin(a) * r; }
  const dust = new THREE.Points(new THREE.BufferGeometry().setAttribute('position', new THREE.BufferAttribute(pos, 3)), new THREE.PointsMaterial({ color: col(85, 80), map: crystalPoint(), size: .24, transparent: true, opacity: .7, blending: THREE.AdditiveBlending, depthWrite: false })); g.add(dust);
  // lights
  scene.add(new THREE.HemisphereLight(0xffffff, 0x555560, 1.15))   // neutral light: models keep their true colours
  const sun = new THREE.DirectionalLight(0xffffff, 2.2); sun.position.set(14, 26, 10); scene.add(sun);
  const rimL = new THREE.DirectionalLight(0xffffff, 0.8); rimL.position.set(-18, 8, -14); scene.add(rimL);
  let t = 0;
  return {
    group: g, pal,
    hideFloor() { floor.visible = false; rim.visible = false; under.visible = false; },
    setRadius(r) { g.scale.set(r / ARENA_M, 1, r / ARENA_M); },
    update(dt, reduced) {
      t += dt; if (reduced) return;
      for (let i = 0; i < n; i++) { const d = data[i]; e.set(t * .3 + d.ph, t * .5 + d.ph, 0); q.setFromEuler(e); m4.compose(new THREE.Vector3(Math.cos(d.a) * d.r, d.y + Math.sin(t * .6 + d.ph) * .7, Math.sin(d.a) * d.r), q, new THREE.Vector3(d.s * .5, d.s * 1.4, d.s * .5)); shards.setMatrixAt(i, m4); }
      shards.instanceMatrix.needsUpdate = true; dust.rotation.y += dt * .01; beams.rotation.y += dt * .015;
    },
    dispose() { scene.traverse((o) => { if (o.geometry) o.geometry.dispose(); if (o.material) { (Array.isArray(o.material) ? o.material : [o.material]).forEach((m) => { m.map && m.map.dispose(); m.dispose(); }); } }); },
  };
}
