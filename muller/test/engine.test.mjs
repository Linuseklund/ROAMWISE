import { test } from 'node:test';
import assert from 'node:assert/strict';
import { BANK, DEFAULTS, PARAMS, CHOICES, readPattern, soundParams } from '../sounds.js';
import { render, rms, peak, db, goertzel, SR } from './measure.mjs';
const D = o => ({ ...DEFAULTS, sub: 0, famt: 0, comp: 0, key: 0, a: 0.001, s: 1, vol: 0, ...o });
const hz = n => 440 * 2 ** ((n - 69) / 12);

test('ljudbanken har giltiga parametrar och 16 steg', () => {
  const names = new Set();
  for (const sec of BANK) for (const s of sec.sounds) {
    assert.ok(!names.has(s[0]), s[0]); names.add(s[0]);
    assert.equal(readPattern(s[2]).length, 16, s[0]);
    for (const [k, v] of Object.entries(s[3])) {
      assert.ok(k in PARAMS || k in CHOICES, `${s[0]}: ${k}`);
      if (k in PARAMS) assert.ok(v >= PARAMS[k][1] && v <= PARAMS[k][2], `${s[0]}: ${k}=${v}`); else assert.ok(CHOICES[k][1][v], `${s[0]}: ${k}=${v}`);
    }
  }
});

test('stämningen håller inom 5 cent', () => {
  for (const note of [29, 41, 53]) {
    const { L } = render(D({ w1: 0, cut: 9000, fdrv: 0, res: 0 }), { note, seconds: 3 }), f = hz(note);
    let best = 0, bf = 0; for (let c = -20; c <= 20; c++) { const q = f * 2 ** (c / 1200), m = goertzel(L, q, SR, 3 * SR); if (m > best) { best = m; bf = c; } }
    assert.ok(Math.abs(bf) <= 5, `ton ${note}: ${bf} cent`);
  }
});

test('subben ligger en oktav under tonen', () => {
  const { L } = render(D({ w1: 0, sub: 1, cut: 40 }), { note: 41, seconds: 2 });
  assert.ok(goertzel(L, hz(29), SR) > 4 * goertzel(L, hz(41), SR));
});

test('vikning ligger minst 55 dB under grundtonen', () => {
  const note = 60, f = hz(note), { L } = render(D({ w1: 2, cut: 10000, fdrv: 0, res: 0, key: 1 }), { note, seconds: 3 }), ref = goertzel(L, f, SR, 3 * SR);
  let worst = -200; for (let k = 1.37; k < 60; k += 1.13) { const q = f * (k % 1 < 0.15 || k % 1 > 0.85 ? k + 0.4 : k); if (q > 16000) break; worst = Math.max(worst, db(goertzel(L, q, SR, 3 * SR) / ref)); }
  assert.ok(worst < -55, `${worst.toFixed(1)} dB`);
});

test('varje ljud låter, håller sig under taket och tystnar', async t => {
  for (const sec of BANK) for (const s of sec.sounds) {
    const { L, R } = render(soundParams(s), { note: 41, seconds: 3, off: 0.5 }), all = Math.max(peak(L), peak(R));
    assert.ok(L.every(Number.isFinite), s[0]); assert.ok(all < 0.98 && all > 0.1, `${s[0]} topp ${all}`);
    const tail = db(rms(L, Math.round(2.8 * SR))); assert.ok(tail < -50, `${s[0]} svans ${tail.toFixed(1)}`);
  }
});

test('inga knäppar när en ton slås om', () => {
  // Högsta hoppet mellan två sampel vid omslag får inte vara mycket större än i den liggande tonen
  const p = D({ w1: 0, cut: 3000, sub: 0.5 }), hold = render(p, { seconds: 1 }).L, seq = render(p, { pattern: 'orgel', seconds: 4, seq: { gate: 0.9 } }).L;
  const jump = (x, a) => { let m = 0; for (let i = a + 2; i < x.length; i++) m = Math.max(m, Math.abs(x[i] - 2 * x[i - 1] + x[i - 2])); return m; };
  assert.ok(jump(seq, 200) < 0.05, `${jump(seq, 200)} mot ${jump(hold, 4000)}`);
});

test('basen är mono under 100 Hz', () => {
  const s = BANK.find(x => x.id === 'reese').sounds.find(x => x[0] === 'Getingbo'), { L, R } = render(soundParams(s), { note: 41, seconds: 3 });
  const side = L.map((v, i) => (v - R[i]) / 2), mid = L.map((v, i) => (v + R[i]) / 2);
  assert.ok(db(goertzel(side, hz(29), SR) / goertzel(mid, hz(29), SR)) < -20);
  assert.ok(rms(side, SR) > 0.01, 'men den ska vara bred högre upp');
});

test('mönstret går i takt', () => {
  const { e } = render(soundParams(BANK[0].sounds[0]), { pattern: 'vila', bpm: 120, seconds: 0.01, seq: { swing: 0 } }), b = new Float32Array(16), c = new Float32Array(16), at = {};
  for (let i = 0; i < 4 * SR / 16; i++) { e.process(b, c, 16); const s = e.info().step; if (!(s in at)) at[s] = i * 16 / SR + 0.01; }
  for (let s = 1; s < 16; s++) assert.ok(Math.abs(at[s] - s * 0.125) < 0.004, `steg ${s}: ${at[s]}`);
});

test('inspelning lägger tonerna på rätt steg och binder långa toner', () => {
  const { e } = render(soundParams(BANK[0].sounds[0]), { note: null, seconds: 0.001 }), b = new Float32Array(16), c = new Float32Array(16), run = s => { for (let i = 0; i < s * SR / 16; i++) e.process(b, c, 16); };
  e.msg({ seq: { steps: Array.from({ length: 16 }, () => ({ on: 0, n: 0, a: 0, s: 0 })), bpm: 120, root: 41, rec: true, swing: 0 } }); e.msg({ play: true });
  run(0.51); e.msg({ on: 44 }); run(0.05); e.msg({ off: 44 }); run(0.44); e.msg({ on: 41 }); run(0.33); e.msg({ off: 41 }); run(0.1);
  const st = e.info().rec, on = st.map((s, i) => s.on ? i + ':' + s.n + (s.s ? '~' : '') : '').filter(Boolean);
  assert.deepEqual(on, ['4:3', '8:0~', '9:0~', '10:0']);
});

test('trummorna dämpar basen på kicken', () => {
  const p = D({ w1: 0, cut: 3000 }), seq = { steps: Array.from({ length: 16 }, (_, i) => ({ on: 1, n: 0, a: 0, s: i < 15 ? 1 : 0 })) };
  const go = pump => { const { e } = render(p, { note: null, seconds: 0.001 }); e.msg({ seq: { ...seq, bpm: 120, root: 53, kick: true, pump } }); e.msg({ play: true }); const a = new Float32Array(SR * 2), b = new Float32Array(SR * 2); e.process(a, b, SR * 2); return goertzel(a, hz(53), Math.round(1.01 * SR), Math.round(1.09 * SR)); };
  assert.ok(go(1) < go(0) * 0.65);
});
