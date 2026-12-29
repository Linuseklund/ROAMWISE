"use strict";
// Knob positions and how values are written, the same as in the plug-in.
const PARAM = Object.fromEntries(DATA.params.map((p, index) => {
  const whole = !!p.items || ["octave", "tuneB", "open"].includes(p.id);
  const even = p.lo > 0 && Math.abs(p.mid / Math.sqrt(p.lo * p.hi) - 1) < 0.001; // equal ratios
  const bend = whole || even ? 1 : Math.log((p.mid - p.lo) / (p.hi - p.lo)) / Math.log(0.5);
  return [p.id, { ...p, index, whole, even, bend, items: p.id === "open" ? ["Close", "Open"] : p.items }];
}));

const clamp = (x, lo, hi) => Math.min(hi, Math.max(lo, x));

const fromTurn = (p, t) =>
  p.whole ? Math.round(p.lo + (p.hi - p.lo) * t)
  : p.even ? p.lo * (p.hi / p.lo) ** t
  : p.lo + (p.hi - p.lo) * t ** p.bend;

const toTurn = (p, v) => clamp(p.even ? Math.log(v / p.lo) / Math.log(p.hi / p.lo) : ((v - p.lo) / (p.hi - p.lo)) ** (1 / p.bend), 0, 1);

const round = (x) => (Math.abs(x % 1) === 0.5 ? 2 * Math.round(x / 2) : Math.round(x)); // halves to even
const signed = (v) => (v > 0 ? "+" : "") + v;
const percent = (v) => round(Math.fround(v * 100)) + "%";
const pitch = (v) => (v < 1000 ? round(v) + " Hz" : (v / 1000).toFixed(v < 10000 ? 2 : 1) + " kHz");
const slow = (v) => v.toFixed(v < Math.fround(0.1) ? 3 : 2) + " Hz";
const time = (v) => (v < Math.fround(0.01) ? (v * 1000).toFixed(1) + " ms" : v < 1 ? round(Math.fround(v * 1000)) + " ms" : v.toFixed(2) + " s");
const WRITE = {
  tempo: (v) => v.toFixed(1) + " BPM", octave: signed, tuneB: (v) => signed(v) + " st",
  mixAB: (v) => { const b = round(Math.fround(v * 100)); return 100 - b + "/" + b; },
  attack: time, decay: time, rvDecay: time, cutoff: pitch, distTone: pitch, dlTone: pitch, rvDamp: pitch, lfoRate: slow, phRate: slow,
  lowCut: (v) => (v <= 20.5 ? "Off" : round(v) + " Hz"), volume: (v) => (v <= -59.9 ? "Off" : v.toFixed(1) + " dB"),
};
const write = (p, v) => (p.items ? p.items[Math.round(v)] : (WRITE[p.id] ?? percent)(Math.fround(v)));
