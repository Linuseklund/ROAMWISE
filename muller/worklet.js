import { createEngine } from './engine.js';

registerProcessor('muller', class extends AudioWorkletProcessor {
  constructor() {
    super();
    this.engine = createEngine(sampleRate); this.n = 0;
    this.port.onmessage = e => this.engine.msg(e.data);
  }
  process(_, [out]) {
    this.engine.process(out[0], out[1] || out[0], out[0].length);
    if (++this.n % 6 === 0) this.port.postMessage(this.engine.info());
    return true;
  }
});
