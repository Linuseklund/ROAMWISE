"use strict";
// One way to reach the engine, whether it runs in this page or in the iPhone
// app around it. The app answers on window.webkit.messageHandlers.dimma.
const Sound = (() => {
  const app = window.webkit?.messageHandlers?.dimma;
  const state = new Int32Array([-1, -1, 0, 0, 0, 0]); // step, root, sounding notes
  const wave = new Float32Array(2048);                // the last 85 ms or so
  const seed = () => Math.floor(Math.random() * 0xffffffff);

  if (app) {
    return {
      state, wave, rate: 24000, // of the samples in wave
      set: (values, steps) => app.postMessage(["set", values, steps]),
      note: (note, velocity) => app.postMessage(["note", note, velocity]),
      panic: () => app.postMessage(["panic"]),
      roll: (values, module) => app.postMessage(["roll", values, module, seed()]),
      pattern: (length) => app.postMessage(["pattern", length, seed()]),
      tick: (firm) => app.postMessage(["tick", firm]), // felt in the finger
      wake() {},
      listen() {},
      heard(six, samples, rate) { // called by the app
        state.set(six);
        this.rate = rate;
        const bytes = atob(samples);
        for (let i = 0; i < wave.length; ++i)
          wave[i] = ((bytes.charCodeAt(2 * i) | (bytes.charCodeAt(2 * i + 1) << 8)) << 16 >> 16) / 32768;
      },
    };
  }

  const wasm = Uint8Array.from(atob(DIMMA_WASM), (c) => c.charCodeAt(0)).buffer;
  let context, analyser, early = [];
  let send = (...message) => {
    if (message[0] === "set") early = early.filter((m) => m[0] !== "set");
    early.push(message);
  };

  async function start() {
    if (navigator.audioSession) navigator.audioSession.type = "playback"; // sound with the mute switch on
    context = new (window.AudioContext ?? window.webkitAudioContext)({ latencyHint: "interactive" });
    analyser = context.createAnalyser();
    analyser.fftSize = 4096;
    analyser.connect(context.destination);
    let node, deliver;
    try {
      await context.audioWorklet.addModule("core.js");
      await context.audioWorklet.addModule("worklet.js");
      node = new AudioWorkletNode(context, "dimma", { numberOfInputs: 0, outputChannelCount: [2], processorOptions: { wasm } });
      node.port.onmessage = ({ data }) => state.set(data);
      deliver = (...message) => node.port.postMessage(message);
    } catch (reason) {
      console.warn("No audio worklet, playing from the page instead:", reason);
      const core = new DimmaCore(wasm, context.sampleRate);
      node = context.createScriptProcessor(1024, 0, 2);
      node.onaudioprocess = ({ outputBuffer: b }) => {
        core.render(b.getChannelData(0), b.getChannelData(1));
        state.set(core.state());
      };
      deliver = (what, ...rest) => core[what](...rest);
    }
    node.connect(analyser);
    early.forEach((message) => deliver(...message));
    send = deliver;
  }
  const ready = start();

  let ask;
  function dice(what, ...rest) {
    ask ??= (() => {
      const waiting = new Map();
      let next = 0, worker, core;
      const here = (w, r) => (core ??= new DimmaCore(wasm))[w](...r);
      try {
        worker = new Worker("dice.js");
        worker.postMessage({ wasm });
        worker.onmessage = ({ data }) => { waiting.get(data.id)?.done(data.answer); waiting.delete(data.id); };
        worker.onerror = () => { worker = null; waiting.forEach(({ done, w, r }) => done(here(w, r))); waiting.clear(); };
      } catch { worker = null; }
      return (w, r) => new Promise((done) => {
        if (!worker) return done(here(w, r));
        waiting.set(++next, { done, w, r });
        worker.postMessage({ id: next, what: w, rest: r });
      });
    })();
    return ask(what, rest);
  }

  const whole = new Float32Array(4096);
  return {
    state, wave, ready,
    get rate() { return (context?.sampleRate ?? 48000) / 2; },
    get running() { return context?.state === "running"; },
    set: (values, steps) => send("set", values, steps),
    note: (note, velocity) => send("note", note, velocity),
    panic: () => send("panic"),
    roll: (values, module) => dice("roll", values, module, seed()),
    pattern: (length) => dice("pattern", length, seed()),
    tick(firm) { navigator.vibrate?.(firm ? 8 : 4); },
    wake() { if (context && context.state !== "running") context.resume().catch(() => {}); },
    listen() {
      if (!analyser) return;
      analyser.getFloatTimeDomainData(whole);
      for (let i = 0; i < wave.length; ++i) wave[i] = 0.5 * (whole[2 * i] + whole[2 * i + 1]);
    },
  };
})();
