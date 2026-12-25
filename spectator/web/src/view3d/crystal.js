// The shape of every small particle (sparks, dust, motes): a cut crystal, drawn here. Without a picture THREE draws points as plain squares.
import * as THREE from 'three';
let tex = null;
export function crystalPoint() {
  if (tex) return tex; const c = document.createElement('canvas'); c.width = c.height = 64; const x = c.getContext('2d');
  const face = (fill, ...p) => { x.fillStyle = fill; x.beginPath(); p.forEach(([a, b], i) => (i ? x.lineTo(a, b) : x.moveTo(a, b))); x.fill(); };
  face('rgba(255,255,255,1)', [32, 2], [32, 26], [14, 26]); face('rgba(255,255,255,.75)', [32, 2], [50, 26], [32, 26]);
  face('rgba(255,255,255,.6)', [14, 26], [32, 26], [32, 62]); face('rgba(255,255,255,.4)', [32, 26], [50, 26], [32, 62]);
  tex = new THREE.CanvasTexture(c); tex.colorSpace = THREE.SRGBColorSpace; return tex;
}
