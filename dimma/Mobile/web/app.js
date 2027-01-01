"use strict";
const $ = (id) => document.getElementById(id);
const make = (tag, className = "", text = "") => Object.assign(document.createElement(tag), { className, textContent: text });
const NOTE = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"];
const OWN = DATA.patterns.length; // the pattern number of your own steps
const THRU = PARAM.chord.hi;      // no chord: the held keys as they are

// name, module number for the dice, knobs
const SECTIONS = [
  ["Rhythm", 0, { rate: "Rate", swing: "Swing", human: "Humanize", gate: "Gate", accent: "Accent", prob: "Chance", tempo: "Tempo", trigger: "Played by" }],
  ["Chord", 1, { chord: "Type", inversion: "Inversion", octave: "Octave", open: "Voicing", attack: "Attack", decay: "Decay" }],
  ["Osc", 2, { waveA: "A wave", waveB: "B wave", tuneB: "B tune", mixAB: "A/B mix", fm: "FM B to A", pw: "Pulse width", detune: "Detune", sub: "Sub" }],
  ["Filter", 3, { fltMode: "Mode", cutoff: "Cutoff", reso: "Resonance", fltEnv: "Envelope", lfoRate: "LFO rate", lfoDepth: "LFO depth" }],
  ["Dist", 4, { distType: "Type", drive: "Drive", distTone: "Tone", distMix: "Mix" }],
  ["Phaser", 5, { phRate: "Rate", phDepth: "Depth", phFb: "Feedback", phMix: "Mix" }],
  ["Delay", 6, { dlTime: "Time", dlFb: "Feedback", dlTone: "Tone", dlWow: "Wow", dlPing: "Ping-pong", dlMix: "Mix" }],
  ["Reverb", 7, { rvSize: "Size", rvDecay: "Decay", rvDamp: "Damping", rvMix: "Mix" }],
  ["Out", null, { lowCut: "Low cut", width: "Width", dust: "Dust", volume: "Volume" }],
];
PARAM.trigger.items = ["Pattern", "Keys"];

// What is set -----------------------------------------------------------------
const store = {
  get(key, otherwise) { try { return JSON.parse(localStorage.getItem("dimma." + key)) ?? otherwise; } catch { return otherwise; } },
  set(key, value) { try { localStorage.setItem("dimma." + key, JSON.stringify(value)); return true; } catch { return false; } },
};
const fresh = (preset) => ({ values: [...preset.values], steps: [...(preset.steps ?? DATA.patterns[preset.values[0]]?.steps ?? DATA.patterns[0].steps)], name: preset.name, about: preset.about ?? "" });
const sane = (s) => Array.isArray(s?.values) && [50, 51].includes(s.values.length) && s.values.every(Number.isFinite) && Array.isArray(s.steps) && [16, 32].includes(s.steps.length) && typeof s.name === "string";
const clean = (s) => ({ ...s, values: DATA.params.map((p, i) => clamp(s.values[i] ?? p.def, p.lo, p.hi)), steps: s.steps.map((x) => clamp(x | 0, 0, 3)), about: String(s.about ?? "") });

let own = store.get("presets", []);
own = Array.isArray(own) ? own.filter(sane).map(clean) : [];
const saved = store.get("now");
let now = sane(saved) ? clean(saved) : fresh(DATA.presets[0]);
let loaded = JSON.stringify([now.values, now.steps]); // to tell whether it has been changed since
if (sane(saved) && saved.values.length === DATA.params.length && typeof saved.loaded === "string") loaded = saved.loaded; // one from before Humanize counts as unchanged
let undone = [], done = [];
let section = 3, hold = true, base = 48;

const value = (id) => now.values[PARAM[id].index];
const steps = () => (value("pattern") < OWN ? DATA.patterns[value("pattern")].steps : now.steps);
const changed = () => JSON.stringify([now.values, now.steps]) !== loaded;

let waiting = 0;
function refresh() { // at most once per frame, however fast the finger is
  waiting ||= requestAnimationFrame(() => {
    waiting = 0;
    Sound.set(now.values, now.steps);
    store.set("now", { ...now, loaded });
    draw();
  });
}
function remember() {
  const last = JSON.stringify(now);
  if (done.at(-1) !== last) done.push(last);
  if (done.length > 100) done.shift();
  undone = [];
}
function travel(from, to) {
  while (from.length) {
    const here = JSON.stringify(now), there = from.pop();
    if (there === here) continue; // a gesture that changed nothing
    to.push(here);
    now = JSON.parse(there);
    break;
  }
  if (value("trigger") === 1) letGo();
  refresh();
}
function put(id, v) {
  now.values[PARAM[id].index] = v;
  if (id === "trigger" || id === "chord") letGo();
  refresh();
}
function load(preset) {
  remember();
  const tempo = value("tempo"); // belongs to the room, not the sound
  now = fresh(preset);
  now.values[PARAM.tempo.index] = tempo;
  loaded = JSON.stringify([now.values, now.steps]);
  if (value("trigger") === 1 || value("chord") === THRU) letGo();
  refresh();
}
const shelf = () => [...DATA.presets, ...own];
function stepPreset(by) {
  const all = shelf(), at = all.findIndex((p) => p.name === now.name);
  load(all[(at + by + all.length) % all.length]);
}
function stepPattern(by) {
  remember();
  put("pattern", (value("pattern") + by + OWN + 1) % (OWN + 1));
}

// Drawing ---------------------------------------------------------------------
const drawn = {};
function draw() {
  $("undo").disabled = !done.length;
  $("redo").disabled = !undone.length;
  $("preset").replaceChildren(make("b", "", now.name), make("i", "", changed() ? "edited" : now.about));
  const n = value("pattern");
  $("pattern").replaceChildren(make("b", "num", n + 1), make("b", "", PARAM.pattern.items[n]));
  const long = steps().length > 16;
  $("steps").classList.toggle("long", long);
  $("length").textContent = steps().length;
  $("length").setAttribute("aria-label", `${steps().length} steps, tap for ${long ? 16 : 32}`);
  steps().forEach((level, i) => {
    const b = $("steps").children[i];
    b.style.setProperty("--on", [0, 30, 64, 100][level]);
    b.classList.toggle("off", level === 0);
    b.setAttribute("aria-label", `Step ${i + 1}, ${["rest", "ghost", "normal", "accent"][level]}`);
  });
  for (const [id, knob] of Object.entries(drawn)) {
    const p = PARAM[id], turn = toTurn(p, value(id)), text = write(p, value(id));
    for (const part of [knob.hand, knob.turns]) part.setAttribute("transform", `rotate(${-135 + turn * 270} 40 40)`);
    if (knob.text.textContent !== text) {
      if (knob.root.classList.contains("held")) click(p, turn, knob);
      knob.text.textContent = text;
    }
    knob.root.setAttribute("aria-valuenow", Math.round(turn * 100));
    knob.root.setAttribute("aria-valuetext", text);
  }
  $("hold").setAttribute("aria-pressed", hold && value("trigger") === 0);
  $("hold").disabled = value("trigger") === 1;
  $("tap").lastChild.textContent = Math.round(value("tempo"));
  $("octave").value = "C" + (base / 12 - 2);
}

const TINT = ["#e3ad35", "#ee9136", "#9dab45", "#45a39c", "#e0623a", "#ab77a8", "#5f9ccb", "#7f95b8", "#cfc6ae"]; // as in the plug-in
function drawSection() {
  [...$("tabs").children].forEach((tab, i) => tab.setAttribute("aria-selected", i === section));
  const [name, module, knobs] = SECTIONS[section];
  document.body.style.setProperty("--tint", TINT[section]);
  for (const id in drawn) delete drawn[id];
  $("knobs").replaceChildren(...Object.entries(knobs).map(([id, label]) => knob(id, label)));
  if (module !== null && Object.keys(knobs).length < 8) {
    const dice = make("button", "dice");
    dice.innerHTML = $("everything").innerHTML;
    dice.append(make("span", "", "Roll " + name.toLowerCase()));
    dice.onclick = () => roll(module, dice);
    $("knobs").append(dice);
  }
  draw();
}

// Bakelite with a printed scale: 0 to 10, or one mark for each item in a list.
document.body.insertAdjacentHTML("beforeend", `<svg width="0" height="0" style="position:absolute" aria-hidden="true"><defs>
  <linearGradient id="skirt" x1=".3" y1="0" x2=".7" y2="1"><stop stop-color="#5b574d"/><stop offset="1" stop-color="#100f0c"/></linearGradient>
  <linearGradient id="inner" x1=".3" y1="0" x2=".7" y2="1"><stop stop-color="#24221d"/><stop offset="1" stop-color="#3a372f"/></linearGradient>
  <linearGradient id="sheen" x1=".3" y1="0" x2=".7" y2="1"><stop stop-color="#fff" stop-opacity=".4"/><stop offset=".5" stop-color="#fff" stop-opacity="0"/><stop offset="1" stop-opacity=".3"/></linearGradient>
</defs></svg>`);
function dial(marks) {
  const scale = Array.from({ length: marks }, (_, i) => {
    const end = i === 0 || i === marks - 1 || 2 * i === marks - 1;
    return `<path d="M40 1v${end ? 6 : 4}" stroke-width="${end ? 2 : 1.3}" transform="rotate(${-135 + 270 * i / (marks - 1)} 40 40)"/>`;
  }).join("");
  return `<g stroke="#1d1b17">${scale}</g><ellipse cx="41" cy="44" rx="31" ry="31" opacity=".25"/><circle cx="40" cy="40" r="31" fill="url(#skirt)"/>
    <g class="turns"><circle cx="40" cy="40" r="28.5" fill="none" stroke="#000" stroke-opacity=".5" stroke-width="4.6" stroke-dasharray="1.6 3.997"/></g>
    <circle cx="40" cy="40" r="25" fill="url(#inner)"/><circle class="cap" cx="40" cy="40" r="15.5"/><circle cx="40" cy="40" r="15.5" fill="url(#sheen)"/><path class="hand" d="M40 24.5v-15"/>`;
}
// A small click in the finger: for each item in a list, or each tenth of a scale.
function click(p, turn, knob) {
  const place = p.items ? Math.round(turn * (p.items.length - 1)) : Math.floor(turn * 10 + 1e-6);
  if (knob.place !== undefined && knob.place !== place) Sound.tick(p.items ? 1 : 0);
  knob.place = place;
}

// Knobs: drag up and down, tap a list to open it, double tap to reset -----------
function knob(id, label) {
  const p = PARAM[id], root = make("div", "knob" + (p.items ? " list" : ""));
  root.innerHTML = `<span></span><svg viewBox="0 0 80 80">${dial(p.items ? p.items.length : 11)}</svg><b></b>`;
  root.firstChild.textContent = label;
  Object.assign(root, { tabIndex: 0, role: "slider", ariaLabel: `${SECTIONS[section][0]} ${label}`, ariaValueMin: 0, ariaValueMax: 100 });
  drawn[id] = { root, hand: root.querySelector(".hand"), turns: root.querySelector(".turns"), text: root.querySelector("b") };

  let from = null, tap = false, lastTap = 0;
  const show = () => {
    $("readout").hidden = false;
    $("readout").children[0].textContent = write(p, value(id));
    $("readout").children[1].textContent = `${SECTIONS[section][0]} ${label.toLowerCase()}`;
  };
  root.onpointerdown = (e) => {
    if (from) return;
    root.setPointerCapture(e.pointerId);
    from = { id: e.pointerId, x: e.clientX, y: e.clientY, turn: toTurn(p, value(id)), moved: false };
  };
  root.onpointermove = (e) => {
    if (from?.id !== e.pointerId) return;
    const way = from.y - e.clientY + (e.clientX - from.x) * 0.5;
    if (!from.moved) {
      if (Math.abs(way) < 6) return;
      from.moved = true;
      from.y -= Math.sign(way) * 6; // no jump when it catches on
      remember();
      root.classList.add("held");
    }
    const travelled = from.y - e.clientY + (e.clientX - from.x) * 0.5;
    const v = fromTurn(p, clamp(from.turn + travelled / (p.whole && p.hi - p.lo < 6 ? 120 : 220), 0, 1));
    if (v !== value(id)) put(id, v);
    show();
  };
  const end = (e) => {
    if (from?.id !== e.pointerId) return;
    const tapped = !from.moved && e.type === "pointerup";
    from = null;
    root.classList.remove("held");
    $("readout").hidden = true;
    tap = tapped;
  };
  root.onclick = (e) => { // not on pointerup, or the click after it would land in the list that just opened
    if (!tap) return;
    tap = false;
    if (p.items) choose(id, label);
    else if (e.timeStamp - lastTap < 350) { remember(); put(id, p.def); lastTap = 0; }
    else lastTap = e.timeStamp;
  };
  root.onpointerup = root.onpointercancel = end;
  root.onkeydown = (e) => {
    const by = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 5, PageDown: -5 }[e.key];
    if (by) {
      remember();
      put(id, p.whole ? clamp(value(id) + Math.sign(by), p.lo, p.hi) : fromTurn(p, clamp(toTurn(p, value(id)) + by * 0.02, 0, 1)));
    } else if (e.key === "Enter" && p.items) choose(id, label);
    else if (e.key === "Delete" || e.key === "Backspace") { remember(); put(id, p.def); }
    else return;
    e.preventDefault();
  };
  return root;
}

function choose(id, label) {
  const p = PARAM[id];
  if (p.items.length === 2) { remember(); return put(id, 1 - value(id)); }
  sheet(label, p.items.map((name, i) => ({ name, current: i === value(id), pick: () => { remember(); put(id, i); } })));
}

// Lists, from the bottom of the screen -------------------------------------------
function sheet(title, rows, form) {
  $("sheetTitle").textContent = title;
  $("licence").hidden = title !== "Presets";
  $("options").replaceChildren(...(form ? [form] : []), ...rows.map((r) => {
    if (r.heading) return make("h3", "", r.heading);
    const line = make("div", "row"), b = make("button");
    b.append(make("span", "", r.name), make("i", "", r.about ?? ""));
    if (r.steps) {
      const mini = make("span", "mini");
      mini.append(...r.steps.map((level) => { const u = make("u"); u.style.height = [2, 7, 13, 20][level] + "px"; return u; }));
      b.append(mini);
    }
    if (r.current) b.setAttribute("aria-current", "true");
    b.onclick = () => { r.pick(); $("sheet").close(); };
    line.append(b);
    if (r.remove) {
      const x = make("button", "small", "Delete");
      x.onclick = () => (x.textContent === "Delete" ? (x.textContent = "Sure?") : r.remove());
      line.append(x);
    }
    return line;
  }));
  if (!$("sheet").open) $("sheet").showModal();
  $("options").querySelector("[aria-current]")?.scrollIntoView({ block: "center" });
}
$("close").onclick = () => $("sheet").close();
$("sheet").onclick = (e) => { if (e.target === $("sheet")) $("sheet").close(); };

function presetSheet() {
  sheet("Presets", [
    ...(own.length ? [{ heading: "Your own" }] : []),
    ...own.map((p) => ({ name: p.name, current: p.name === now.name, pick: () => load(p), remove: () => {
      own = own.filter((o) => o !== p);
      store.set("presets", own);
      presetSheet();
    } })),
    ...(own.length ? [{ heading: "From the factory" }] : []),
    ...DATA.presets.map((p) => ({ name: p.name, about: p.about, current: p.name === now.name, pick: () => load(p) })),
  ]);
}
function saveSheet() {
  const form = make("form"), name = make("input"), ok = make("button", "", "Save"), said = make("h3");
  Object.assign(name, { id: "presetName", maxLength: 24, autocomplete: "off", placeholder: "Name", ariaLabel: "Name" });
  if (own.some((p) => p.name === now.name)) name.value = now.name;
  form.append(name, ok);
  form.onsubmit = (e) => {
    e.preventDefault();
    const called = name.value.trim();
    said.textContent = !called ? "Give it a name first." : DATA.presets.some((p) => p.name === called) ? "A factory preset has that name." : "";
    if (said.textContent) return;
    const next = [...own.filter((p) => p.name !== called), { values: [...now.values], steps: [...now.steps], name: called, about: "your preset" }];
    if (!store.set("presets", next)) { said.textContent = "This browser does not let the page save anything."; return; }
    own = next.sort((a, b) => a.name.localeCompare(b.name));
    now.name = called;
    now.about = "your preset";
    loaded = JSON.stringify([now.values, now.steps]);
    refresh();
    $("sheet").close();
  };
  const wrap = make("div");
  wrap.append(form, said);
  sheet("Save preset", [], wrap);
  name.focus();
}
const GROUPS = { 0: "Space for the echo", 12: "Offbeats", 24: "Threes against four", 38: "Straight", 50: "Broken" };
$("pattern").onclick = () => sheet("Rhythms", PARAM.pattern.items.flatMap((name, i) => [
  ...(GROUPS[i] ? [{ heading: GROUPS[i] }] : []),
  { name, steps: DATA.patterns[i]?.steps ?? now.steps, current: i === value("pattern"), pick: () => { remember(); put("pattern", i); } },
]));
$("preset").onclick = presetSheet;
$("save").onclick = saveSheet;

// Dice --------------------------------------------------------------------------
async function roll(module, button) {
  button.disabled = true;
  try {
    const before = JSON.stringify(now);
    const values = module === 0 ? now.values.map((v, i) => (i === 0 ? Math.floor(Math.random() * OWN) : v)) : await Sound.roll(now.values, module);
    if (JSON.stringify(now) !== before) return; // something else was touched meanwhile
    remember();
    now.values = DATA.params.map((p, i) => clamp(values[i], p.lo, p.hi));
    if (module < 0) { now.name = "Untitled"; now.about = "randomised, not saved"; loaded = JSON.stringify([now.values, now.steps]); }
    refresh();
  } finally { button.disabled = false; }
}
$("everything").onclick = () => roll(-1, $("everything"));
$("generate").onclick = async () => {
  const made = await Sound.pattern(steps().length);
  remember();
  now.steps = Array.from(made);
  put("pattern", OWN);
};

// Twice as long is the same rhythm played twice, ready to be changed.
$("length").onclick = () => {
  remember();
  now.steps = steps().length > 16 ? steps().slice(0, 16) : [...steps(), ...steps()];
  put("pattern", OWN);
};

// Steps: tap goes round accent, normal, ghost, rest; drag paints ---------------------
let brush = null;
function paint(i) {
  if (brush === null || i < 0 || steps()[i] === brush) return;
  now.steps = [...steps()];
  now.steps[i] = brush;
  Sound.tick(1);
  put("pattern", OWN);
}
for (let i = 0; i < 32; ++i) {
  const b = make("button");
  b.onclick = (e) => { if (e.detail === 0) { remember(); brush = (steps()[i] + 3) % 4; paint(i); brush = null; } }; // from a keyboard
  $("steps").append(b);
}
const stepAt = (e) => [...$("steps").children].indexOf(document.elementFromPoint(e.clientX, e.clientY));
$("steps").onpointerdown = (e) => {
  const i = stepAt(e);
  if (i < 0) return;
  $("steps").setPointerCapture(e.pointerId);
  remember();
  brush = (steps()[i] + 3) % 4;
  paint(i);
};
$("steps").onpointermove = (e) => paint(stepAt(e));
$("steps").onpointerup = $("steps").onpointercancel = () => { brush = null; };

// Keys ------------------------------------------------------------------------------
const latched = new Set();   // left sounding by Hold
const fingers = new Map();   // pointer to note
function letGo() { latched.forEach((n) => Sound.note(n, 0)); latched.clear(); }
const latching = () => hold && value("trigger") === 0;
function down(note, slid) {
  if (!latching()) return Sound.note(note, 100);
  if (latched.has(note)) {
    if (!slid) { latched.delete(note); Sound.note(note, 0); }
    return;
  }
  const before = value("chord") === THRU ? [] : [...latched];
  latched.add(note);
  Sound.note(note, 100);
  before.forEach((n) => { latched.delete(n); Sound.note(n, 0); });
}
const up = (note) => { if (!latched.has(note)) Sound.note(note, 0); };

const keys = $("keys");
function drawKeys() {
  const whites = innerWidth >= 900 ? 22 : innerWidth >= 560 ? 15 : 10, across = [];
  for (let n = base, count = 0; count < whites && n < 128; ++n) {
    const black = [1, 3, 6, 8, 10].includes(n % 12), key = make("div", black ? "black" : "", n % 12 ? "" : "C" + (n / 12 - 2));
    key.dataset.note = n;
    key.setAttribute("aria-label", NOTE[n % 12] + (Math.floor(n / 12) - 2));
    if (black) { key.style.left = `${(count - 0.31) / whites * 100}%`; key.style.width = `${62 / whites}%`; }
    else count++;
    across.push(key);
  }
  keys.replaceChildren(...across.filter((k) => !k.className), ...across.filter((k) => k.className));
}
const noteAt = (e) => { const n = document.elementFromPoint(e.clientX, e.clientY)?.dataset?.note; return n === undefined ? undefined : +n; };
keys.onpointerdown = (e) => {
  const note = noteAt(e);
  if (note === undefined) return;
  keys.setPointerCapture(e.pointerId);
  fingers.set(e.pointerId, note);
  down(note);
};
keys.onpointermove = (e) => {
  const before = fingers.get(e.pointerId), note = noteAt(e);
  if (before === undefined || note === undefined || note === before) return;
  fingers.set(e.pointerId, note);
  down(note, true);
  up(before);
};
keys.onpointerup = keys.onpointercancel = (e) => {
  if (!fingers.has(e.pointerId)) return;
  const note = fingers.get(e.pointerId);
  fingers.delete(e.pointerId);
  up(note);
};
const TYPED = "awsedftgyhujkolp";
const typed = new Map();
addEventListener("keydown", (e) => {
  const i = TYPED.indexOf(e.key);
  if (e.repeat || i < 0 || e.key.length !== 1 || e.ctrlKey || e.metaKey || e.altKey || e.target.tagName === "INPUT" || $("sheet").open) return;
  Sound.wake();
  typed.set(e.key, base + i);
  down(base + i);
});
addEventListener("keyup", (e) => { if (typed.has(e.key)) { up(typed.get(e.key)); typed.delete(e.key); } });

function quiet() {
  letGo();
  fingers.clear();
  typed.clear();
  Sound.panic();
}
$("stop").onclick = quiet;
$("hold").onclick = () => { hold = !hold; if (!hold) letGo(); draw(); };
const shift = (by) => { base = clamp(base + by, 24, 84); drawKeys(); draw(); };
$("lower").onclick = () => shift(-12);
$("higher").onclick = () => shift(12);

let taps = [];
$("tap").onpointerdown = (e) => {
  if (taps.length && e.timeStamp - taps.at(-1) > 2000) taps = [];
  taps = [...taps.slice(-7), e.timeStamp];
  if (taps.length < 2) return;
  if (taps.length === 2) remember();
  put("tempo", clamp(Math.round(600000 * (taps.length - 1) / (taps.at(-1) - taps[0])) / 10, PARAM.tempo.lo, PARAM.tempo.hi));
};

// The screen: the spectrum, and the glow it leaves behind ------------------------------
const FFT = 2048, real = new Float32Array(FFT), imag = new Float32Array(FFT);
const hann = Float32Array.from({ length: FFT }, (_, i) => 0.5 - 0.5 * Math.cos(2 * Math.PI * i / FFT));
function transform() { // in place, radix 2
  for (let i = 1, j = 0; i < FFT; ++i) {
    let bit = FFT >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) [real[i], real[j]] = [real[j], real[i]];
  }
  for (let size = 2; size <= FFT; size *= 2) {
    const half = size / 2, wr = Math.cos(2 * Math.PI / size), wi = -Math.sin(2 * Math.PI / size);
    for (let at = 0; at < FFT; at += size)
      for (let k = 0, cr = 1, ci = 0; k < half; ++k) {
        const a = at + k, b = a + half, xr = real[b] * cr - imag[b] * ci, xi = real[b] * ci + imag[b] * cr;
        real[b] = real[a] - xr; imag[b] = imag[a] - xi;
        real[a] += xr; imag[a] += xi;
        [cr, ci] = [cr * wr - ci * wi, cr * wi + ci * wr];
      }
  }
}
const BANDS = 56, ridges = [];
let level = new Float32Array(BANDS);
function hear() {
  Sound.listen();
  for (let i = 0; i < FFT; ++i) { real[i] = Sound.wave[i] * hann[i]; imag[i] = 0; }
  transform();
  const next = new Float32Array(BANDS);
  for (let b = 0; b < BANDS; ++b) {
    const lo = 50 * 200 ** (b / BANDS) / Sound.rate * FFT, hi = 50 * 200 ** ((b + 1) / BANDS) / Sound.rate * FFT;
    let sum = 0;
    for (let k = Math.max(1, Math.floor(lo)); k <= Math.ceil(hi) && k < FFT / 2; ++k) sum = Math.max(sum, real[k] ** 2 + imag[k] ** 2);
    const high = clamp((10 * Math.log10(sum / FFT ** 2 + 1e-12) + 78 + b * 0.35) / 62, 0, 1);
    next[b] = high > level[b] ? high : level[b] * 0.9 + high * 0.1;
  }
  level = next.map((v, b) => 0.25 * (next[b - 1] ?? v) + 0.5 * v + 0.25 * (next[b + 1] ?? v));
}
const fog = $("fog"), pen = fog.getContext("2d"), still = matchMedia("(prefers-reduced-motion: reduce)");
let lastFrame = 0, lit = "";

// The needle has some weight: a third of a second to get there, a little past it, and back. 0 VU is -18 dB.
const NEEDLE = { x: 62, y: 88, r: 70 }, onScale = (db) => 10 ** (db / 20 * 0.9) * 0.71, bend = (position) => -45 + 90 * position;
{
  const at = (turn, r) => { const a = turn * Math.PI / 180; return `${NEEDLE.x + r * Math.sin(a)} ${NEEDLE.y - r * Math.cos(a)}`; };
  const arc = (a, b, rest) => `<path fill="none" d="M${at(bend(a), NEEDLE.r)}A${NEEDLE.r} ${NEEDLE.r} 0 0 1 ${at(bend(b), NEEDLE.r)}" ${rest}/>`;
  const marks = [[-20, 20], [-10, 10], [-7, 7], [-5, 5], [-3, 3], [0, 0], [3, 3]].map(([db, name]) => {
    const turn = bend(onScale(db)), [x, y] = at(turn, NEEDLE.r + 7).split(" "), ink = db < 0 ? "#1d1b17" : "#a8370f";
    return `<path stroke="${ink}" stroke-width="1.2" d="M${at(turn, NEEDLE.r)}L${at(turn, NEEDLE.r + 4)}"/><text x="${x}" y="${+y + 1}" fill="${ink}">${name}</text>`;
  }).join("");
  $("vu").innerHTML = arc(0, 0.71, 'stroke="#1d1b17" stroke-width="1.2"') + arc(0.71, 1, 'stroke="#a8370f" stroke-width="3"') + marks
    + `<text x="62" y="56" fill="#1d1b17" style="font:600 11px Jost">VU</text><path id="needle" d="M62 88V15" stroke="#1d1b17" stroke-width="1.5"/>`;
}
const needle = $("needle");
let needleAt = 0, needleSpeed = 0, weighed = 0;
function weigh(t) {
  let sum = 0;
  for (const x of Sound.wave) sum += x * x;
  const target = clamp((Math.sqrt(sum / Sound.wave.length) * 7.94) ** 0.9 * 0.71, 0, 1.06);
  for (let left = Math.min(0.1, (t - weighed) / 1000); left > 0; left -= 0.01) {
    needleSpeed += (190 * (target - needleAt) - 21 * needleSpeed) * 0.01;
    needleAt = clamp(needleAt + needleSpeed * 0.01, -0.01, 1.08);
  }
  weighed = t;
  needle.setAttribute("transform", `rotate(${bend(needleAt).toFixed(2)} ${NEEDLE.x} ${NEEDLE.y})`);
}
function line(heights, lift) {
  const { width: w, height: h } = fog;
  pen.beginPath();
  for (let b = 0; b < BANDS; ++b) pen.lineTo(b / (BANDS - 1) * w, h * 0.95 - heights[b] * h * 0.62 - lift);
}
function frame(t) {
  requestAnimationFrame(frame);
  if (t - lastFrame < 30 || document.hidden) return;
  lastFrame = t;
  hear();
  if (!still.matches) { ridges.unshift(level); ridges.length = Math.min(ridges.length, 48); }
  const { width: w, height: h } = fog;
  const dot = w / fog.clientWidth, square = h / 4;
  pen.clearRect(0, 0, w, h);
  pen.fillStyle = "rgba(159,232,143,.13)";
  for (let y = square; y < h - 2; y += square) pen.fillRect(0, y, w, dot);
  for (let x = square; x < w - 2; x += square) pen.fillRect(x, 0, dot, h);
  for (let i = ridges.length - 1; i > 0; i -= 4) {
    line(ridges[i], i / 48 * h * 0.25);
    pen.lineWidth = dot;
    pen.strokeStyle = `rgba(159,232,143,${0.4 * (1 - i / 48) ** 1.5})`;
    pen.stroke();
  }
  line(level, 0);
  pen.lineWidth = 6 * dot; pen.strokeStyle = "rgba(159,232,143,.2)"; pen.stroke();
  pen.lineWidth = 1.7 * dot; pen.strokeStyle = "#bff2b3"; pen.stroke();
  weigh(t);

  const [step, root, ...notes] = Sound.state, say = [step, root, notes, value("chord")].join();
  if (say === lit) return;
  lit = say;
  if (root < 0) $("hush").textContent = "Tap a key to play";
  else $("hush").textContent = NOTE[root % 12] + (DATA.chords[value("chord")] ?? "");
  $("hush").classList.toggle("chord", root >= 0);
  $("hush").hidden = root < 0 && fingers.size + latched.size + typed.size > 0;
  [...$("steps").children].forEach((b, i) => b.classList.toggle("now", i === step));
  for (const key of keys.children) {
    const n = +key.dataset.note;
    key.classList.toggle("lit", !!(notes[n >> 5] >>> (n & 31) & 1));
    key.classList.toggle("root", n === root);
  }
}
new ResizeObserver(() => {
  const scale = Math.min(2, devicePixelRatio);
  fog.width = fog.clientWidth * scale;
  fog.height = fog.clientHeight * scale;
}).observe(fog);

// Start -----------------------------------------------------------------------------
$("presetBack").onclick = () => stepPreset(-1);
$("presetNext").onclick = () => stepPreset(1);
$("patternBack").onclick = () => stepPattern(-1);
$("patternNext").onclick = () => stepPattern(1);
$("undo").onclick = () => travel(done, undone);
$("redo").onclick = () => travel(undone, done);
SECTIONS.forEach(([name], i) => {
  const tab = make("button", "", name);
  tab.role = "tab";
  tab.onclick = () => { section = i; drawSection(); tab.scrollIntoView({ inline: "center", block: "nearest", behavior: "smooth" }); };
  $("tabs").append(tab);
});
for (const event of ["pointerdown", "pointerup", "click"]) addEventListener(event, () => Sound.wake(), true);
document.addEventListener("visibilitychange", () => { if (document.hidden) { fingers.forEach(up); fingers.clear(); } });
document.addEventListener("contextmenu", (e) => e.preventDefault());
let wide = 0;
addEventListener("resize", () => { if (innerWidth !== wide) { wide = innerWidth; lit = ""; drawKeys(); } });
drawKeys();
drawSection();
refresh();
requestAnimationFrame(frame);
