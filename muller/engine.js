// Ljudmotorn. Samma funktion körs i en AudioWorklet, som reserv på sidan, och vid export till WAV.
// Kedja: osc 1 (med unison och FM från osc 2) + osc 2 -> stegfilter -> volymkurva -> dist, och suben ren vid sidan av.
export function createEngine(sr) {
  const OS = 2, fs = sr * OS, TAU = Math.PI * 2, CT = 16, dt = CT / sr;
  const LFO_BEATS = [8, 4, 2, 1.5, 1, 2 / 3, 0.5, 1 / 3, 0.25, 1 / 6];
  const P = {}, S = {}, STEPPED = { int: 1, sub8: 1, ftype: 1, lrate: 1, lshape: 1, ltgt: 1, dtype: 1 };
  let ready = false;
  const seq = { steps: [], bpm: 122, swing: 0, gate: 0.6, root: 36, mute: false, rec: false, kick: false, clap: false, hat: false, pump: 0 };
  let playing = false, pos = 0, next = 0, offAt = Infinity, stepNow = -1;
  let held = [], gate = false, stage = 0, env = 0, fenv = 0, penv = 0, vel = 1, acc = 0, tp = 36, pit = 36, slideMin = 0;
  let bend = 0, skip = -1, recAt = -1, recNote = 0, recorded = null;
  let pend = null, kg = 1, clock = 0, lfoFree = 0, lfoV = 0, rndV = 0, rndN = -1, quiet = 0;
  let p1 = 0, p2 = 0, ps = 0;
  const up = new Float64Array([0.13, 0.41, 0.67, 0.89]), uinc = new Float64Array(4);
  const UD = [-1, -0.53, 0.59, 1.04], UL = [0.95, 0.3, 0.7, 0.05];
  const fl = new Float64Array(4), fr = new Float64Array(4);
  let g = 0.01, gt = 0.01;

  // Halvbandsfilter för nedsampling, två allpasskedjor
  const HA = [0.07711507983241622, 0.4820706250610472, 0.7968204713315797, 0.9412514277740471];
  const HB = [0.2659685265210946, 0.6651041532634957, 0.8841015085506159, 0.9820054141886075];
  function half() {
    const xa = new Float64Array(4), ya = new Float64Array(4), xb = new Float64Array(4), yb = new Float64Array(4);
    return (first, second) => {
      let a = second, b = first;
      for (let i = 0; i < 4; i++) { const o = xa[i] + HA[i] * (a - ya[i]); xa[i] = a; ya[i] = o; a = o; }
      for (let i = 0; i < 4; i++) { const o = xb[i] + HB[i] * (b - yb[i]); xb[i] = b; yb[i] = o; b = o; }
      return (a + b) * 0.5;
    };
  }
  const dL = half(), dR = half();

  let dcxL = 0, dcyL = 0, dcxR = 0, dcyR = 0, sh1 = 0, sh2 = 0, cEnv = 0, cGain = 1;
  const cho = new Float64Array(4096); let choI = 0, choHp = 0;
  const RL = [1031, 1327, 1523, 1871].map(n => Math.round(n * sr / 44100)), rb = RL.map(n => new Float64Array(n)), ri = [0, 0, 0, 0], rlp = [0, 0, 0, 0];
  let rhp = 0;

  const blep = (q, d) => { if (q < d) { q /= d; return q + q - q * q - 1; } if (q > 1 - d) { q = (q - 1) / d; return q * q + q + q + 1; } return 0; };
  const saw = (p, d) => { let q = p + 0.5; if (q >= 1) q -= 1; return (2 * q - 1 - blep(q, d)) * 0.85; };
  const sqr = (p, d) => { let q = p + 0.5; if (q >= 1) q -= 1; return ((p < 0.5 ? 1 : -1) + blep(p, d) - blep(q, d)) * 0.7; };
  const tri = p => p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4;
  function wave(p, d, w) {                      // 0 sinus, 1 triangel, 2 såg, 3 fyrkant
    if (w <= 0.001) return Math.sin(TAU * p);
    if (w <= 1) { const s = Math.sin(TAU * p); return s + (tri(p) - s) * w; }
    if (w <= 2) { const t = tri(p); return t + (saw(p, d) - t) * (w - 1); }
    const s = saw(p, d); return s + (sqr(p, d) - s) * (w - 2);
  }
  const clip = x => x < -1 ? -1 : x > 1 ? 1 : x;
  function shape(x, t) {
    if (t === 0) return Math.tanh(x + 0.22) - 0.2165;
    if (t === 1) { const c = clip(x * 0.67); return 1.5 * c - 0.5 * c * c * c; }
    return Math.sin(x * 1.1);
  }

  function start(n) {
    p1 = p2 = ps = 0; tp = pit = n.note; vel = n.acc ? 1.12 : 0.55 + 0.4 * n.vel; acc = n.acc ? 1 : 0;
    env = 0; stage = 1; fenv = 1; penv = 1; kg = 1; gate = !n.off;
    if (n.off) stage = 4;
    if (!playing) { lfoFree = 0; rndN = -1; }
  }
  function trigger(note, v, a) {
    slideMin = 0; quiet = 0;
    const n = { note, vel: v, acc: a, off: false };
    if (env > 0.01) { pend = n; gate = true; } else start(n);     // tona ut den gamla på 2 ms så att inget knäpper
  }
  function release() { gate = false; if (pend) pend.off = true; else if (stage) stage = 4; }
  function legato(note, min) { if (pend) pend.note = note; else tp = note; slideMin = min; }

  // Inspelning: tonen hamnar på närmaste steg, och en ton som hålls binds över till nästa
  function write(i, note) {
    const len = seq.steps.length, prev = (i + len - 1) % len;
    if (recAt === i && recNote === note) return;
    if (recAt === prev && recNote === note) seq.steps[prev].s = 1;
    seq.steps[i] = { on: 1, n: note - seq.root, a: 0, s: 0 };
    recAt = i; recNote = note; recorded = seq.steps;
  }

  // Trummor
  let kT = 9, kP = 0, cT = 9, hT = 9, hD = 0.03, hV = 0, duck = 0, nl = 0, nh = 0, cb1 = 0, cb2 = 0;
  function drums(i) {
    if (seq.kick && i % 4 === 0) { kT = 0; kP = 0; duck = 1; }
    if (seq.clap && i % 8 === 4) cT = 0;
    if (seq.hat && i % 4 === 2) { hT = 0; hD = 0.075; hV = 0.2; } else if (seq.hat && i % 2 === 1) { hT = 0; hD = 0.018; hV = 0.07; }
  }
  function drumSample() {
    const d = 1 / sr; let o = 0;
    if (kT < 0.5) { kP += (47 + 150 * Math.exp(-kT / 0.022)) * d; o += Math.tanh(1.5 * Math.sin(TAU * kP) * Math.exp(-kT / 0.13)) * 0.62 + (kT < 0.004 ? 0.12 * (1 - kT / 0.004) : 0); kT += d; }
    if (cT < 0.3 || hT < 0.3) {
      const w = Math.random() * 2 - 1;
      if (cT < 0.3) {                                                    // tre snabba slag och en svans, bandpass kring 1,3 kHz
        const e = cT < 0.03 ? Math.exp(-(cT % 0.0105) / 0.004) : Math.exp(-(cT - 0.03) / 0.055), k = 2 * Math.sin(Math.PI * 1300 / sr);
        cb1 += k * cb2; const hi = w * e - cb1 - 0.7 * cb2; cb2 += k * hi; o += cb2 * 0.34; cT += d;
      }
      if (hT < 0.3) { nl += (w - nl) * 0.62; const x = w - nl; nh += (x - nh) * 0.5; o += (x - nh) * Math.exp(-hT / hD) * hV * 2.2; hT += d; }
    }
    return o;
  }

  function fire(n) {
    const len = seq.steps.length; if (!len) return;
    const i = n % len, st = seq.steps[i], prev = seq.steps[(i + len - 1) % len], nx = seq.steps[(i + 1) % len];
    stepNow = i; drums(i);
    if (held.length) { if (seq.rec) write(i, held[held.length - 1]); return; }   // den som spelar går före mönstret
    if (seq.mute || skip === n) return;
    if (!st.on) { if (gate) release(); offAt = Infinity; return; }
    const note = seq.root + st.n;
    if (n > 0 && prev.on && prev.s && gate) legato(note, 0.05); else trigger(note, 0.8, st.a);
    offAt = st.s && nx.on ? Infinity : pos + seq.gate;
  }

  // Räknas om var 16:e sampel: sekvens, kurvor, LFO och filterfrekvens
  let inc1 = 0, inc2 = 0, incS = 0, uLev = 0, uNorm = 1, fmI = 0, mix2 = 0, oscN = 1, fin = 1, fout = 1, kres = 0, dg = 1, dw = 0, dc = 1, tap = 1, aStep = 0, lfoAmp = 1, nz = 0;
  function tick() {
    for (const k in P) S[k] = STEPPED[k] ? P[k] : S[k] + (P[k] - S[k]) * 0.05;
    clock += dt;
    const beat = dt * seq.bpm / 60;
    if (playing) {
      if (pos >= offAt) { release(); offAt = Infinity; }
      while (pos >= next + (next & 1 ? seq.swing * 0.5 : 0)) { fire(next); next++; }
      pos += beat * 4;
    }
    lfoFree += beat;
    if (pend) { kg -= dt / 0.002; if (kg <= 0) { const n = pend; pend = null; start(n); } }

    let target = env;
    if (stage === 1) { env += (1.25 - env) * (1 - Math.exp(-dt * 1.6 / S.a)); if (env >= 1) { env = 1; stage = 2; } }
    else if (stage === 2) env += (S.s - env) * (1 - Math.exp(-dt * 3.5 / S.d));
    else if (stage === 4) { env += (0 - env) * (1 - Math.exp(-dt * 4.5 / S.r)); if (env < 1e-4) { env = 0; stage = 0; } }
    aStep = env - target;
    fenv *= Math.exp(-dt * 3.2 / (S.fdec * (acc ? 0.75 : 1)));
    penv *= Math.exp(-dt / 0.018);
    duck *= Math.exp(-dt / 0.11);

    const gl = Math.max(S.glide, slideMin);
    pit = gl < 0.002 ? tp : pit + (tp - pit) * (1 - Math.exp(-dt * 3.5 / gl));
    const f = 440 * Math.pow(2, (pit + bend + S.punch * 26 * penv - 69) / 12);
    const drift = c => Math.pow(2, c / 1200);
    inc1 = f * drift(1.6 * Math.sin(clock * 0.71)) / fs;
    inc2 = f * drift(S.det + 1.6 * Math.sin(clock * 0.53 + 2)) * Math.pow(2, S.int / 12) / fs;
    incS = f * (S.sub8 ? 0.5 : 1) / fs;
    uLev = Math.min(1, S.uni * 5) * 0.55; uNorm = 1 / Math.sqrt(1 + 2.2 * uLev * uLev);
    for (let i = 0; i < 4; i++) uinc[i] = f * drift(UD[i] * (3 + S.uni * 34) + 1.2 * Math.sin(clock * (0.37 + i * 0.13) + i)) / fs;

    // LFO: låst till takten när sekvensen går, annars från anslaget
    const per = LFO_BEATS[S.lrate], b = (playing ? pos / 4 : lfoFree) / per, ph = b - Math.floor(b);
    let l = 0;
    if (S.lshape === 0) l = -Math.cos(TAU * ph);
    else if (S.lshape === 1) l = 1 - 2 * ph;
    else if (S.lshape === 2) l = ph < 0.5 ? 1 : -1;
    else { const n = Math.floor(b); if (n !== rndN) { rndN = n; const h = Math.sin((n % 64) * 127.1 + 11.7) * 43758.5453; rndV = 2 * (h - Math.floor(h)) - 1; } l = rndV; }
    lfoV += (l - lfoV) * 0.09;
    const mod = lfoV * S.ldep;
    lfoAmp = S.ltgt === 2 ? 1 - S.ldep * 0.5 * (1 - lfoV) : 1;

    fmI = S.fm * S.fm * 9 * (0.25 + 0.75 * fenv);
    if (S.ltgt === 1) fmI = Math.max(0, fmI + S.ldep * 3.2 * (lfoV + 1) * 0.5);
    mix2 = S.mix2; oscN = 1 / (1 + mix2 * 0.6); nz = S.punch * penv * penv * 0.25;

    let oct = S.cutL + S.famt * 5 * fenv * (acc ? 1.25 : 1) + S.key * (pit - 40) / 12 + (S.ltgt === 0 ? mod * 2.6 : 0) + S.expr * 3;
    const fc = Math.min(sr * 0.42, Math.max(24, Math.pow(2, oct)));
    gt = Math.tan(Math.PI * fc / fs);
    kres = Math.min(4.05, S.res * 3.9 + acc * 0.25 * S.res);
    const dr = 0.45 + S.fdrv * S.fdrv * 5; fin = dr * (1 + kres * 0.42); fout = Math.pow(dr, -0.72) * 0.82;
    tap = S.ftype;
    dw = Math.min(1, S.dist * 6); dg = 1 + S.dist * S.dist * 22;
    dc = Math.pow(0.5 / Math.max(0.12, Math.abs(shape(0.5 * dg, S.dtype === 2 ? 0 : S.dtype))), 0.75);
    if (stage === 0 && !pend && !playing) quiet += CT; else quiet = 0;
  }

  function ladder(s, x) {
    const G = g / (1 + g), n = 1 / (1 + g), G2 = G * G;
    const fb = (G2 * G * s[0] + G2 * s[1] + G * s[2] + s[3]) * n;
    const u = Math.tanh((x - kres * fb) / (1 + kres * G2 * G2));
    let v = (u - s[0]) * G; const y1 = v + s[0]; s[0] = y1 + v;
    v = (y1 - s[1]) * G; const y2 = v + s[1]; s[1] = y2 + v;
    v = (y2 - s[2]) * G; const y3 = v + s[2]; s[2] = y3 + v;
    v = (y3 - s[3]) * G; const y4 = v + s[3]; s[3] = y4 + v;
    return tap === 1 ? y4 : tap === 0 ? y2 : (y1 - y2) * 1.7 + (y2 - y4) * 0.5;
  }

  let cnt = 0, eNow = 0, eInc = 0;
  const oL = [0, 0], oR = [0, 0];
  function process(L, R, n) {
    for (let i = 0; i < n; i++) {
      if (cnt === 0) { if (ready) tick(); eInc = (env - eNow) / (CT * OS); }
      cnt = (cnt + 1) % CT;
      if (!ready || quiet > sr * 3) { L[i] = R[i] = 0; eNow = env; continue; }
      for (let o = 0; o < OS; o++) {
        g += (gt - g) * 0.06; eNow += eInc;
        p2 += inc2; if (p2 >= 1) p2 -= 1;
        const b = wave(p2, inc2, S.w2);
        p1 += inc1; if (p1 >= 1) p1 -= 1;
        const pm = fmI * b / TAU;
        let q = p1 + pm; q -= Math.floor(q);
        const a = wave(q, inc1, S.w1);
        let l = a, r = a;
        if (uLev > 0.003) {
          for (let k = 0; k < 4; k++) {
            up[k] += uinc[k]; if (up[k] >= 1) up[k] -= 1;
            let uq = up[k] + pm; uq -= Math.floor(uq);
            const u = wave(uq, uinc[k], S.w1) * uLev; l += u * UL[k]; r += u * (1 - UL[k]);
          }
          l *= uNorm; r *= uNorm;
        }
        const z = nz > 1e-4 ? (Math.random() * 2 - 1) * nz : 0;
        l = ladder(fl, ((l + b * mix2) * oscN + z) * fin) * fout;
        r = ladder(fr, ((r + b * mix2) * oscN + z) * fin) * fout;
        const amp = eNow * vel * kg * lfoAmp;
        l *= amp; r *= amp;
        if (dw > 0.001) { l += (shape(l * dg, S.dtype) * dc - l) * dw; r += (shape(r * dg, S.dtype) * dc - r) * dw; }
        ps += incS; if (ps >= 1) ps -= 1;
        const sb = Math.tanh(1.3 * Math.sin(TAU * ps)) * 0.95 * S.sub * eNow * vel * kg;
        oL[o] = l + sb; oR[o] = r + sb;
      }
      let l = dL(oL[0], oL[1]), r = dR(oR[0], oR[1]);
      const hpC = 1 - TAU * 14 / sr;
      let y = l - dcxL + hpC * dcyL; dcxL = l; dcyL = y; l = y;
      y = r - dcxR + hpC * dcyR; dcxR = r; dcyR = y; r = y;

      // Kompressor
      const pk = Math.max(Math.abs(l), Math.abs(r));
      cEnv += (pk - cEnv) * (pk > cEnv ? 1 / (0.004 * sr) : 1 / (0.14 * sr));
      if ((i & 7) === 0) {
        const th = -4 - 20 * S.comp, db = 20 * Math.log10(cEnv + 1e-6), over = Math.max(0, db - th);
        cGain = Math.pow(10, (-over * 0.72 * Math.min(1, S.comp * 3) + S.comp * 9) / 20);
      }
      l *= cGain; r *= cGain;

      // Bredd: allt under cirka 160 Hz hålls i mitten
      let m = (l + r) * 0.5, s = (l - r) * 0.5; const k = TAU * 160 / sr;
      cho[choI] = m;
      const dly = sr * (0.009 + 0.0028 * Math.sin(TAU * 0.43 * clock)), rp = choI - dly, r0 = Math.floor(rp), fq = rp - r0;
      const c = cho[(r0 + 8192) & 4095] * (1 - fq) + cho[(r0 + 8193) & 4095] * fq; choI = (choI + 1) & 4095;
      s += c * S.wid * 0.75;
      sh1 += (s - sh1) * k; s -= sh1; sh2 += (s - sh2) * k; s -= sh2;
      l = m + s; r = m - s;

      // Rum: litet efterklangsnät utan bas
      if (S.room > 0.002) {
        rhp += (m - rhp) * TAU * 220 / sr; const x = (m - rhp) * 0.5;
        const a0 = rb[0][ri[0]], a1 = rb[1][ri[1]], a2 = rb[2][ri[2]], a3 = rb[3][ri[3]], h = 0.5 * 0.86;
        const f0 = (a0 + a1 + a2 + a3) * h, f1 = (a0 - a1 + a2 - a3) * h, f2 = (a0 + a1 - a2 - a3) * h, f3 = (a0 - a1 - a2 + a3) * h;
        rlp[0] += (f0 - rlp[0]) * 0.38; rlp[1] += (f1 - rlp[1]) * 0.38; rlp[2] += (f2 - rlp[2]) * 0.38; rlp[3] += (f3 - rlp[3]) * 0.38;
        for (let j = 0; j < 4; j++) { rb[j][ri[j]] = x + rlp[j] + 1e-18; ri[j] = (ri[j] + 1) % RL[j]; }
        l += (a0 + a2) * S.room * 1.3; r += (a1 + a3) * S.room * 1.3;
      }
      const vol = S.volG * (1 - seq.pump * duck * 0.9), dr = playing || kT < 0.5 ? drumSample() : 0; l = l * vol + dr; r = r * vol + dr;
      // Mjukt tak
      L[i] = Math.abs(l) < 0.6 ? l : Math.sign(l) * (0.6 + 0.37 * Math.tanh((Math.abs(l) - 0.6) / 0.37));
      R[i] = Math.abs(r) < 0.6 ? r : Math.sign(r) * (0.6 + 0.37 * Math.tanh((Math.abs(r) - 0.6) / 0.37));
    }
  }

  return {
    process,
    msg(m) {
      if (m.p) {
        for (const k in m.p) P[k] = m.p[k];
        P.cutL = Math.log2(P.cut); P.volG = Math.pow(10, P.vol / 20) * 0.62;
        if (P.expr == null) P.expr = 0;
        if (!ready) { for (const k in P) S[k] = P[k]; ready = true; }
      }
      if (m.seq) Object.assign(seq, m.seq);
      if ('expr' in m) P.expr = m.expr;
      if ('bend' in m) bend = m.bend;
      if ('play' in m) {
        if (m.play && !playing) { playing = true; pos = 0; next = 0; offAt = Infinity; quiet = 0; skip = recAt = -1; }
        if (!m.play && playing) { playing = false; stepNow = -1; if (!held.length) release(); }
      }
      if (m.on != null) {
        const leg = held.length > 0 && gate; held = held.filter(x => x !== m.on); held.push(m.on); offAt = Infinity;
        if (leg) legato(m.on, 0); else trigger(m.on, m.vel ?? 0.8, false);
        if (playing && seq.rec) { const n = Math.max(0, Math.round(pos)); recAt = -1; write(n % seq.steps.length, m.on); skip = n >= next ? n : -1; }
      }
      if (m.off != null && held.includes(m.off)) { held = held.filter(x => x !== m.off); if (held.length) legato(held[held.length - 1], 0); else release(); }
      if (m.panic) { held = []; release(); }
    },
    info() { const o = { step: stepNow, note: tp, f: 440 * Math.pow(2, (pit - 69) / 12), env: stage === 4 ? env * 0.99 : env, on: gate, rec: recorded }; recorded = null; return o; }
  };
}
