import { loadFace } from './face.js';
import { Look } from './look.js';
import { Pull, EXPRESSIONS, partLabel } from './pull.js';
import { Take, Recorder, sampleTake, RATE, MAX } from './take.js';
import { pickCodec, makeVideo, toCSV, toJSON, fromJSON, deliver } from './save.js';
import { Raycaster, Vector2, Vector3 } from './vendor/three.module.min.js';

const $ = id => document.getElementById(id), clamp = (v, a, b) => Math.min(b, Math.max(a, v));
const ease = t => (t = clamp(t, 0, 1), t * t * (3 - 2 * t));
const say = t => { if ($('status').textContent !== t) $('status').textContent = t; };
const calm = matchMedia('(prefers-reduced-motion:reduce)').matches;
const phone = matchMedia('(max-width:760px),(max-height:520px)');
const IDLE = matchMedia('(max-width:760px)').matches ? 'Pull the face. Drag beside it to turn the head.' : 'Pull a brow, an eyelid, a cheek, a lip or the chin. Drag beside the face to turn the head.';

let face;
try { face = await loadFace('face.json', b => say(`Loading the face… ${(b / 1048576).toFixed(1)} of 3.3 MB`)); }
catch (e) { say('The face could not be loaded. Check the connection and reload the page.'); throw e; }
let look;
try { look = new Look($('view'), face); }
catch (e) { say('This browser could not start 3D graphics (WebGL), which the face needs.'); throw e; }

const ch = face.ch, N = face.channels.length, HEADS = [ch.headYaw, ch.headPitch, ch.headRoll], LIMIT = [1.35, .7, .6];
const LANES = [['Brows', /^brow/], ['Eyes', /^eye/], ['Nose, cheeks', /^(nose|cheek)/], ['Mouth', /^mouth/], ['Jaw', /^jaw/], ['Head', /^head/]]
  .map(([name, re]) => ({ name, list: face.channels.map((c, i) => re.test(c) ? i : -1).filter(i => i >= 0) }));

// ---------------------------------------------------------------- state
let take = sampleTake(ch, N, EXPRESSIONS), t = 0, mode = 'idle', once = false;   // idle, play, armed, rec, layer
let recorder = null, recTime = 0, before = null, busy = false, zoom = 1, aspect = 3 / 4, dirty = true;
const now = new Float32Array(N), shown = new Float32Array(N).fill(9);
// A channel is either free (follows the take, or rests at zero) or held (follows your hand).
const held = new Uint8Array(N), goal = new Float32Array(N), user = new Float32Array(N), speed = new Float32Array(N), lag = new Float32Array(N).fill(.06), mix = new Float32Array(N), moved = new Uint8Array(N);
const undo = [];
const rolling = () => mode === 'rec' || mode === 'layer';

function hold(k, v, slow = .06) {
  if (!held[k]) { user[k] = now[k]; speed[k] = 0; held[k] = 1; }
  goal[k] = v; lag[k] = slow; mix[k] = 1;
}
function free(list = now.keys()) { for (const k of list) if (held[k]) { held[k] = 0; mix[k] = 1; user[k] = now[k]; } }
function letGo(list) { for (const k of list) { held[k] = 0; mix[k] = 1; user[k] = now[k]; } }   // ease from here to whatever comes next
function remember() {
  undo.push({ take, held: held.slice(), goal: goal.slice() });
  if (undo.length > 60) undo.shift();
  $('undo').disabled = false;
}
function back() {
  if (rolling() || !undo.length) return;
  const u = undo.pop(); $('undo').disabled = !undo.length;
  if (u.take !== take) { setMode('idle'); setTake(u.take); }
  for (let k = 0; k < N; k++) if (u.held[k]) hold(k, u.goal[k], .1); else if (held[k]) letGo([k]);
}
const springs = () => $('release').value === 'spring';

// Blinks are laid over everything else, so they work in the middle of any movement.
let blinkAt = -9, nextBlink = 2;
const blinkNow = s => s < 0 || s > .34 ? 0 : s < .09 ? ease(s / .09) : s < .13 ? 1 : 1 - ease((s - .13) / .21);

function advance(dt, clock) {
  const resting = mode === 'rec' || mode === 'armed';
  for (let k = 0; k < N; k++) {
    const b = resting ? 0 : take.at(t, k);
    moved[k] = held[k] || mix[k] > 0 ? 1 : 0;
    if (held[k]) {                                // critically damped spring: no jerks, no overshoot
      const w = 2 / lag[k], x = w * dt, e = 1 / (1 + x + .48 * x * x + .235 * x * x * x), d = user[k] - goal[k], s = (speed[k] + w * d) * dt;
      speed[k] = (speed[k] - w * s) * e; user[k] = goal[k] + (d + s) * e; now[k] = user[k];
    } else if (mix[k] > 0) {
      mix[k] = Math.max(0, mix[k] - dt / .38);
      now[k] = b + (user[k] - b) * ease(mix[k]);
    } else now[k] = b;
  }
  if ($('blinks').checked && mode !== 'play' && mode !== 'layer' && clock > nextBlink) { blinkAt = clock; nextBlink = clock + 2 + Math.random() * 3.5; }
  const e = blinkNow(clock - blinkAt);
  if (e > 0) for (const k of [ch.eyeBlink_L, ch.eyeBlink_R]) { now[k] = Math.max(now[k], e); moved[k] = 1; }
}

// ---------------------------------------------------------------- transport
function setMode(m) {
  const was = mode; mode = m;
  document.body.classList.toggle('recording', rolling()); document.body.classList.toggle('armed', m === 'armed');
  $('record').lastElementChild.textContent = m === 'armed' ? 'Start now' : rolling() ? 'Stop' : 'Record';
  $('play').textContent = m === 'play' ? 'Pause' : 'Play';
  for (const id of ['openSave', 'openSliders']) $(id).disabled = false;
  $('openSave').disabled = rolling() || m === 'armed';
  $('layer').disabled = rolling() || m === 'armed'; $('play').disabled = rolling();
  $('undo').disabled = rolling() || !undo.length;
  say(m === 'armed' ? 'Ready. The take starts when you touch the face.' : m === 'rec' ? 'Recording. Pull, push, turn the head, then press Stop.'
    : m === 'layer' ? 'Adding a layer. Only the parts you move are replaced.' : was !== m && m === 'idle' ? IDLE : m === 'play' && was === 'play' ? $('status').textContent : IDLE);
  dirty = true;
}
function arm() {
  const loose = []; for (let k = 0; k < N; k++) if (!held[k] && Math.abs(now[k]) > 1e-4) loose.push(k);
  setMode('armed'); letGo(loose);
}
function roll() {                                 // start a new take from what is on screen
  before = { take, held: held.slice(), goal: goal.slice() };
  recorder = new Recorder(N); recorder.start(0, now); recTime = 0; setMode('rec');
}
function rollLayer() {
  before = { take, held: held.slice(), goal: goal.slice() };
  const next = take.copy(); next.name = ''; setTake(next, true);
  t = take.from; recorder = new Recorder(N, take); recorder.start(t, now); setMode('layer');
}
function stop() {
  const made = mode === 'rec' ? recorder.finish() : null;
  recorder = null; mode = 'idle'; if (made?.n > 6) setTake(made);
  undo.push(before); grabs.clear(); document.body.classList.remove('grabbing'); free(); t = take.from; once = false; drawLanes(); setMode('play'); keep();
}
function play(single = false) {
  if (rolling()) return;
  free(); if (t >= take.to - .02 || t < take.from) t = take.from;
  once = single; setMode('play');
}
$('record').onclick = () => rolling() ? stop() : mode === 'armed' ? roll() : arm();
$('layer').onclick = rollLayer;
$('play').onclick = () => mode === 'play' ? setMode('idle') : play();
$('undo').onclick = back;

function setTake(next, quiet) { take = next; t = clamp(t, take.from, take.to); drawLanes(); placeTrims(); if (!quiet) keep(); dirty = true; }

// ---------------------------------------------------------------- the last take survives a reload
const store = act => new Promise((ok, no) => {
  const o = indexedDB.open('grimas', 1); o.onupgradeneeded = () => o.result.createObjectStore('kv'); o.onerror = no;
  o.onsuccess = () => { const r = act(o.result.transaction('kv', 'readwrite').objectStore('kv')); r.onsuccess = () => ok(r.result); r.onerror = no; };
});
function keep() { try { store(s => s.put({ data: take.data, n: N, from: take.from, to: take.to, name: take.name }, 'take')).catch(() => {}); } catch { /* private mode */ } }

// ---------------------------------------------------------------- where the frame sits on screen
let W = 1, H = 1, frame = { x: 0, y: 0, w: 1, h: 1 };
const marks = $('marks').getContext('2d'), ratio = () => Math.min(2, devicePixelRatio || 1);
function layout() {
  if (busy) return;
  W = innerWidth; H = Math.round(document.querySelector('footer').getBoundingClientRect().top);   // the picture ends where the deck begins
  $('view').style.height = $('marks').style.height = H + 'px';
  const r = $('free').getBoundingClientRect(), pad = 12, w = Math.max(60, r.width - pad * 2), h = Math.max(60, r.height - pad * 2);
  const fw = Math.min(w, h * aspect), fh = fw / aspect;
  frame = { x: r.left + (r.width - fw) / 2, y: r.top + (r.height - fh) / 2, w: fw, h: fh };
  if (W >= 1200 && $('sliders').hidden) frame.x = clamp(W / 2 - fw / 2, r.left + pad, r.right - pad - fw);   // centred on the page where there is room
  look.background('#ffffff', false); look.aim({ w: W, h: H, frame, zoom, ratio: ratio() });
  const m = $('marks'); m.width = W * ratio(); m.height = H * ratio();
  drawLanes(); placeTrims(); dirty = true;
}
new ResizeObserver(layout).observe($('free')); addEventListener('resize', layout);
$('frame').onchange = () => { const [a, b] = $('frame').value.split(':'); aspect = a / b; layout(); };
function setZoom(z) { zoom = clamp(z, .8, 3.2); layout(); }

// ---------------------------------------------------------------- your hand on the face
const ray = new Raycaster(), v2 = new Vector2(), v3 = new Vector3();
function pick(x, y) { v2.set(x / W * 2 - 1, 1 - y / H * 2); ray.setFromCamera(v2, look.camera); return face.hit(ray.ray.origin, ray.ray.direction); }
const toScreen = p => { v3.set(...p).project(look.camera); return [(v3.x + 1) / 2 * W, (1 - v3.y) / 2 * H]; };
const grabs = new Map();                          // one per finger
let hover = null, hoverXY = null, pinch = null;
const view = $('view');

view.onpointerdown = e => {
  if (busy || e.button > 0) return;
  view.setPointerCapture(e.pointerId); $('moods').querySelector('.on')?.classList.remove('on');
  if (mode === 'play') setMode('idle');
  remember();
  const h = pick(e.clientX, e.clientY), g = { x0: e.clientX, y0: e.clientY, x: e.clientX, y: e.clientY, touched: new Set() };
  if (h && h.region !== 'head') {
    g.hit = h; g.pull = new Pull(face, h, now, $('mirror').checked);
    g.scale = look.tall / frame.h; g.rest = face.at(face.rest, h);
  } else {
    g.head = HEADS.map(k => held[k] ? goal[k] : now[k]);
    const other = [...grabs.values()].find(o => o.head);
    if (other) pinch = { a: other, b: g, d: Math.hypot(other.x - g.x, other.y - g.y), r: Math.atan2(g.y - other.y, g.x - other.x), zoom, roll: held[HEADS[2]] ? goal[HEADS[2]] : now[HEADS[2]] };
  }
  grabs.set(e.pointerId, g); hover = null; document.body.classList.add('grabbing');
  if (mode === 'armed') roll();
  dirty = true;
};
view.onpointermove = e => {
  const g = grabs.get(e.pointerId);
  if (!g) { if (e.pointerType === 'mouse') hoverXY = [e.clientX, e.clientY]; return; }
  const dx = e.clientX - g.x0, dy = e.clientY - g.y0; g.x = e.clientX; g.y = e.clientY;
  if (g.pull) for (const [k, v] of g.pull.move(dx * g.scale, -dy * g.scale)) { hold(k, v); g.touched.add(k); }
  else if (pinch && (g === pinch.a || g === pinch.b)) {
    const { a, b } = pinch; setZoom(pinch.zoom * Math.hypot(a.x - b.x, a.y - b.y) / Math.max(20, pinch.d));
    let turn = Math.atan2(b.y - a.y, b.x - a.x) - pinch.r; turn = Math.atan2(Math.sin(turn), Math.cos(turn));
    hold(HEADS[2], clamp(pinch.roll - turn, -LIMIT[2], LIMIT[2]), .09);
  } else {
    const s = 2.6 / Math.max(260, frame.h * .75);
    if (e.shiftKey) hold(HEADS[2], clamp(g.head[2] - dx * s, -LIMIT[2], LIMIT[2]), .09);
    else if (Math.hypot(dx, dy) > 3) { hold(HEADS[0], clamp(g.head[0] + dx * s, -LIMIT[0], LIMIT[0]), .09); hold(HEADS[1], clamp(g.head[1] + dy * s * .8, -LIMIT[1], LIMIT[1]), .09); }
  }
  dirty = true;
};
view.onpointerup = view.onpointercancel = e => {
  const g = grabs.get(e.pointerId); if (!g) return;
  grabs.delete(e.pointerId); if (pinch && (g === pinch.a || g === pinch.b)) { const o = g === pinch.a ? pinch.b : pinch.a; pinch = null; o.x0 = o.x; o.y0 = o.y; o.head = HEADS.map(k => held[k] ? goal[k] : now[k]); }
  if (g.pull && springs()) letGo(g.touched);
  if (!grabs.size) document.body.classList.remove('grabbing');
  dirty = true;
};
view.onpointerleave = () => { hoverXY = null; hover = null; dirty = true; };
view.ondblclick = e => { if (!pick(e.clientX, e.clientY)) { for (const k of HEADS) hold(k, 0, .14); setZoom(1); } };
view.addEventListener('wheel', e => { e.preventDefault(); setZoom(zoom * Math.exp(-e.deltaY * (e.ctrlKey ? .01 : .0015))); }, { passive: false });
view.addEventListener('contextmenu', e => e.preventDefault());

// ---------------------------------------------------------------- expressions
const SHAPES = N - 3, GAZE = face.channels.map((c, i) => /^eyeLook/.test(c) ? i : -1).filter(i => i >= 0);
function express(values) {
  const list = [];
  for (let k = 0; k < SHAPES; k++) {
    const v = values[face.channels[k]] || 0;
    if (!v && Math.abs(now[k]) < 1e-3 && !held[k]) continue;
    if (GAZE.includes(k) && !v && Object.keys(values).length && !held[k]) continue;   // leave the gaze alone unless the expression needs it
    hold(k, v, .17); list.push(k);
  }
  return list;
}
function press(i, button) {                       // returns what to do on release
  if (busy) return () => {};
  if (mode === 'play') setMode('idle');
  remember(); if (mode === 'armed') roll();
  const neutral = !Object.keys(EXPRESSIONS[i].values).length;
  const list = express(EXPRESSIONS[i].values);
  if (neutral && !rolling()) for (const k of HEADS) hold(k, 0, .17);
  for (const b of $('moods').children) b.classList.toggle('on', b === button && !neutral);
  return () => { if (springs()) { letGo(list); button.classList.remove('on'); } };
}
const moodButtons = EXPRESSIONS.map((m, i) => {
  const b = document.createElement('button'), c = document.createElement('canvas'), key = i < 10 ? ` (${i})` : '';
  c.width = c.height = 168; b.append(c, m.name); b.title = m.name + key; $('moods').append(b);
  let done = null;
  b.onpointerdown = e => { if (e.pointerType === 'mouse' && !e.button || e.pointerType !== 'mouse' && springs()) { done = press(i, b); } };
  addEventListener('pointerup', () => { done?.(); done = null; }); b.addEventListener('pointercancel', () => { done?.(); done = null; });
  b.onclick = e => { if (e.detail === 0) { const d = press(i, b); setTimeout(d, 500); } else if (e.pointerType && e.pointerType !== 'mouse' && !springs()) press(i, b); };
  return b;
});
function thumbnails() {
  const w = new Float32Array(N);
  EXPRESSIONS.forEach((m, i) => {
    w.fill(0); for (const k in m.values) w[ch[k]] = m.values[k];
    face.pose(w); look.background('#ffffff', true); look.aim({ w: 168, h: 168, frame: { x: 0, y: 0, w: 168, h: 168 }, zoom: 1.24, ratio: 1 }); look.render();
    moodButtons[i].firstChild.getContext('2d').drawImage(view, 0, 0);
  });
  shown.fill(9);
}

// ---------------------------------------------------------------- sliders
const nice = s => s.replace(/^head/, '').replace(/([A-Z])/g, ' $1').trim().replace(/^./, c => c.toUpperCase()).replace(/ ./g, c => c.toLowerCase());
const inputs = [];
{
  const done = new Set();
  for (const lane of [LANES[5], ...LANES.slice(0, 5)]) {
    const h = document.createElement('h3'); h.textContent = lane.name; $('rows').append(h);
    for (const k of lane.list) {
      const name = face.channels[k], root = name.replace(/_[LR]$/, ''); if (done.has(root)) continue; done.add(root);
      const pair = root !== name ? [ch[root + '_R'], ch[root + '_L']] : [k], row = document.createElement('div'), label = document.createElement('span');
      row.className = 'row' + (pair.length < 2 ? ' one' : ''); label.textContent = { headYaw: 'Turn', headPitch: 'Nod', headRoll: 'Tilt' }[name] || nice(root); row.append(label);
      for (const p of pair) {
        const r = document.createElement('input'), hi = HEADS.indexOf(p); r.type = 'range'; r.id = 's-' + face.channels[p];
        r.min = hi < 0 ? 0 : -LIMIT[hi]; r.max = hi < 0 ? 1 : LIMIT[hi]; r.step = .005; r.value = 0;
        r.setAttribute('aria-label', label.textContent + (pair.length < 2 ? '' : p === pair[0] ? ', left on screen' : ', right on screen'));
        r.onpointerdown = () => { remember(); if (mode === 'play') setMode('idle'); if (mode === 'armed') roll(); };
        r.oninput = () => { if (mode === 'play') setMode('idle'); for (const q of $('mirror').checked ? pair : [p]) hold(q, +r.value, .05); dirty = true; };
        row.append(r); inputs.push([r, p]);
      }
      $('rows').append(row);
    }
  }
}
function showSliders(on) { $('sliders').hidden = !on; document.body.classList.toggle('sliding', on); $('openSliders').setAttribute('aria-expanded', on); shown.fill(9); (on ? $('closeSliders') : $('openSliders')).focus({ preventScroll: true }); }
$('openSliders').onclick = () => showSliders($('sliders').hidden); $('closeSliders').onclick = () => showSliders(false);

// ---------------------------------------------------------------- lanes
LANES.forEach(l => {
  const s = document.createElement('span'); s.textContent = l.name; $('names').append(s);
  const b = document.createElement('button'); b.textContent = 'Clear'; b.setAttribute('aria-label', `Clear ${l.name.toLowerCase()} from the take`);
  b.onclick = () => { remember(); const c = take.copy(); c.clear(l.list); if (mode === 'play') setMode('idle'); setTake(c); }; $('clears').append(b);
});
const curves = $('curves').getContext('2d');
let span = 1;
$('parts').onchange = () => { $('lanes').classList.toggle('open', $('parts').checked); layout(); };
function drawLanes() {
  const c = $('curves'), d = ratio(), w = c.width = Math.max(1, c.clientWidth * d), h = c.height = Math.max(1, c.clientHeight * d), split = !phone.matches || $('parts').checked;
  const shown = split ? LANES : [{ list: now.map((_, k) => k) }], row = h / shown.length;
  const live = mode === 'rec', data = live ? recorder.data : take.data, n = live ? recorder.n : take.n;
  span = live ? Math.max(8, recTime * 1.15) : Math.max(.1, take.length);
  curves.fillStyle = '#1b1a19';
  shown.forEach((l, i) => {
    let any = false; curves.beginPath(); curves.moveTo(0, (i + 1) * row);
    const end = Math.min(w, (n - 1) / RATE / span * w), step = Math.max(1, d);
    for (let x = 0; x <= end; x += step) {
      const a = Math.floor(x / w * span * RATE), b = Math.min(n - 1, Math.max(a, Math.floor((x + step) / w * span * RATE)));
      let m = 0; for (let s = a; s <= b; s++) for (const k of l.list) { const v = Math.abs(data[s * N + k]) / (k >= SHAPES ? .7 : 1); if (v > m) m = v; }
      if (m > .004) any = true; curves.lineTo(x, (i + 1) * row - Math.min(1, m) * (row - 3 * d));
    }
    curves.lineTo(end, (i + 1) * row); curves.fill();
    if (!live && split) $('clears').children[i].disabled = !any || rolling();
  });
  curves.fillStyle = '#c6c4c1'; for (let i = 1; i < shown.length; i++) curves.fillRect(0, i * row - d / 2, w, d);
}
const pct = s => clamp(s / span * 100, 0, 100) + '%', time = s => `${s / 60 | 0}:${(s % 60).toFixed(1).padStart(4, '0')}`;
function placeTrims() {
  $('in').style.left = $('cut0').style.width = pct(take.from); $('out').style.left = pct(take.to); $('cut1').style.left = pct(take.to);
  for (const [id, v] of [['in', take.from], ['out', take.to]]) { $(id).setAttribute('aria-valuenow', v.toFixed(1)); $(id).setAttribute('aria-valuetext', time(v)); $(id).setAttribute('aria-valuemax', take.length.toFixed(1)); }
}
const timeAt = e => { const r = $('track').getBoundingClientRect(); return clamp((e.clientX - r.left) / r.width, 0, 1) * span; };
function scrub(s) { if (rolling() || mode === 'armed') return; if (mode === 'play') setMode('idle'); free(); t = clamp(s, 0, take.length); dirty = true; }
$('track').onpointerdown = e => { if (e.target.closest('.trim')) return; $('track').setPointerCapture(e.pointerId); scrub(timeAt(e)); };
$('track').onpointermove = e => { if ($('track').hasPointerCapture(e.pointerId)) scrub(timeAt(e)); };
$('track').onkeydown = e => { const d = { ArrowLeft: -1, ArrowRight: 1 }[e.key]; if (d && e.target === $('track')) { e.preventDefault(); e.stopPropagation(); scrub(t + d / (e.shiftKey ? 2 : 30)); } };
for (const id of ['in', 'out']) {
  const set = s => { if (id === 'in') take.from = clamp(s, 0, take.to - .2); else take.to = clamp(s, take.from + .2, take.length); placeTrims(); scrub(id === 'in' ? take.from : take.to); };
  $(id).onpointerdown = e => { e.stopPropagation(); $(id).setPointerCapture(e.pointerId); };
  $(id).onpointermove = e => { if ($(id).hasPointerCapture(e.pointerId)) set(timeAt(e)); };
  $(id).onpointerup = keep;
  $(id).onkeydown = e => { const d = { ArrowLeft: -1, ArrowRight: 1 }[e.key]; if (d) { e.preventDefault(); e.stopPropagation(); set((id === 'in' ? take.from : take.to) + d / 30); keep(); } };
}

// ---------------------------------------------------------------- keys
const keysDown = new Map();
addEventListener('keydown', e => {
  if ($('save').open || e.altKey) return;
  if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'z') { e.preventDefault(); return back(); }
  if (e.metaKey || e.ctrlKey || e.repeat && e.key.length === 1) return;
  const el = document.activeElement, typing = el?.matches?.('select,input[type=range]'), key = e.key.toLowerCase();
  if (e.key === ' ' && !el?.matches?.('button,input,select')) { e.preventDefault(); if (rolling()) stop(); else $('play').click(); }
  else if (typing) return;
  else if (key === 'r') $('record').click();
  else if (key === 'l' && !$('layer').disabled) rollLayer();
  else if (key === 'b') { if (mode === 'armed') roll(); blinkAt = clock; }
  else if (key === 'm') $('mirror').click();
  else if (/^\d$/.test(key) && !keysDown.has(key)) keysDown.set(key, press(+key, moodButtons[+key]));
  else if (e.key === 'Escape') { if (rolling()) stop(); else if (mode === 'armed') { setMode('idle'); } else if (!$('sliders').hidden) showSliders(false); }
  else if (/^Arrow/.test(e.key)) {
    e.preventDefault(); if (mode === 'play') setMode('idle'); if (mode === 'armed') roll();
    const [i, d] = { ArrowLeft: [0, -1], ArrowRight: [0, 1], ArrowUp: [1, -1], ArrowDown: [1, 1] }[e.key], k = HEADS[i];
    hold(k, clamp((held[k] ? goal[k] : now[k]) + d * .1, -LIMIT[i], LIMIT[i]), .12);
  }
});
addEventListener('keyup', e => { keysDown.get(e.key)?.(); keysDown.delete(e.key); });

// ---------------------------------------------------------------- save
const BACKS = [['White', '#ffffff'], ['Grey', '#d4d2cf'], ['Black', '#121212'], ['Green screen', '#00b140']];
$('back').insertAdjacentHTML('beforeend', BACKS.map(([n, c], i) => `<input type="radio" name="back" id="back${i}" value="${c}" style="--c:${c}" aria-label="${n}" title="${n}"${i ? '' : ' checked'}>`).join(''));
const SIZES = { '3:4': [[1080, 1440], [720, 960]], '9:16': [[1080, 1920], [720, 1280]], '1:1': [[1080, 1080], [720, 720]], '16:9': [[1920, 1080], [1280, 720]] };
const size = () => $('size').value.split('x').map(Number), backColor = () => $('back').querySelector(':checked').value;
let ready = null, stopMaking = false, movieURL = '';
const buffer = new Float32Array(N);
function shoot(s, w, h) {                         // draws moment s into the 3D canvas at exactly w x h pixels
  for (let k = 0; k < N; k++) buffer[k] = take.at(s, k);
  face.pose(buffer); look.spots([]); look.background(backColor(), true); look.aim({ w, h, frame: { x: 0, y: 0, w, h }, zoom, ratio: 1 }); look.render();
}
function proof() {
  const [w, h] = size(), c = $('still'); c.width = w; c.height = h; c.hidden = false; $('movie').hidden = true; $('movie').pause();
  shoot(still, w, h); c.getContext('2d').drawImage(view, 0, 0);
  ready = null; $('make').hidden = false; $('make').textContent = 'Make the video'; $('note').textContent = '';
}
let still = 0;
$('openSave').onclick = () => {
  if (mode === 'play') setMode('idle');
  busy = true; view.style.visibility = 'hidden'; $('tip').style.opacity = 0;
  const f = $('frame').value; $('size').innerHTML = SIZES[f].map(([w, h]) => `<option value="${w}x${h}">${w} × ${h}</option>`).join('');
  still = t; if (t <= take.from + .01 || t >= take.to - .01) {    // open on the most expressive moment, not on a blank face
    let best = -1; for (let i = Math.ceil(take.from * RATE); i <= take.to * RATE; i += 6) { let s = 0; for (let k = 0; k < SHAPES; k++) s += Math.abs(take.data[i * N + k]); if (s > best) { best = s; still = i / RATE; } }
  }
  $('save').showModal(); proof();
};
$('closeSave').onclick = () => $('save').close();
$('save').onclose = () => { stopMaking = true; busy = false; view.style.visibility = ''; $('movie').pause(); shown.fill(9); layout(); };
for (const id of ['size', 'fps', 'back']) $(id).addEventListener('change', () => { if (!$('progress').hidden) return; proof(); });
$('cancel').onclick = () => stopMaking = true;
const stamp = () => { const d = new Date(), p = n => String(n).padStart(2, '0'); return `grimas-${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}-${p(d.getHours())}${p(d.getMinutes())}`; };
async function give(blob, name) { try { await deliver(blob, name); } catch { $('note').textContent = 'The file was not saved. Press the button to try again, or open the page in a browser of its own.'; } }
$('make').onclick = async () => {
  if (ready) return give(ready, stamp() + '.mp4');
  const [w, h] = size(), fps = +$('fps').value, codec = await pickCodec(w, h, fps);
  if (!codec) { $('note').textContent = 'This browser cannot write video files. Use a current Chrome, Edge or Safari, or save the motion as CSV below.'; return; }
  stopMaking = false; $('make').hidden = true; $('progress').hidden = false; $('note').textContent = '';
  const lock = on => { for (const e of $('ways').querySelectorAll('select,fieldset,.list button,.list input')) e.disabled = on; }; lock(true);
  const c = $('still').getContext('2d');
  try {
    let n = 0;
    const blob = await makeVideo({ canvas: view, from: take.from, to: take.to, fps, codec, cancelled: () => stopMaking,
      draw: s => { shoot(s, w, h); if (n++ % 4 === 0) c.drawImage(view, 0, 0); }, onProgress: p => $('bar').value = p });
    if (!blob) { if ($('save').open) proof(); return; }
    ready = blob; URL.revokeObjectURL(movieURL); movieURL = URL.createObjectURL(blob);
    $('movie').src = movieURL; $('movie').hidden = false; $('still').hidden = true; $('movie').play().catch(() => {});
    $('make').textContent = `Save the video (${(blob.size / 1048576).toFixed(1)} MB)`;
    $('note').textContent = codec.kind === 'avc' ? '' : 'This browser cannot write H.264, so the video is VP9. Some apps refuse that; Chrome, Edge and Safari on a Mac, PC or phone write H.264.';
  } catch (e) { console.error(e); $('note').textContent = 'The video could not be made. Try the smaller size.'; }
  finally { lock(false); $('progress').hidden = true; $('bar').value = 0; $('make').hidden = false; }
};
$('picture').onclick = () => { const [w, h] = size(); shoot(still, w, h); view.toBlob(b => give(b, stamp() + '.png'), 'image/png'); };
$('csv').onclick = () => give(toCSV(take, ch, +$('fps').value), stamp() + '.csv');
$('json').onclick = () => give(toJSON(take, face.channels), stamp() + '.json');
$('open').onchange = async e => {
  const f = e.target.files[0]; e.target.value = ''; if (!f) return;
  try { const next = fromJSON(await f.text(), ch, N, Take); remember(); $('save').close(); setTake(next); play(); }
  catch { $('note').textContent = 'That file is not a Grimas take.'; }
};

// ---------------------------------------------------------------- overlay: reflective dots, frame corners, the pull itself
const lm = face.landmarks, mid = (a, b) => a.map((v, i) => (v + b[i]) / 2);
const dots = [lm[19], lm[24], lm[21], lm[22], lm[17], lm[26], mid(lm[37], lm[38]), mid(lm[43], lm[44]), lm[31], lm[35], lm[48], lm[54], lm[51], lm[57], [0, -7.1], [4.9, -.9], [-4.9, -.9]].map(p => face.nearest(p));
let dotsShown = 0;
function overlay(dt) {
  const d = ratio(), g = marks; g.setTransform(d, 0, 0, d, 0, 0); g.clearRect(0, 0, W, H);
  const { x, y, w, h } = frame, L = 16; g.strokeStyle = '#a9a7a4'; g.lineWidth = 1.5; g.beginPath();
  for (const [cx, cy, sx, sy] of [[x, y, 1, 1], [x + w, y, -1, 1], [x, y + h, 1, -1], [x + w, y + h, -1, -1]]) { g.moveTo(cx + sx * L, cy); g.lineTo(cx, cy); g.lineTo(cx, cy + sy * L); }
  g.stroke();
  const want = mode === 'idle' || mode === 'armed' ? 1 : 0; dotsShown = clamp(dotsShown + Math.sign(want - dotsShown) * dt * 4, 0, 1);
  if (dotsShown) for (const i of dots) {
    const a = clamp((face.normal[i * 3 + 2] - .12) * 5, 0, 1) * dotsShown; if (!a) continue;
    const [px, py] = toScreen(face.position.subarray(i * 3, i * 3 + 3)); g.globalAlpha = a;
    g.fillStyle = 'rgba(27,26,25,.28)'; g.beginPath(); g.arc(px + .8, py + 1.4, 4.2, 0, 7); g.fill();
    g.fillStyle = '#fff'; g.beginPath(); g.arc(px, py, 3.5, 0, 7); g.fill();
  }
  g.globalAlpha = 1;
  for (const q of grabs.values()) if (q.pull) {
    const [px, py] = toScreen(face.at(face.position, q.hit));
    g.strokeStyle = g.fillStyle = '#d8350c'; g.lineWidth = 2; g.beginPath(); g.moveTo(px, py); g.lineTo(q.x, q.y); g.stroke();
    g.beginPath(); g.arc(px, py, 4.5, 0, 7); g.fill(); g.lineWidth = 1.5; g.beginPath(); g.arc(q.x, q.y, 8, 0, 7); g.stroke();
  }
  return want !== dotsShown;
}

// ---------------------------------------------------------------- every frame
let last = 0, clock = 0, laneClock = 0, text = '';
function tick(ms) {
  requestAnimationFrame(tick);
  const dt = Math.min(.1, (ms - last) / 1000 || 0); last = ms; clock += dt;
  if (busy) return;
  if (mode === 'play') { t += dt; if (t >= take.to) { if ($('loop').checked && !once) t = take.from; else { t = take.to; setMode('idle'); } } }
  if (mode === 'layer') t = Math.min(t + dt, take.to);
  if (mode === 'rec') recTime += dt;
  advance(dt, clock);
  if (mode === 'rec') { if (!recorder.write(recTime, now, moved)) stop(); else if (clock - laneClock > .08) { laneClock = clock; drawLanes(); } }
  if (mode === 'layer') { recorder.write(t, now, moved); if (clock - laneClock > .12) { laneClock = clock; drawLanes(); } if (t >= take.to) stop(); }

  let changed = false; for (let k = 0; k < N; k++) if (Math.abs(now[k] - shown[k]) > 1e-5) { changed = true; break; }
  if (changed) {
    face.pose(now); shown.set(now); dirty = true;
    if (!$('sliders').hidden) for (const [r, k] of inputs) { if (r !== document.activeElement || !held[k]) r.value = now[k]; r.style.setProperty('--v', ((+r.value - r.min) / (r.max - r.min) * 100).toFixed(1) + '%'); }
  }
  if (hoverXY && !grabs.size && (changed || dirty || hoverXY.fresh !== false)) {
    const h = pick(...hoverXY), label = h && partLabel(h.region); hoverXY.fresh = false; hover = label ? h : null;
    view.style.cursor = label ? 'grab' : 'move'; $('tip').textContent = label || (h ? 'Turn the head' : ''); dirty = true;
  }
  const tip = $('tip'), active = hover || hoverXY && tip.textContent; tip.style.opacity = active && hoverXY && !grabs.size ? 1 : 0;
  if (hoverXY) tip.style.transform = `translate(${Math.min(hoverXY[0] + 16, W - 190)}px,${hoverXY[1] + 18}px)`;
  if (dirty) {
    const s = [], both = $('mirror').checked, put = (h, a) => { const p = face.at(face.rest, h), r = face.regions[face.region[h.tri[0]]]; s.push([...p, a]); if (both && Math.abs(p[0]) > .6 && r !== 'eye' && s.length < 4) s.push([-p[0], p[1], p[2], a * .6]); };
    for (const g of grabs.values()) if (g.pull && s.length < 4) put(g.hit, .9);
    if (hover && !grabs.size) put(hover, .7);
    look.spots(s); dirty = false; look.render(); if (overlay(dt)) dirty = true;
  }
  const at = mode === 'rec' ? recTime : t; $('head').style.left = pct(at);
  const total = mode === 'rec' ? ` of ${time(MAX)}` : ` / ${time(take.to)}`, line = time(at) + total;
  if (line !== text) { text = line; $('clock').firstChild.textContent = time(at); $('clock').lastChild.textContent = total; $('track').setAttribute('aria-valuenow', at.toFixed(1)); $('track').setAttribute('aria-valuemax', span.toFixed(1)); $('track').setAttribute('aria-valuetext', time(at)); }
}

// ---------------------------------------------------------------- go
thumbnails();
try { const s = await Promise.race([store(s => s.get('take')), new Promise(r => setTimeout(r, 800))]); if (s?.n === N && s.data?.length >= 2 * N) { const k = new Take(N, s.data, s.name); k.from = s.from; k.to = s.to; take = k; } } catch { /* no saved take */ }
t = take.from; layout(); say(IDLE); document.body.classList.remove('loading'); requestAnimationFrame(tick);
if (!calm && take.name === 'Sample take') setTimeout(() => mode === 'idle' && !grabs.size && !held.includes(1) && play(true), 700);
self.grimas = { face, look, get take() { return take; }, get mode() { return mode; }, now };
