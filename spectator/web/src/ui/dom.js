import { reducedMotion } from '../settings.js';
export function h(tag, attrs, ...kids) {
  const el = document.createElement(tag);
  if (attrs) for (const [k, v] of Object.entries(attrs)) {
    if (v == null || v === false) continue;
    if (k === 'class') el.className = v;
    else if (k === 'style' && typeof v === 'object') { for (const [sk, sv] of Object.entries(v)) { if (sk.startsWith('--')) el.style.setProperty(sk, sv); else el.style[sk] = sv; } }
    else if (k === 'html') el.innerHTML = v;
    else if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else el.setAttribute(k, v === true ? '' : v);
  }
  for (const c of kids.flat()) if (c != null && c !== false) el.append(c.nodeType ? c : document.createTextNode(c));
  return el;
}
/** FLIP: make a layout change at once, then slide `els` from where they stood to where they stand now (a transform, so nothing is laid out again and the page does not jump) */
export function flip(els, change, ms = 320) {
  if (reducedMotion()) return change();
  const was = els.map((e) => e.getBoundingClientRect()); change();
  els.forEach((e, i) => { if (!e.isConnected) return; const now = e.getBoundingClientRect(), dx = was[i].left - now.left, dy = was[i].top - now.top; if ((dx || dy) && was[i].width) e.animate([{ transform: `translate(${dx}px,${dy}px)` }, { transform: 'none' }], { duration: ms, easing: 'cubic-bezier(.16,1,.3,1)' }); });
}
/** a number settles on its value. The element keeps its real text (screen readers, copy and its width never change); CSS [data-v] draws the moving figure over it */
export function tick(el, from, to, fmt = String, ms = 500) {
  if (reducedMotion() || from === to) return;
  const t0 = performance.now(), step = (t) => { const k = Math.min(1, (t - t0) / ms); if (k < 1 && el.isConnected) { el.dataset.v = fmt(from + (to - from) * (1 - (1 - k) ** 3)); requestAnimationFrame(step); } else delete el.dataset.v; };
  el.dataset.v = fmt(from); requestAnimationFrame(step);
}
export const $ = (s, r = document) => r.querySelector(s);
export const $$ = (s, r = document) => [...r.querySelectorAll(s)];
export const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
export const fmtNum = (n) => Math.round(n).toLocaleString('en-US');
export const fmtClock = (s) => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`;
export function fmtAgo(ms) {
  const d = (Date.now() - ms) / 1000;
  if (d < 90) return 'just now'; if (d < 3600) return `${Math.round(d / 60)} min ago`; if (d < 86400) return `${Math.round(d / 3600)} h ago`;
  return new Date(ms).toLocaleDateString(undefined, { month: 'short', day: 'numeric' });
}
export const icon = {
  sound: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9v6h4l5 4V5L8 9z"/><path d="M16.5 8.5a5 5 0 0 1 0 7M19 6a8.5 8.5 0 0 1 0 12"/></svg>',
  mute: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9v6h4l5 4V5L8 9z"/><path d="M17 9.5l5 5M22 9.5l-5 5"/></svg>',
  eye: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M1.5 12S5.5 5 12 5s10.5 7 10.5 7-4 7-10.5 7S1.5 12 1.5 12z"/><circle cx="12" cy="12" r="3"/></svg>',
  gear: '<svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="3"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9l2.1 2.1M17 17l2.1 2.1M4.9 19.1L7 17M17 7l2.1-2.1"/></svg>',
  file: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 2h8l5 5v15H6z"/><path d="M14 2v5h5"/></svg>',
  open: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M3 19V5h6l2 3h9v3"/><path d="M3 19l3-8h16l-3 8z"/></svg>',
  play: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M7 4l13 8-13 8z" fill="currentColor"/></svg>',
  pause: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 4h4v16H6zM14 4h4v16h-4z" fill="currentColor"/></svg>',
  step: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M5 5l9 7-9 7zM17 5v14" stroke-linejoin="round"/></svg>',
  cam: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M3 7h4l2-3h6l2 3h4v13H3z"/><circle cx="12" cy="13" r="4"/></svg>',
  save: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3v12M7 10l5 5 5-5M4 20h16"/></svg>',
  back: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M15 5l-7 7 7 7"/></svg>',
  full: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"/></svg>',
};
export const logoSvg = `<svg viewBox="0 0 48 48" aria-hidden="true"><defs><linearGradient id="lg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fff4cf"/><stop offset=".5" stop-color="#7fd8ff"/><stop offset="1" stop-color="#6a5cff"/></linearGradient></defs>
<path d="M24 2l13 16-13 28L11 18z" fill="url(#lg)" opacity=".95"/><path d="M24 2l13 16H11z" fill="#fff" opacity=".35"/><path d="M24 2v44M11 18l13 28M37 18L24 46" stroke="#0a1040" stroke-width=".8" fill="none" opacity=".6"/>
<path d="M24 24L2 24M24 24L46 24M24 24L8 8M24 24L40 8" stroke="#f6dc8c" stroke-width="1" opacity=".5"/></svg>`;
