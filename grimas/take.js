// A take is every channel sampled 60 times a second, so it can be replayed, layered and saved at any frame rate.
export const RATE = 60, MAX = 60;                // samples per second, longest take in seconds

export class Take {
  constructor(channels, data, name = '') {
    this.C = channels; this.data = data; this.n = Math.floor(data.length / channels);
    this.from = 0; this.to = this.length; this.name = name;
  }
  get length() { return Math.max(0, this.n - 1) / RATE; }
  at(t, k) {
    const f = Math.max(0, Math.min(this.n - 1, t * RATE)), i = Math.min(f | 0, Math.max(0, this.n - 2)), u = f - i;
    const a = this.data[i * this.C + k], b = this.data[Math.min(i + 1, this.n - 1) * this.C + k];
    return a + (b - a) * u;
  }
  copy() { const t = new Take(this.C, this.data.slice(), this.name); t.from = this.from; t.to = this.to; return t; }
  clear(list) { for (let i = 0; i < this.n; i++) for (const k of list) this.data[i * this.C + k] = 0; }
}

// Writes the live face into samples. `over` is a take to add a layer to; only channels being moved are written.
export class Recorder {
  constructor(channels, over) {
    this.C = channels; this.over = over;
    this.data = over ? over.data : new Float32Array(channels * (RATE * MAX + 1));
    this.n = 0;
  }
  start(t, values) { this.last = Math.ceil(t * RATE) - 1; this.t0 = t; this.prev = Float32Array.from(values); }
  write(t, values, moved) {
    const end = this.over ? this.over.n - 1 : RATE * MAX, i1 = Math.min(end, Math.floor(t * RATE));
    for (let i = this.last + 1; i <= i1; i++) {
      const u = t > this.t0 ? Math.min(1, (i / RATE - this.t0) / (t - this.t0)) : 1;
      for (let k = 0; k < this.C; k++) if (!this.over || moved[k]) this.data[i * this.C + k] = this.prev[k] + (values[k] - this.prev[k]) * u;
    }
    this.last = Math.max(this.last, i1); this.t0 = t; this.prev.set(values); this.n = this.last + 1;
    return i1 < end;
  }
  finish() { if (this.over) return this.over; return new Take(this.C, this.data.slice(0, this.n * this.C)); }
}

// The take that is loaded at first: a few seconds that show what the face can do.
export function sampleTake(ch, count, expressions) {
  const E = n => expressions.find(e => e.name === n).values, blink = { eyeBlink_L: 1, eyeBlink_R: 1 };
  const look = (x, y = 0) => ({ eyeLookOut_L: Math.max(0, x), eyeLookIn_R: Math.max(0, x), eyeLookIn_L: Math.max(0, -x), eyeLookOut_R: Math.max(0, -x),
    eyeLookUp_L: Math.max(0, y), eyeLookUp_R: Math.max(0, y), eyeLookDown_L: Math.max(0, -y), eyeLookDown_R: Math.max(0, -y) });
  // start, rise, hold until, fall, values
  const moves = [
    [.5, .18, .85, .35, { browInnerUp_L: .8, browInnerUp_R: .8, browOuterUp_L: .9, browOuterUp_R: .9, eyeWide_L: .5, eyeWide_R: .5 }],
    [1.15, .07, 1.25, .14, blink],
    [1.3, .5, 3.1, .6, E('Smile')], [1.5, .6, 3.0, .7, { headRoll: -.1, headYaw: .16, headPitch: .04 }],
    [2.3, .12, 2.9, .12, look(-.55, .1)], [2.95, .07, 3.05, .14, blink],
    [3.5, .25, 4.5, .45, E('Doubt')], [3.5, .45, 4.5, .6, { headYaw: -.24, headRoll: .07 }], [3.6, .1, 4.5, .12, look(.4)],
    [4.55, .07, 4.64, .14, blink],
  ];
  const n = Math.round(5.6 * RATE) + 1, data = new Float32Array(n * count), s = u => (u = Math.max(0, Math.min(1, u)), u * u * u * (u * (6 * u - 15) + 10));
  for (let i = 0; i < n; i++) for (const [a, up, b, down, v] of moves) {
    const t = i / RATE, e = s((t - a) / up) * (1 - s((t - b) / down));
    for (const k in v) data[i * count + ch[k]] = k.startsWith('head') ? data[i * count + ch[k]] + v[k] * e : Math.max(data[i * count + ch[k]], v[k] * e);
  }
  return new Take(count, data, 'Sample take');
}
