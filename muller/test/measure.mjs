// Mätverktyg för proven
import { createEngine } from '../engine.js';
import { readPattern } from '../sounds.js';
export const SR = 44100;
export function render(p, { seconds = 2, note = 41, off = null, pattern = null, root = 41, bpm = 122, seq = {}, sr = SR } = {}) {
  const e = createEngine(sr), n = Math.round(seconds * sr), L = new Float32Array(n), R = new Float32Array(n);
  e.msg({ p, seq: { steps: pattern ? readPattern(pattern) : [], root, bpm, gate: 0.6, swing: 0.1, ...seq } });
  if (pattern) e.msg({ play: true }); else if (note != null) e.msg({ on: note });
  const offN = off == null ? -1 : Math.round(off * sr / 128) * 128;
  for (let i = 0; i < n; i += 128) {
    if (i === offN) e.msg({ off: note });
    const m = Math.min(128, n - i); e.process(L.subarray(i, i + m), R.subarray(i, i + m), m);
  }
  return { L, R, e };
}
export const rms = (x, a = 0, b = x.length) => { let s = 0; for (let i = a; i < b; i++) s += x[i] * x[i]; return Math.sqrt(s / (b - a)); };
export const peak = x => x.reduce((m, v) => Math.max(m, Math.abs(v)), 0);
export const db = v => 20 * Math.log10(v + 1e-12);
export function goertzel(x, f, a = 0, b = x.length, sr = SR) { let re = 0, im = 0, w = 0; for (let i = a; i < b; i++) { const h = 0.5 - 0.5 * Math.cos(2 * Math.PI * (i - a) / (b - a)); re += x[i] * h * Math.cos(2 * Math.PI * f * i / sr); im += x[i] * h * Math.sin(2 * Math.PI * f * i / sr); w += h; } return 2 * Math.hypot(re, im) / w; }
// Hörselvägd nivå enligt BS.1770 (K-vägning vid 48 kHz)
export function lufs(L, R) {
  const f = (x, b, a) => { let x1 = 0, x2 = 0, y1 = 0, y2 = 0; return x.map(v => { const y = b[0] * v + b[1] * x1 + b[2] * x2 - a[0] * y1 - a[1] * y2; x2 = x1; x1 = v; y2 = y1; y1 = y; return y; }); };
  const k = x => f(f(Float64Array.from(x), [1.53512485958697, -2.69169618940638, 1.19839281085285], [-1.69065929318241, 0.73248077421585]), [1, -2, 1], [-1.99004745483398, 0.99007225036621]);
  const a = k(L), b = k(R), n = Math.round(0.4 * 48000), g = [];
  for (let i = 0; i + n <= a.length; i += n / 4) { const p = rms(a, i, i + n) ** 2 + rms(b, i, i + n) ** 2; g.push(p); }
  const top = Math.max(...g), on = g.filter(p => p > top / 10); return -0.691 + 10 * Math.log10(on.reduce((s, p) => s + p, 0) / on.length);
}
