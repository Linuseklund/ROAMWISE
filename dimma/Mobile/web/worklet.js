"use strict";
registerProcessor("dimma", class extends AudioWorkletProcessor {
  constructor(options) {
    super();
    this.core = new DimmaCore(options.processorOptions.wasm, sampleRate);
    this.blocks = 0;
    this.port.onmessage = ({ data: [what, ...rest] }) => this.core[what](...rest);
  }
  process(_, [out]) {
    this.core.render(out[0], out[1] ?? new Float32Array(out[0].length));
    if (++this.blocks % 8 === 0) this.port.postMessage(this.core.state());
    return true;
  }
});
