// Checks a built page against the plug-in.
//   DimmaTests phone <answers>
//   node Mobile/check.cjs <built page> <answers>
const { readFileSync } = require("fs");
const vm = require("vm");
const [page, answers] = process.argv.slice(2);
const world = vm.createContext({ console, performance, atob });
for (const file of ["data.js", "text.js", "wasm.js", "core.js"]) vm.runInContext(readFileSync(`${page}/${file}`, "utf8"), world);
const { DATA, PARAM, write, fromTurn, toTurn, wasm, DimmaCore } = vm.runInContext(
  "({ DATA, PARAM, write, fromTurn, toTurn, DimmaCore, wasm: Uint8Array.from(atob(DIMMA_WASM), (c) => c.charCodeAt(0)) })", world);

let failures = 0;
const check = (ok, what) => { console.log(ok ? "  ok    " : "  FAIL  ", what); failures += !ok; };

const wrong = JSON.parse(readFileSync(`${answers}/texts.json`)).filter(([id, turn, v, text]) => {
  const p = PARAM[id], mine = fromTurn(p, turn), near = Math.abs(p.hi - p.lo) * 1e-4;
  const back = p.whole || Math.abs(toTurn(p, v) - turn) < 1e-3;
  const same = write(p, v) === text || id === "open" || id === "trigger";
  return !(same && back && (p.whole ? Math.abs(mine - v) <= 1 : Math.abs(mine - v) < near));
});
check(wrong.length === 0, "knobs read the same as in the plug-in " + JSON.stringify(wrong.slice(0, 5)));

const frames = 128 * 750, bytes = readFileSync(`${answers}/sound.f32`);
const right = new Float32Array(bytes.buffer, bytes.byteOffset, bytes.length / 4);
let error = 0, energy = 0, slowest = 0, name = "";
DATA.presets.forEach((preset, i) => {
  const core = new DimmaCore(wasm, 48000);
  core.set(preset.values, DATA.patterns[preset.values[0]].steps);
  const l = new Float32Array(128), r = new Float32Array(128), notes = [[0, 48, 100], [0.75, 48, 0], [0.75, 53, 100], [1.5, 53, 0]];
  const began = performance.now();
  for (let at = 0; at < frames; at += 128) {
    for (const [t, note, velocity] of notes) if (Math.floor(t * 48000 / 128) * 128 === at) core.note(note, velocity);
    core.render(l, r);
    for (let n = 0; n < 128; ++n) {
      const a = right[2 * i * frames + at + n], b = right[(2 * i + 1) * frames + at + n];
      error += (l[n] - a) ** 2 + (r[n] - b) ** 2;
      energy += a * a + b * b;
    }
  }
  const load = (performance.now() - began) / 20;
  if (load > slowest) [slowest, name] = [load, preset.name];
});
const apart = 10 * Math.log10(error / energy);
check(apart < -60, `the presets sound like the plug-in, the difference is ${apart.toFixed(1)} dB`);
check(slowest < 40, `the heaviest preset, ${name}, takes ${slowest.toFixed(1)}% of one core here`);

const dice = new DimmaCore(wasm), began = performance.now();
let tame = true;
for (let seed = 1; seed <= 12; ++seed)
  tame &&= dice.roll(DATA.presets[0].values, -1, seed).every((v, i) => v >= DATA.params[i].lo - 1e-3 && v <= DATA.params[i].hi + 1e-3);
check(tame, `dice stay in range, ${((performance.now() - began) / 12).toFixed(0)} ms a roll`);
check([16, 32].every((n) => { const p = dice.pattern(n, 5); return p.length === n && new Set(p).size > 1; }), "a generated rhythm has hits and rests, 16 or 32 steps");
process.exit(failures ? 1 : 0);
