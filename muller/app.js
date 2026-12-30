import { createEngine } from './engine.js';
import { PARAMS, CHOICES, DEFAULTS, SCALES, KEYS, BANK, readPattern, soundParams } from './sounds.js';

const $ = id => document.getElementById(id), clamp = (v, a, b) => Math.min(b, Math.max(a, v));
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const store = { get(k, d) { try { return JSON.parse(localStorage.getItem('muller.' + k)) ?? d; } catch { return d; } }, set(k, v) { try { localStorage.setItem('muller.' + k, JSON.stringify(v)); return true; } catch { return false; } } };
const calm = matchMedia('(prefers-reduced-motion: reduce)');

// ---------------------------------------------------------------- Tillstånd
const MINE = { id: 'mina', name: 'Mina ljud', color: '#ecdcc0' };
const SEQ = { swing: ['Gung', 0, 1, 0.12], gate: ['Tonlängd', 0.1, 1, 0.6], pump: ['Pump', 0, 1, 0.5] };
let mine = store.get('egna', []).filter(m => m && typeof m.name === 'string');
let S = { sec: 'analog', name: 'Sammet', p: {}, steps: [], bpm: 122, swing: 0.12, gate: 0.6, pump: 0.5, kick: true, clap: true, hat: true, mute: false, lock: false, key: 5, scale: 'moll', oct: 0 };
let playing = false, rec = false, root = null, view = 'ton';
const base = () => 36 + S.key + 12 * S.oct;
const section = () => BANK.find(b => b.id === S.sec) || MINE;
const list = id => id === 'mina' ? mine.map(m => m.name) : BANK.find(b => b.id === id).sounds.map(s => s[0]);
const noteName = n => KEYS[((n % 12) + 12) % 12];

// Läser in sparat eller delat läge och släpper bara igenom giltiga värden
function clean(o) {
  const out = {}, num = (v, a, b, d) => Number.isFinite(v) ? clamp(v, a, b) : d;
  out.p = {};
  for (const k in PARAMS) out.p[k] = num(o.p?.[k], PARAMS[k][1], PARAMS[k][2], DEFAULTS[k]);
  for (const k in CHOICES) out.p[k] = Math.round(num(o.p?.[k], 0, CHOICES[k][1].length - 1, DEFAULTS[k]));
  out.steps = Array.from({ length: 16 }, (_, i) => { const s = o.steps?.[i] || {}; return { on: s.on ? 1 : 0, n: Math.round(num(s.n, -24, 24, 0)), a: s.a ? 1 : 0, s: s.s ? 1 : 0 }; });
  out.sec = o.sec === 'mina' || BANK.some(b => b.id === o.sec) ? o.sec : 'analog';
  out.name = String(o.name || 'Sammet').slice(0, 28);
  out.bpm = Math.round(num(o.bpm, 60, 180, 122)); out.key = Math.round(num(o.key, 0, 11, 5)); out.oct = Math.round(num(o.oct, -1, 2, 0));
  for (const k in SEQ) out[k] = num(o[k], SEQ[k][1], SEQ[k][2], SEQ[k][3]);
  for (const k of ['kick', 'clap', 'hat']) out[k] = o[k] !== false;
  out.mute = !!o.mute; out.lock = !!o.lock; out.scale = SCALES[o.scale] ? o.scale : 'moll';
  return out;
}

// ---------------------------------------------------------------- Ljud
let ctx = null, node = null, an = null, queue = [], info = { step: -1, f: 87, env: 0, note: 0, on: false };
const send = m => { if (node) node.send(m); else if (ctx) queue.push(m); };
const seqMsg = () => ({ steps: S.steps.map(s => ({ ...s })), bpm: S.bpm, swing: S.swing, gate: S.gate, pump: S.kick ? S.pump : 0, kick: S.kick, clap: S.clap, hat: S.hat, mute: S.mute, rec, root: root ?? base() });
const sendAll = () => send({ p: S.p, seq: seqMsg() });
const sendSeq = () => send({ seq: seqMsg() });

async function wake() {
  if (ctx) { if (ctx.state !== 'running') ctx.resume(); return; }
  const AC = window.AudioContext || window.webkitAudioContext; if (!AC) return toast('Webbläsaren kan inte spela ljud på den här sidan.');
  try { if (navigator.audioSession) navigator.audioSession.type = 'playback'; } catch { /* finns bara i Safari */ }
  ctx = new AC({ latencyHint: 'interactive' }); an = ctx.createAnalyser(); an.fftSize = 8192; an.connect(ctx.destination);
  sendAll(); ctx.resume();
  let out;
  try {
    await ctx.audioWorklet.addModule('worklet.js');
    const w = new AudioWorkletNode(ctx, 'muller', { numberOfInputs: 0, outputChannelCount: [2] });
    w.port.onmessage = e => heard(e.data); w.onprocessorerror = () => toast('Ljudet stannade. Ladda om sidan.');
    out = { send: m => w.port.postMessage(m), node: w };
  } catch {                                                   // äldre webbläsare: samma motor, fast på sidan
    const e = createEngine(ctx.sampleRate), sp = ctx.createScriptProcessor(1024, 0, 2);
    sp.onaudioprocess = a => { e.process(a.outputBuffer.getChannelData(0), a.outputBuffer.getChannelData(1), 1024); heard(e.info()); };
    out = { send: m => e.msg(m), node: sp };
  }
  out.node.connect(an); node = out; queue.forEach(m => node.send(m)); queue = [];
}
// Mobiler släpper igenom ljudet först när fingret lyfts
for (const t of ['pointerup', 'touchend', 'click', 'keydown']) addEventListener(t, () => { if (ctx && ctx.state !== 'running') ctx.resume(); }, true);

function heard(m) {
  if (m.on && !info.on || m.step !== info.step && m.on) { const s = S.steps[m.step]; if (m.step < 0 || !s || !(S.steps[(m.step + 15) % 16].s && s.on)) ripple(); }
  if (m.rec) { S.steps = m.rec; S.lock = true; paintSteps(); paintToggles(); }
  if (m.step !== info.step) { info = m; paintNow(); } else info = m;
  paintLit();
}

function setPlay(on) {
  playing = on; if (on) wake(); else { setRec(false, true); setRoot(null); }
  send({ play: on }); $('play').setAttribute('aria-pressed', on); $('play').querySelector('span').textContent = on ? 'Stoppa' : 'Starta'; how();
}
function setRec(on, quiet) {
  if (rec && !on) commit();
  rec = on; if (on) { S.mute = false; paintToggles(); } $('rec').setAttribute('aria-pressed', on); sendSeq(); how();
  if (on && !playing) setPlay(true);
  if (on) { setRoot(null); showView('monster'); } else if (!quiet) toast('Inspelningen är klar');
}
function setRoot(n) { root = n; sendSeq(); document.querySelectorAll('.pad').forEach(p => p.classList.toggle('target', n != null && +p.dataset.n === n)); }
function how() {
  $('how').textContent = rec ? 'Spela på plattorna. Tonerna hamnar i mönstret.' : playing && !S.mute ? 'Plattorna flyttar mönstret till en ny grundton.' : 'Dra uppåt på en platta för mer ljus. Glid i sidled för att glida mellan toner.';
}

// ---------------------------------------------------------------- Ändra, ångra, spara
const snap = () => JSON.stringify({ sec: S.sec, name: S.name, p: S.p, steps: S.steps });
let past = [], future = [], last = '';
function commit() {
  const now = snap(); if (now !== last) { past.push(last); if (past.length > 100) past.shift(); future = []; last = now; }
  $('undo').disabled = !past.length; $('redo').disabled = !future.length; store.set('nu', S);
}
function travel(from, to) { if (!from.length) return; to.push(last); last = from.pop(); Object.assign(S, JSON.parse(last)); sendAll(); paintAll(); commit(); }
let touched = 'cut';
function setP(k, v) { touched = k; S.p[k] = v; send({ p: { [k]: v } }); paintKnob(k); look(); }

function load(sec, name) {
  const own = sec === 'mina' && mine.find(m => m.name === name), s = !own && BANK.find(b => b.id === sec)?.sounds.find(x => x[0] === name);
  if (!own && !s) return;
  S.sec = sec; S.name = name; S.p = own ? clean(own).p : soundParams(s);
  if (!S.lock) S.steps = own ? clean(own).steps : readPattern(s[2]);
  sendAll(); paintAll(); commit();
}
function hop(d) {
  const all = [...BANK.map(b => b.id), 'mina'].flatMap(id => list(id).map(n => [id, n])), i = all.findIndex(a => a[0] === S.sec && a[1] === S.name);
  load(...all[(i + d + all.length) % all.length]);
}
// Skakar om ljudet utan att det slutar vara en bas: djup och volym rörs inte
function surprise() {
  const move = { w1: 0.5, w2: 0.6, uni: 0.15, det: 0.18, mix2: 0.25, fm: 0.12, cut: 0.13, res: 0.15, famt: 0.12, fdec: 0.15, fdrv: 0.2, d: 0.12, s: 0.2, dist: 0.18, wid: 0.15, room: 0.12, ldep: 0.18, glide: 0.08, punch: 0.12 };
  for (const k in move) { const r = (Math.random() + Math.random() - 1) * 2 * Math.min(1, move[k]) * 0.9; S.p[k] = fromPos(k, clamp(toPos(k, S.p[k]) + r * (k[0] === 'w' && k.length === 2 ? 0.5 : 1), 0, 1)); }
  if (Math.random() < 0.3) S.p.lrate = 2 + Math.floor(Math.random() * 7);
  sendAll(); paintAll(); commit();
}
function newPattern() {
  const sc = SCALES[S.scale][1], deg = [0, 0, 0, 0, 0, 2, 4, sc.length > 5 ? 6 : 3, 3], dens = 0.35 + Math.random() * 0.3, half = [];
  for (let i = 0; i < 8; i++) {
    const on = i === 0 ? Math.random() < 0.6 : Math.random() < (i % 4 === 0 ? dens * 0.6 : dens);
    half.push({ on: on ? 1 : 0, n: Math.random() < 0.12 ? 12 : sc[deg[Math.floor(Math.random() * 5)] % sc.length] || 0, a: on && Math.random() < 0.15 ? 1 : 0, s: on && Math.random() < 0.18 ? 1 : 0 });
  }
  const end = half.map(s => ({ ...s }));                      // andra halvan svarar på den första
  for (let i = 3; i < 8; i++) if (Math.random() < 0.5) { const d = deg[Math.floor(Math.random() * deg.length)] % sc.length; end[i] = { on: Math.random() < 0.65 ? 1 : 0, n: d > 4 ? sc[d] - 12 : sc[d], a: 0, s: 0 }; }
  if (!half.some(s => s.on)) half[2].on = end[2].on = 1;
  S.steps = [...half, ...end]; S.lock = true; changedSteps();
}
function changedSteps() { sendSeq(); paintSteps(); paintToggles(); commit(); }

// ---------------------------------------------------------------- Rattar
const toPos = (k, v) => { const [, a, b, , c] = PARAMS[k]; return c === 'exp' ? Math.log(v / a) / Math.log(b / a) : (v - a) / (b - a); };
const fromPos = (k, x) => { const [, a, b, , c] = PARAMS[k], v = c === 'exp' ? a * (b / a) ** x : a + (b - a) * x; return c === 'int' ? Math.round(v) : v; };
const knobs = {};
const arc = (a, b) => { const p = t => { const r = (t * 270 - 225) * Math.PI / 180; return `${(32 + 27 * Math.cos(r)).toFixed(2)} ${(32 + 27 * Math.sin(r)).toFixed(2)}`; }; return `M${p(a)}A27 27 0 ${(b - a) * 270 > 180 ? 1 : 0} 1 ${p(b)}`; };
function knob(id, get, set, name, show, home, zero = 0) {
  const wrap = el('div', { className: 'knob' });
  wrap.innerHTML = `<svg viewBox="0 0 64 64" tabindex="0" role="slider" aria-valuemin="0" aria-valuemax="100"><path class="track" d="${arc(0, 1)}"/><path class="val"/><circle cx="32" cy="32" r="20"/><line x1="32" y1="17" x2="32" y2="24"/></svg><b></b><span></span>`;
  const svg = wrap.firstChild, val = svg.querySelector('.val'), line = svg.querySelector('line'), text = wrap.lastChild;
  wrap.querySelector('b').textContent = name; svg.setAttribute('aria-label', name);
  const paint = () => {
    const x = clamp(get(), 0, 1), a = Math.min(x, zero), b = Math.max(x, zero);
    val.setAttribute('d', b - a < 0.004 ? '' : arc(a, b)); line.setAttribute('transform', `rotate(${x * 270 - 135} 32 32)`);
    text.textContent = show(); svg.setAttribute('aria-valuenow', Math.round(x * 100)); svg.setAttribute('aria-valuetext', show());
  };
  let drag = null;
  svg.onpointerdown = e => { e.preventDefault(); svg.focus({ preventScroll: true }); svg.setPointerCapture(e.pointerId); drag = { y: e.clientY, x: e.clientX, v: get() }; wake(); };
  svg.onpointermove = e => { if (!drag) return; const k = e.shiftKey ? 900 : 190; drag.v = clamp(drag.v + (drag.y - e.clientY + (e.clientX - drag.x) * 0.5) / k, 0, 1); drag.y = e.clientY; drag.x = e.clientX; set(drag.v); };
  svg.onpointerup = svg.onpointercancel = () => { if (drag) { drag = null; commit(); } };
  svg.ondblclick = () => { set(home()); commit(); };
  svg.addEventListener('wheel', e => { e.preventDefault(); set(clamp(get() - Math.sign(e.deltaY) * 0.02, 0, 1)); commit(); }, { passive: false });
  svg.onkeydown = e => {
    const d = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 5, PageDown: -5 }[e.key];
    if (d) set(clamp(get() + d * (id === 'int' ? 1 / 36 : 0.02), 0, 1)); else if (e.key === 'Home') set(0); else if (e.key === 'End') set(1); else return;
    e.preventDefault(); e.stopPropagation(); commit();
  };
  (knobs[id] ||= []).push(paint); paint(); return wrap;
}
const paintKnob = k => { for (const f of knobs[k] || []) f(); };
const startOf = k => { const own = S.sec === 'mina' && mine.find(m => m.name === S.name), s = BANK.find(b => b.id === S.sec)?.sounds.find(x => x[0] === S.name); return (own ? own.p : s ? soundParams(s) : DEFAULTS)[k] ?? DEFAULTS[k]; };
const pKnob = k => knob(k, () => toPos(k, S.p[k]), x => setP(k, fromPos(k, x)), PARAMS[k][0], () => PARAMS[k][5](S.p[k]), () => toPos(k, startOf(k)), PARAMS[k][1] < 0 && k !== 'vol' ? toPos(k, 0) : 0);
const qKnob = k => { const [n, a, b, d] = SEQ[k]; return knob(k, () => (S[k] - a) / (b - a), x => { S[k] = a + (b - a) * x; sendSeq(); paintKnob(k); }, n, () => Math.round(S[k] * 100) + ' %', () => (d - a) / (b - a)); };

const choice = k => {
  const row = el('div', { className: 'row' }, el('span', { textContent: CHOICES[k][0] })), bs = CHOICES[k][1].map((t, i) => el('button', { textContent: t, onclick: () => { setP(k, i); commit(); } }));
  row.append(...bs); row.setAttribute('role', 'group'); row.setAttribute('aria-label', CHOICES[k][0]);
  const paint = () => bs.forEach((b, i) => b.setAttribute('aria-pressed', S.p[k] === i)); (knobs[k] ||= []).push(paint); paint(); return row;
};
const kn = (...ks) => el('div', { className: 'knobs' }, ...ks.map(pKnob));

const toggles = [];
const paintToggles = () => toggles.forEach(f => f());
const toggle = (k, text, after) => { const b = el('button', { textContent: text, onclick: () => { S[k] = !S[k]; sendSeq(); paintToggles(); after?.(); store.set('nu', S); } }); toggles.push(() => b.setAttribute('aria-pressed', k === 'mute' ? !S.mute : S[k])); return b; };
let stepEls = [];
const VIEWS = {
  ton: ['Ton', () => [kn('w1', 'uni', 'w2', 'mix2', 'int', 'det', 'fm'), choice('sub8')]],
  filter: ['Filter', () => [kn('cut', 'res', 'famt', 'fdec', 'fdrv', 'key'), choice('ftype'), choice('dtype')]],
  form: ['Form', () => [kn('a', 'd', 's', 'r', 'glide', 'punch', 'comp')]],
  rorelse: ['Rörelse', () => [el('p', { className: 'note', textContent: 'Ratten Rörelse här ovanför bestämmer hur mycket.' }), choice('ltgt'), choice('lrate'), choice('lshape')]],
  monster: ['Mönster', () => {
    const steps = el('div', { id: 'steps' }); stepEls = S.steps.map((_, i) => stepEl(i)); steps.append(...stepEls);
    return [steps,
      el('div', { className: 'row' }, toggle('mute', 'Basmönster', () => { setRoot(null); how(); }), el('button', { textContent: 'Nytt mönster', onclick: newPattern }), el('button', { textContent: 'Töm', onclick: () => { S.steps = S.steps.map(() => ({ on: 0, n: 0, a: 0, s: 0 })); S.lock = true; changedSteps(); } }), toggle('lock', 'Behåll när jag byter ljud')),
      el('div', { className: 'row beat' }, toggle('kick', 'Kick'), toggle('clap', 'Klapp'), toggle('hat', 'Hatt'), qKnob('pump'), qKnob('swing'), qKnob('gate'))];
  }]
};
function showView(id) {
  view = id; const macro = new Set(['sub', 'dist', 'ldep', 'wid', 'room', 'vol']);
  for (const k in knobs) if (!macro.has(k)) delete knobs[k];
  toggles.length = 0; stepEls = [];
  $('view').replaceChildren(...VIEWS[id][1]()); [...$('views').children].forEach(b => { b.setAttribute('aria-selected', b.dataset.v === id); b.tabIndex = b.dataset.v === id ? 0 : -1; });
  if (id === 'monster') { paintSteps(); paintToggles(); paintNow(); }
}

// ---------------------------------------------------------------- Mönster
function ladder() { const sc = SCALES[S.scale][1], out = []; for (let o = -1; o <= 1; o++) for (const n of sc) if (o * 12 + n <= 12) out.push(o * 12 + n); return out.includes(12) ? out : [...out, 12]; }
function stepEl(i) {
  const lane = el('button', { className: 'lane' }, el('i')), hard = el('button', { textContent: '!', title: 'Hårt slag' }), tie = el('button', { textContent: '→', title: 'Bind till nästa' });
  const edit = f => { f(S.steps[i]); S.lock = true; sendSeq(); paintSteps(); paintToggles(); };
  const nudge = (from, d) => { const l = ladder(); let j = l.reduce((b, n, q) => Math.abs(n - from) < Math.abs(l[b] - from) ? q : b, 0); return l[clamp(j + d, 0, l.length - 1)]; };
  let drag = null;
  lane.onpointerdown = e => { lane.setPointerCapture(e.pointerId); drag = { y: e.clientY, n: S.steps[i].n, moved: false }; };
  lane.onpointermove = e => { if (!drag) return; const d = Math.round((drag.y - e.clientY) / 9); if (d || drag.moved) { drag.moved = true; edit(s => { s.on = 1; s.n = nudge(drag.n, d); }); } };
  lane.onpointerup = () => { if (drag && !drag.moved) edit(s => { s.on = s.on ? 0 : 1; }); drag = null; commit(); };
  lane.onpointercancel = () => { drag = null; commit(); };
  lane.onkeydown = e => { const d = { ArrowUp: 1, ArrowDown: -1 }[e.key]; if (d) edit(s => { s.on = 1; s.n = nudge(s.n, d); }); else if (e.key === 'Enter' || e.key === ' ') edit(s => { s.on = s.on ? 0 : 1; }); else return; e.preventDefault(); e.stopPropagation(); commit(); };
  hard.onclick = () => { edit(s => { s.a ^= 1; }); commit(); }; tie.onclick = () => { edit(s => { s.s ^= 1; }); commit(); };
  return el('div', { className: 'step' }, lane, hard, tie);
}
function paintSteps() {
  stepEls.forEach((e, i) => {
    const s = S.steps[i], [lane, hard, tie] = e.children, b = lane.firstChild; e.classList.toggle('on', !!s.on); e.classList.toggle('hard', !!s.a); e.classList.toggle('tie', !!(s.s && s.on));
    b.textContent = noteName(base() + s.n); b.style.bottom = clamp((s.n + 12) / 24, 0, 1) * (lane.clientHeight - (s.a ? 40 : 28)) + 'px';
    lane.setAttribute('aria-label', `Steg ${i + 1}: ${s.on ? noteName(base() + s.n) : 'paus'}`); hard.setAttribute('aria-pressed', !!s.a); hard.setAttribute('aria-label', `Steg ${i + 1} hårt`); tie.setAttribute('aria-pressed', !!s.s); tie.setAttribute('aria-label', `Bind steg ${i + 1} till nästa`);
  });
}
const paintNow = () => stepEls.forEach((e, i) => e.classList.toggle('now', i === info.step));

// ---------------------------------------------------------------- Plattor
const ROWS = ['ASDFGHJKL', 'QWERTYUIO'];
function buildPads() {
  const sc = SCALES[S.scale][1], cols = sc.length + 1, box = $('pads'); box.style.gridTemplateColumns = `repeat(${cols}, 1fr)`; box.replaceChildren();
  for (const r of [1, 0]) for (let c = 0; c < cols; c++) {
    const n = base() + r * 12 + (sc[c] ?? 12), letter = ROWS[r][c] || '', p = el('button', { className: 'pad' + (c % sc.length ? '' : ' root') }, el('b', { textContent: noteName(n) }), el('small', { textContent: letter }));
    p.dataset.n = n; p.dataset.code = letter && 'Key' + letter; p.tabIndex = -1; p.setAttribute('aria-label', `${noteName(n)}, ${r ? 'övre' : 'nedre'} raden`); box.append(p);
  }
}
const down = new Map();                                       // allt som hålls nere: finger, tangent, MIDI
function press(who, n, pad, vel) {
  wake(); const old = down.get(who); down.set(who, { ...old, n, pad });
  if (playing && !rec && !S.mute) setRoot(n); else send({ on: n, vel });
  if (old && old.n !== n && ![...down.values()].some(d => d.n === old.n)) send({ off: old.n });
  old?.pad?.classList.remove('held'); pad?.classList.add('held');
}
function lift(who) {
  const d = down.get(who); if (!d) return; down.delete(who); d.pad?.classList.remove('held');
  if (![...down.values()].some(o => o.n === d.n)) send({ off: d.n }); if (!down.size) send({ expr: 0 });
}
const pads = $('pads');
pads.onpointerdown = e => { const p = e.target.closest('.pad'); if (!p) return; e.preventDefault(); try { p.releasePointerCapture(e.pointerId); } catch { /* mus */ } p.style.setProperty('--e', 0.5); down.set(e.pointerId, { y: e.clientY }); press(e.pointerId, +p.dataset.n, p); };
addEventListener('pointermove', e => {
  const d = down.get(e.pointerId); if (!d || d.y == null) return;
  const x = clamp((d.y - e.clientY) / 110, -1, 1), p = document.elementFromPoint(e.clientX, e.clientY)?.closest?.('.pad'); send({ expr: x });
  if (p && Math.abs(e.clientX - (d.pad.getBoundingClientRect().left + d.pad.offsetWidth / 2)) > d.pad.offsetWidth / 2 && +p.dataset.n !== d.n) press(e.pointerId, +sameRow(d.pad, p).dataset.n, sameRow(d.pad, p));
  d.pad = down.get(e.pointerId).pad; d.pad.style.setProperty('--e', 0.5 + x / 2);
});
// I sidled stannar man på samma rad, även om fingret drar uppåt för mer ljus
const sameRow = (from, to) => { const all = [...pads.children], cols = all.length / 2; return all[Math.floor(all.indexOf(from) / cols) * cols + all.indexOf(to) % cols]; };
for (const t of ['pointerup', 'pointercancel']) addEventListener(t, e => lift(e.pointerId));
addEventListener('blur', () => { for (const k of [...down.keys()]) lift(k); });
let litNote = null;
function paintLit() { const n = info.on ? Math.round(info.note) : null; if (n === litNote) return; litNote = n; for (const p of pads.children) p.classList.toggle('lit', +p.dataset.n === n); }

addEventListener('keydown', e => {
  if (e.target.closest?.('input, select, dialog')) return;
  if ((e.metaKey || e.ctrlKey) && e.code === 'KeyZ') { e.preventDefault(); return e.shiftKey ? travel(future, past) : travel(past, future); }
  if (e.metaKey || e.ctrlKey || e.altKey) return;
  if (e.code === 'Space') { if (e.target.closest?.('button, summary')) return; e.preventDefault(); if (!e.repeat) setPlay(!playing); return; }
  if (e.repeat) return;
  if (e.code === 'KeyZ') return octave(-1); if (e.code === 'KeyX') return octave(1);
  if (!e.target.closest?.('[role=tab]')) { if (e.key === 'ArrowRight') return hop(1); if (e.key === 'ArrowLeft') return hop(-1); }
  const p = [...pads.children].find(q => q.dataset.code === e.code); if (p) { p.style.setProperty('--e', 0.5); press(e.code, +p.dataset.n, p); }
});
addEventListener('keyup', e => lift(e.code));
addEventListener('click', e => { if (e.detail && e.target.closest?.('button')) document.activeElement?.blur?.(); if (!e.target.closest?.('#more') || e.target.closest('#more button')) $('more').open = false; });

function octave(d) { S.oct = clamp(S.oct + d, -1, 2); keyChange(); }
function keyChange() { for (const k of [...down.keys()]) lift(k); root = null; sendSeq(); paintKeys(); paintSteps(); store.set('nu', S); }
function paintKeys() { $('key').value = S.key; $('scale').value = S.scale; $('oct').textContent = 'Oktav ' + (S.oct + 1); $('down').disabled = S.oct < 0; $('up').disabled = S.oct > 1; litNote = null; buildPads(); }

// ---------------------------------------------------------------- Konen
const cone = $('cone'), g = cone.getContext('2d'), N = 240, ring = new Float32Array(N), goal = new Float32Array(N), buf = new Float32Array(8192);
let level = 0, coneR = 0, grab = false, lookAt = 0, dirty = true;
// Tar ut ett varv av vågen (två perioder, så att suben får plats) och böjer ihop det till en ring
function oneTurn(x, sr, f) {
  const len = Math.min(x.length / 2 - 2, 2 * sr / f), lp = Math.exp(-2 * Math.PI * f * 0.7 / sr); let y = 0, at = 0, prev = 0, pk = 1e-4;
  for (let i = 0; i < len * 2 - 2 && i < x.length - len - 2; i++) { y = x[i] + (y - x[i]) * lp; if (i > len * 0.5 && prev < 0 && y >= 0) { at = i; break; } prev = y; }
  const pick = i => { const p = at + i / N * len, k = Math.floor(p); return x[k] + (x[k + 1] - x[k]) * (p - k); }, gap = pick(N) - pick(0);
  for (let i = 0; i < N; i++) { goal[i] = pick(i) - gap * i / N; pk = Math.max(pk, Math.abs(goal[i])); }
  for (let i = 0; i < N; i++) goal[i] /= pk; return pk;
}
// När det är tyst visas ändå vågen som ljudet skulle ha
function look() { dirty = true; if (!lookAt) lookAt = setTimeout(() => { lookAt = 0; if (info.env > 0.01) return; const e = createEngine(24000), a = new Float32Array(6400), b = new Float32Array(6400); e.msg({ p: S.p }); e.msg({ on: 41 }); e.process(a, b, 6400); oneTurn(a.subarray(2400), 24000, e.info().f); dirty = true; }, 60); }
// Varje anslag skickar en tryckvåg över sidan
function ripple() {
  const m = $('stage').parentElement; if (calm.matches || document.hidden || !coneR || m.querySelectorAll('.ripple').length > 5) return;
  const a = m.getBoundingClientRect(), b = cone.getBoundingClientRect(), r = el('i', { className: 'ripple', onanimationend: () => r.remove() });
  r.style.cssText = `width:${coneR * 2}px;height:${coneR * 2}px;left:${b.left - a.left + b.width / 2 - coneR}px;top:${b.top - a.top + b.height / 2 - coneR}px`; m.prepend(r);
}
const xy = () => [toPos('cut', S.p.cut), S.p.res];
function draw() {
  requestAnimationFrame(draw);
  const live = an && info.env > 0.004; let now = 0;
  if (live) { an.getFloatTimeDomainData(buf); now = oneTurn(buf, ctx.sampleRate, info.f); }
  level += (Math.min(1, now * 1.3) - level) * (now > level ? 0.5 : 0.14);
  if (!live && !dirty && level < 0.003) return;
  let moving = 0; for (let i = 0; i < N; i++) { const d = goal[i] - ring[i]; ring[i] += d * 0.35; moving = Math.max(moving, Math.abs(d)); } dirty = moving > 0.004;

  const w = cone.clientWidth, h = cone.clientHeight, q = Math.min(2, devicePixelRatio || 1); if (!w || !h) return;
  if (cone.width !== Math.round(w * q) || cone.height !== Math.round(h * q)) { cone.width = Math.round(w * q); cone.height = Math.round(h * q); }
  g.setTransform(q, 0, 0, q, 0, 0); g.clearRect(0, 0, w, h);
  const c = section().color, ink = '#1c110d', cream = '#fff3dc', cx = w / 2, cy = h / 2, R = Math.min(w, h) / 2 * 0.95, push = calm.matches ? 0 : level;
  const disc = (r, fill, x = cx, y = cy) => { g.beginPath(); g.arc(x, y, r, 0, 7); g.fillStyle = fill; g.fill(); };
  coneR = R;
  disc(R, ink); g.beginPath(); g.arc(cx, cy, R * 0.965, 0, 7); g.strokeStyle = cream; g.lineWidth = R * 0.012; g.stroke();
  for (let i = 0; i < 8; i++) { const a = (i + 0.5) * Math.PI / 4; disc(R * 0.021, cream, cx + Math.cos(a) * R * 0.905, cy + Math.sin(a) * R * 0.905); }
  disc(R * 0.85, '#2c1b14'); g.lineWidth = R * 0.05; g.beginPath(); g.arc(cx, cy, R * 0.79, 0, 7); g.strokeStyle = '#463027'; g.stroke();
  const cr = R * (0.735 + push * 0.015); disc(cr, '#120a07');
  // Ringarna är vågformen
  const amp = R * (0.028 + level * 0.03); g.strokeStyle = c; g.lineJoin = 'round';
  for (let k = 0; k < 8; k++) {
    const r0 = R * (0.315 + k * 0.052) * (1 + push * (0.05 - k * 0.004)); g.globalAlpha = 0.35 + 0.65 * (1 - k / 8); g.lineWidth = Math.max(1.2, R * 0.0125 * (1 - k * 0.06)); g.beginPath();
    for (let i = 0; i <= N; i++) { const a = i / N * Math.PI * 2 - Math.PI / 2, r = r0 + ring[i % N] * amp * (1.1 - k * 0.07); g.lineTo(cx + Math.cos(a) * r, cy + Math.sin(a) * r); } g.stroke();
  }
  g.globalAlpha = 1; const cap = R * (0.225 + push * 0.028); disc(cap, c); g.beginPath(); g.arc(cx, cy, cap * 0.78, Math.PI * 1.05, Math.PI * 1.45); g.strokeStyle = 'rgb(255 255 255 / .65)'; g.lineWidth = cap * 0.09; g.lineCap = 'round'; g.stroke();
  // Handtaget: ljus i sidled, resonans i höjdled
  const [u, v] = xy(), s = R * 0.98, hx = cx + (u - 0.5) * s, hy = cy - (v - 0.5) * s;
  g.save(); g.beginPath(); g.arc(cx, cy, cr, 0, 7); g.clip(); g.strokeStyle = 'rgb(255 243 220 / .35)'; g.lineWidth = 1.5; g.beginPath(); g.moveTo(hx, 0); g.lineTo(hx, h); g.moveTo(0, hy); g.lineTo(w, hy); g.stroke(); g.restore();
  disc(grab ? 19 : 15, cream, hx, hy); disc(grab ? 8 : 6, ink, hx, hy);
  if (grab) { const t = `${PARAMS.cut[5](S.p.cut)}, ${PARAMS.res[5](S.p.res)}`; g.font = '600 15px Rubik, sans-serif'; const tw = g.measureText(t).width + 24, tx = clamp(hx - tw / 2, 4, w - tw - 4), ty = hy > 70 ? hy - 62 : hy + 30; g.beginPath(); g.roundRect(tx, ty, tw, 32, 16); g.fillStyle = cream; g.fill(); g.fillStyle = ink; g.textBaseline = 'middle'; g.fillText(t, tx + 12, ty + 17); }
}
const aim = e => { const b = cone.getBoundingClientRect(), s = Math.min(b.width, b.height) / 2 * 0.95 * 0.98; setP('res', clamp((b.top + b.height / 2 - e.clientY) / s + 0.5, 0, 1)); setP('cut', fromPos('cut', clamp((e.clientX - b.left - b.width / 2) / s + 0.5, 0, 1))); };
cone.onpointerdown = e => { cone.setPointerCapture(e.pointerId); grab = true; wake(); aim(e); if (!playing && !down.size) press('cone', base(), null); };
cone.onpointermove = e => { if (grab) aim(e); };
cone.onpointerup = cone.onpointercancel = () => { if (!grab) return; grab = false; dirty = true; lift('cone'); commit(); };
new ResizeObserver(() => { dirty = true; }).observe(cone);

// ---------------------------------------------------------------- Rita om allt
function paintBank() {
  const c = section().color; document.documentElement.style.setProperty('--c', c);
  [...$('tabs').children].forEach(b => { const on = b.dataset.s === S.sec; b.setAttribute('aria-selected', on); b.tabIndex = on ? 0 : -1; if (on) { const t = $('tabs'); t.scrollTo({ left: b.offsetLeft - (t.clientWidth - b.offsetWidth) / 2, behavior: 'smooth' }); } });
  const names = list(S.sec), box = $('sounds'); let act;
  box.replaceChildren(...names.map(n => { const b = el('button', { textContent: n, onclick: () => load(S.sec, n) }), on = n === S.name; b.setAttribute('aria-pressed', on); if (on) act = b; return b; }));
  box.append(el('p', { textContent: names.length ? section().about || '' : 'Här hamnar ljuden du sparar.' }));
  if (act) box.scrollLeft = act.offsetLeft - (box.clientWidth - act.offsetWidth) / 2;
  const s = BANK.find(b => b.id === S.sec)?.sounds.find(x => x[0] === S.name);
  $('name').textContent = S.name; $('about').textContent = s ? s[1] : 'Ditt eget ljud'; $('del').hidden = S.sec !== 'mina' || !names.includes(S.name); $('del').textContent = 'Ta bort';
}
function paintAll() { paintBank(); for (const k in knobs) paintKnob(k); paintSteps(); paintToggles(); look(); }
let toastT; function toast(t) { $('toast').textContent = t; $('toast').classList.add('show'); clearTimeout(toastT); toastT = setTimeout(() => $('toast').classList.remove('show'), 2600); }

// ---------------------------------------------------------------- Knappar
$('play').onclick = () => setPlay(!playing); $('rec').onclick = () => setRec(!rec);
const tempo = v => { S.bpm = clamp(Math.round(v), 60, 180); $('bpm').textContent = S.bpm; sendSeq(); store.set('nu', S); };
$('slower').onclick = () => tempo(S.bpm - 1); $('faster').onclick = () => tempo(S.bpm + 1);
{ let d = null; const b = $('bpm'); b.onpointerdown = e => { b.setPointerCapture(e.pointerId); d = { y: e.clientY, v: S.bpm }; }; b.onpointermove = e => { if (d) tempo(d.v + (d.y - e.clientY) / 4); }; b.onpointerup = b.onpointercancel = () => { d = null; }; }
$('undo').onclick = () => travel(past, future); $('redo').onclick = () => travel(future, past);
$('prev').onclick = () => hop(-1); $('next').onclick = () => hop(1);
$('dice').onclick = () => { surprise(); if (!playing) { press('dice', base(), null); setTimeout(() => lift('dice'), 420); } };
$('reset').onclick = () => { const keep = S.lock; S.lock = true; load(S.sec, S.name); S.lock = keep; paintToggles(); };
$('down').onclick = () => octave(-1); $('up').onclick = () => octave(1);
$('key').onchange = e => { S.key = +e.target.value; keyChange(); }; $('scale').onchange = e => { S.scale = e.target.value; keyChange(); };

$('save').onclick = () => { $('newname').value = S.sec === 'mina' ? S.name : S.name + ' 2'; $('ask').showModal(); $('newname').select(); };
$('cancel').onclick = () => $('ask').close();
$('ask').onclose = () => {
  const name = $('newname').value.trim(); if ($('ask').returnValue !== 'ok' || !name) return; $('ask').returnValue = '';
  const it = { name, p: { ...S.p }, steps: S.steps.map(s => ({ ...s })) }, i = mine.findIndex(m => m.name === name); if (i < 0) mine.push(it); else mine[i] = it;
  const ok = store.set('egna', mine); S.sec = 'mina'; S.name = name; paintBank(); commit(); toast(ok ? `${name} ligger i Mina ljud` : 'Webbläsaren lät mig inte spara. Kopiera länken i stället.');
};
$('del').onclick = () => {
  if ($('del').textContent === 'Ta bort') { $('del').textContent = 'Ta bort för gott?'; return; }
  mine = mine.filter(m => m.name !== S.name); store.set('egna', mine); toast(`${S.name} är borttaget`); if (mine.length) load('mina', mine[0].name); else load('analog', 'Sammet');
};

$('link').onclick = async () => {
  const small = {}; for (const k in S.p) if (S.p[k] !== DEFAULTS[k]) small[k] = +S.p[k].toFixed(4);
  const data = JSON.stringify({ name: S.name, p: small, steps: S.steps, bpm: S.bpm, key: S.key, scale: S.scale, oct: S.oct, swing: S.swing, gate: S.gate });
  const url = location.href.split('#')[0] + '#' + btoa(String.fromCharCode(...new TextEncoder().encode(data))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
  try { await navigator.clipboard.writeText(url); toast('Länken är kopierad'); } catch { history.replaceState(null, '', url); toast('Länken står nu i adressfältet'); }
};
$('wav').onclick = async () => {
  toast('Renderar fyra takter …'); await new Promise(r => setTimeout(r, 60));
  const sr = 44100, bar = Math.round(sr * 240 / S.bpm), n = bar * 5, L = new Float32Array(n), R = new Float32Array(n), e = createEngine(sr);
  e.msg({ p: S.p, seq: { ...seqMsg(), rec: false, mute: false, kick: false, clap: false, hat: false, pump: 0 } }); e.msg({ play: true });
  for (let i = 0; i < n; i += 4096) { const m = Math.min(4096, n - i); e.process(L.subarray(i, i + m), R.subarray(i, i + m), m); if (i % 65536 === 0) await new Promise(r => setTimeout(r)); }
  // Första takten är insvängning. De fyra sista går runt utan skarv
  const len = bar * 4, d = new DataView(new ArrayBuffer(44 + len * 6)), str = (o, s) => [...s].forEach((c, i) => d.setUint8(o + i, c.charCodeAt(0)));
  str(0, 'RIFF'); d.setUint32(4, 36 + len * 6, true); str(8, 'WAVEfmt '); d.setUint32(16, 16, true); d.setUint16(20, 1, true); d.setUint16(22, 2, true); d.setUint32(24, sr, true); d.setUint32(28, sr * 6, true); d.setUint16(32, 6, true); d.setUint16(34, 24, true); str(36, 'data'); d.setUint32(40, len * 6, true);
  let o = 44; for (let i = bar; i < n; i++) for (const x of [L[i], R[i]]) { const v = Math.round(clamp(x, -1, 1) * 8388607); d.setUint8(o++, v & 255); d.setUint8(o++, v >> 8 & 255); d.setUint8(o++, v >> 16 & 255); }
  const a = el('a', { href: URL.createObjectURL(new Blob([d], { type: 'audio/wav' })), download: `muller-${S.name.toLowerCase().replace(/å|ä/g, 'a').replace(/ö/g, 'o').replace(/[^a-z0-9]+/g, '-')}-${S.bpm}bpm.wav` });
  document.body.append(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(a.href), 20000); toast('Klart. Fyra takter bas, utan trummor.');
};

// ---------------------------------------------------------------- MIDI
let cc = store.get('midi', {}), learning = false, settle;
$('midi').onclick = async () => {
  if (!navigator.requestMIDIAccess) return toast('Webbläsaren saknar MIDI. Prova Chrome på datorn.');
  try {
    const m = await navigator.requestMIDIAccess(), hook = () => { for (const i of m.inputs.values()) i.onmidimessage = onMidi; }; hook(); m.onstatechange = hook; wake(); $('learn').hidden = false;
    const names = [...m.inputs.values()].map(i => i.name); toast(names.length ? 'Kopplad: ' + names.join(', ') : 'MIDI är på. Koppla in ett instrument.');
  } catch { toast('MIDI fick inte tillåtelse i webbläsaren.'); }
};
$('learn').onclick = () => { learning = !learning; $('learn').setAttribute('aria-pressed', learning); toast(learning ? 'Rör en ratt här på skärmen och vrid sedan på din kontroller' : 'Inlärningen är avstängd'); };
function onMidi(e) {
  const [st, a, b] = e.data, type = st & 0xf0, id = (st & 15) + ':' + a;
  if (type === 0x90 && b) press('m' + a, a, null, b / 127); else if (type === 0x80 || type === 0x90) lift('m' + a);
  else if (type === 0xe0) send({ bend: ((b << 7 | a) - 8192) / 4096 });
  else if (type === 0xb0) {
    if (learning && cc[id] !== touched) { for (const k in cc) if (cc[k] === touched) delete cc[k]; cc[id] = touched; store.set('midi', cc); toast(`${PARAMS[touched]?.[0] || CHOICES[touched][0]} styrs nu av din ratt`); }
    const k = cc[id]; if (PARAMS[k]) setP(k, fromPos(k, b / 127)); else if (CHOICES[k]) setP(k, Math.min(CHOICES[k][1].length - 1, Math.floor(b / 128 * CHOICES[k][1].length))); else if (a === 1) send({ expr: b / 127 });
    if (k) { clearTimeout(settle); settle = setTimeout(commit, 350); }
  }
}

// ---------------------------------------------------------------- Start
const arrows = box => { box.onkeydown = e => { const d = { ArrowRight: 1, ArrowLeft: -1 }[e.key]; if (!d) return; const k = [...box.children], n = k[(k.indexOf(document.activeElement) + d + k.length) % k.length]; e.preventDefault(); e.stopPropagation(); n.click(); n.focus(); }; };
for (const b of [...BANK, MINE]) { const t = el('button', { textContent: b.name, onclick: () => { const l = list(b.id); if (b.id === S.sec) return; if (l.length) load(b.id, l[0]); else { S.sec = b.id; paintBank(); } } }); t.dataset.s = b.id; t.role = 'tab'; t.style.setProperty('--t', b.color); t.setAttribute('role', 'tab'); $('tabs').append(t); }
for (const v in VIEWS) { const t = el('button', { textContent: VIEWS[v][0], onclick: () => showView(v) }); t.dataset.v = v; t.setAttribute('role', 'tab'); $('views').append(t); }
arrows($('tabs')); arrows($('views'));
KEYS.forEach((k, i) => $('key').append(el('option', { value: i, textContent: k }))); for (const k in SCALES) $('scale').append(el('option', { value: k, textContent: SCALES[k][0] }));

let shared = null;
if (location.hash.length > 20) {
  try { shared = JSON.parse(new TextDecoder().decode(Uint8Array.from(atob(location.hash.slice(1).replace(/-/g, '+').replace(/_/g, '/')), c => c.charCodeAt(0)))); } catch { /* ingen giltig länk */ }
  history.replaceState(null, '', location.pathname + location.search);
}
const saved = store.get('nu', null), first = BANK.find(b => b.id === 'analog').sounds[0];
S = clean(shared ? { ...shared, sec: 'mina', lock: true } : saved?.p ? saved : { ...S, p: soundParams(first), steps: readPattern(first[2]) });
last = snap(); $('bpm').textContent = S.bpm;
$('macros').append(...['sub', 'dist', 'ldep', 'wid', 'room', 'vol'].map(pKnob));
showView('ton'); paintKeys(); paintAll(); commit(); how(); draw();
if (shared) toast(`Någon delade ${S.name} med dig. Tryck Starta.`);
