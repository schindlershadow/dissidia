// Per-stage colour mood (generated, not game art): each stage id gets its own hue so the arenas feel different.
const HUES = { 0: 38, 1: 280, 3: 265, 4: 205, 5: 190, 6: 20, 7: 150, 8: 300, 9: 195, 10: 330, 11: 250, 12: 48, 15: 225, 16: 175, 17: 12, 18: 160, 19: 215, 20: 185, 21: 285 };
export function stagePalette(id) {
  const hue = HUES[id] ?? ((id * 47) % 360);
  const base = 228 + ((((hue - 228) % 360) + 540) % 360 - 180) * 0.22;   // always navy/indigo, only tinted by the stage
  const hsl = (h, s, l, a = 1) => `hsla(${(h + 360) % 360}, ${s}%, ${l}%, ${a})`;
  return {
    hue, base, bg0: hsl(base, 60, 5), bg1: hsl(base, 55, 12), floor: hsl(base, 45, 14), line: hsl(hue, 70, 62), lineDim: hsl(hue, 60, 40, .55), glow: hsl(hue, 90, 65), accent: hsl(hue + 40, 85, 70),
    hex: (l = 55) => hsl(hue, 70, l), css: { bg: hsl(base, 55, 8) },
  };
}
