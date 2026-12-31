"use strict";
// The plug-in's own sound engine as WebAssembly. Loaded by the worklet, by the
// dice worker, and by the page itself where a browser has neither.
globalThis.DimmaCore = class {
  constructor(wasm, sampleRate = 0, frames = 128) {
    const x = this.x = new WebAssembly.Instance(new WebAssembly.Module(wasm), {}).exports;
    x._initialize();
    this.me = x.dimmaCreate();
    const floats = (n) => new Float32Array(x.memory.buffer, x.malloc(n * 4), n);
    const ints = (n) => new Int32Array(x.memory.buffer, x.malloc(n * 4), n);
    this.values = floats(50);
    this.steps = ints(32);
    this.six = ints(6);
    if (sampleRate) {
      this.left = floats(frames);
      this.right = floats(frames);
      x.dimmaPrepare(this.me, sampleRate, frames);
    }
  }
  set(values, steps) {
    this.values.set(values);
    this.steps.set(steps);
    this.x.dimmaSet(this.me, this.values.byteOffset, this.steps.byteOffset, steps.length);
  }
  note(note, velocity) { this.x.dimmaNote(this.me, note, velocity); }
  panic() { this.x.dimmaPanic(this.me); }
  render(left, right) {
    for (let at = 0; at < left.length; at += this.left.length) {
      const n = Math.min(this.left.length, left.length - at);
      this.x.dimmaRender(this.me, this.left.byteOffset, this.right.byteOffset, n);
      left.set(this.left.subarray(0, n), at);
      right.set(this.right.subarray(0, n), at);
    }
  }
  state() {
    this.x.dimmaState(this.me, this.six.byteOffset);
    return this.six.slice();
  }
  roll(values, module, seed) {
    this.values.set(values);
    this.x.dimmaRoll(this.me, this.values.byteOffset, module, seed);
    return Array.from(this.values);
  }
  pattern(length, seed) {
    this.x.dimmaPattern(this.me, this.steps.byteOffset, length, seed);
    return Array.from(this.steps.subarray(0, length));
  }
};
