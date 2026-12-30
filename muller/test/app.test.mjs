// Provar hela sidan i Chromium. Kräver Playwright.  node --test test/app.test.mjs
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { createRequire } from 'node:module';
const { chromium } = createRequire(import.meta.url)('playwright');
const root = new URL('..', import.meta.url), TYPES = { html: 'text/html', js: 'text/javascript', css: 'text/css', png: 'image/png', woff2: 'font/woff2', webmanifest: 'application/manifest+json' };
let srv, url, browser;
before(async () => {
  srv = createServer(async (q, r) => { const p = q.url.split(/[?#]/)[0].slice(1) || 'index.html'; try { r.setHeader('content-type', TYPES[p.split('.').pop()] || 'text/plain'); r.end(await readFile(new URL(p, root))); } catch { r.statusCode = 404; r.end(); } });
  await new Promise(r => srv.listen(0, r)); url = `http://localhost:${srv.address().port}/`; browser = await chromium.launch();
});
after(async () => { await browser.close(); srv.close(); });

async function open(opt = {}, init) {
  const c = await browser.newContext({ viewport: { width: 1440, height: 900 }, acceptDownloads: true, ...opt }), p = await c.newPage(); p.errors = []; p.on('pageerror', e => p.errors.push(e.message)); p.on('console', m => m.type() === 'error' && p.errors.push(m.text()));
  await p.addInitScript(() => { const f = AudioContext.prototype.createAnalyser; AudioContext.prototype.createAnalyser = function () { window.an = f.call(this); window.ac = this; return window.an; }; });
  if (init) await p.addInitScript(init);
  await p.goto(url + (opt.hash || '')); await p.waitForSelector('.pad'); return p;
}
const loud = p => p.evaluate(() => { const b = new Float32Array(8192); window.an?.getFloatTimeDomainData(b); return Math.sqrt(b.reduce((s, v) => s + v * v, 0) / b.length); });
const treble = p => p.evaluate(() => { const b = new Float32Array(4096); an.getFloatFrequencyData(b); let s = 0; for (let i = 90; i < 900; i++) s += 10 ** (b[i] / 10); return 10 * Math.log10(s); });
const steps = p => p.evaluate(() => JSON.parse(localStorage.getItem('muller.nu')).steps.map(s => s.on ? s.n : '.').join(' '));
const state = p => p.evaluate(() => JSON.parse(localStorage.getItem('muller.nu')));
const at = async (p, sel) => { const b = await p.locator(sel).boundingBox(); return [b.x + b.width / 2, b.y + b.height / 2]; };
const wait = (p, ms) => p.waitForTimeout(ms);
const PAD = i => `.pad:nth-child(${i})`;

test('plattor: ton, ljusare uppåt, glid i sidled, tyst efteråt', { concurrency: true }, async () => {
  const p = await open(); let [x, y] = await at(p, PAD(9));
  await p.mouse.move(x, y); await p.mouse.down(); await wait(p, 600); assert.ok(await loud(p) > 0.03, 'ska låta');
  const dull = await treble(p); await p.mouse.move(x, y - 100, { steps: 5 }); await wait(p, 400); assert.ok(await treble(p) > dull + 6, 'ska bli ljusare');
  [x, y] = await at(p, PAD(11)); await p.mouse.move(x, y, { steps: 8 }); await wait(p, 300); assert.ok(await p.locator(PAD(11)).evaluate(e => e.classList.contains('held') && e.classList.contains('lit')));
  await p.mouse.up(); await wait(p, 900); assert.ok(await loud(p) < 0.001, 'ska tystna'); assert.equal(await p.locator('.held').count(), 0); assert.deepEqual(p.errors, []);
});

test('start, byte av sektion, flytt av grundton och stopp', async () => {
  const p = await open(); await p.click('#play'); await wait(p, 700); assert.ok(await loud(p) > 0.03);
  await p.click('#tabs [data-s=reese]'); assert.equal(await p.textContent('#name'), 'Detroit'); assert.equal(await p.evaluate(() => getComputedStyle(document.documentElement).getPropertyValue('--c').trim()), '#f26a48');
  await p.click(PAD(12)); assert.ok(await p.locator(PAD(12)).evaluate(e => e.classList.contains('target'))); await wait(p, 2100);
  await p.click('#play'); await wait(p, 900); assert.ok(await loud(p) < 0.002); assert.deepEqual(p.errors, []);
});

test('inspelning skriver i mönstret, ångra tar tillbaka det', async () => {
  const p = await open(), was = await steps(p); await p.click('#views [data-v=monster]'); await p.click('text=Töm'); assert.match(await steps(p), /^[. ]+$/);
  await p.click('#rec'); await wait(p, 500); for (const k of ['a', 'd', 'g']) { await p.keyboard.down(k); await wait(p, 100); await p.keyboard.up(k); await wait(p, 260); }
  await p.click('#rec'); const got = (await steps(p)).split(' ').filter(s => s !== '.'); assert.ok(got.includes('0') && got.includes('3') && got.includes('7'), got.join());
  await p.click('#undo'); assert.match(await steps(p), /^[. ]+$/); await p.click('#undo'); assert.equal(await steps(p), was); await p.click('#redo'); assert.match(await steps(p), /^[. ]+$/); assert.deepEqual(p.errors, []);
});

test('steg: tryck av och på, dra till ny ton, eget mönster behålls vid byte', async () => {
  const p = await open(); await p.click('#views [data-v=monster]'); await p.click('text=Töm'); await p.locator('.lane').nth(2).click(); assert.equal((await steps(p)).split(' ')[2], '0');
  const [x, y] = await at(p, '.step:nth-child(3) .lane'); await p.mouse.move(x, y); await p.mouse.down(); await p.mouse.move(x, y - 37, { steps: 4 }); await p.mouse.up(); const v = (await steps(p)).split(' ')[2]; assert.equal(v, '7');
  await p.click('#next'); assert.equal((await steps(p)).split(' ')[2], '7'); assert.equal(await p.textContent('#name'), 'Honung'); assert.deepEqual(p.errors, []);
});

test('konen och rattarna ändrar ljudet', async () => {
  const p = await open(); const b = await p.locator('#cone').boundingBox(), a = await state(p); await p.mouse.move(b.x + b.width / 2 + 60, b.y + b.height / 2 - 60); await p.mouse.down(); await wait(p, 400); assert.ok(await loud(p) > 0.02, 'konen spelar en ton'); await p.mouse.up();
  const c = await state(p); assert.ok(c.p.cut > a.p.cut && c.p.res > a.p.res);
  const [x, y] = await at(p, '#macros .knob:nth-child(2) svg'); await p.mouse.move(x, y); await p.mouse.down(); await p.mouse.move(x, y - 95, { steps: 5 }); await p.mouse.up(); const d = await state(p); assert.ok(Math.abs(d.p.dist - a.p.dist - 0.5) < 0.03, `${d.p.dist}`);
  await p.locator('#macros .knob:nth-child(2) svg').dblclick(); assert.ok(Math.abs((await state(p)).p.dist - a.p.dist) < 1e-6); await p.keyboard.press('ArrowUp'); assert.ok((await state(p)).p.dist > a.p.dist);
  for (let i = 0; i < 12; i++) await p.click('#dice'); await wait(p, 200); assert.ok((await state(p)).p.sub === a.p.sub); await p.click('#reset'); assert.equal((await state(p)).p.cut, a.p.cut); assert.deepEqual(p.errors, []);
});

test('spara, ladda om, ta bort', async () => {
  const p = await open(); await p.click('#dice'); await p.click('#save'); await p.fill('#newname', '<b>Åsas & bas</b>'); await p.click('#ok'); await wait(p, 200); assert.equal(await p.textContent('#name'), '<b>Åsas & bas</b>'); const cut = (await state(p)).p.cut;
  await p.click('#tabs [data-s=sub]'); await p.reload(); await p.click('#tabs [data-s=mina]'); assert.equal(await p.textContent('#name'), '<b>Åsas & bas</b>'); assert.equal((await state(p)).p.cut, cut);
  await p.click('#del'); await p.click('#del'); assert.equal(await p.textContent('#name'), 'Sammet'); assert.deepEqual(p.errors, []);
});

test('länken bär med sig ljudet', async () => {
  const p = await open({ permissions: ['clipboard-read', 'clipboard-write'] }); await p.click('#tabs [data-s=syra]'); await p.click('#faster'); await p.click('#more summary'); await p.click('#link'); await wait(p, 200);
  const link = await p.evaluate(() => navigator.clipboard.readText()), a = await state(p), q = await open({ hash: link.slice(url.length) }), b = await state(q);
  assert.equal(b.name, 'Gul gubbe'); assert.equal(b.bpm, 123); for (const k in a.p) assert.ok(Math.abs(a.p[k] - b.p[k]) < 1e-3, k); assert.deepEqual(a.steps, b.steps); assert.deepEqual(q.errors, []);
  const r = await open({ hash: '#' + 'x'.repeat(60) }); assert.equal(await r.textContent('#name'), 'Sammet'); assert.deepEqual(r.errors, []);
});

test('WAV: fyra takter, 24 bitar, utan skarv', async () => {
  const p = await open(); await p.click('#more summary'); const [d] = await Promise.all([p.waitForEvent('download'), p.click('#wav')]); assert.equal(d.suggestedFilename(), 'muller-sammet-122bpm.wav');
  const f = await readFile(await d.path()), n = (f.length - 44) / 6, x = i => f.readIntLE(44 + i * 6, 3) / 8388608; assert.equal(f.toString('latin1', 0, 4), 'RIFF'); assert.equal(f.readUInt16LE(34), 24); assert.equal(n, Math.round(44100 * 240 / 122) * 4);
  let pk = 0, j = 0; for (let i = 1; i < n; i++) { pk = Math.max(pk, Math.abs(x(i))); j = Math.max(j, Math.abs(x(i) - x(i - 1))); } assert.ok(pk > 0.2 && pk < 1, `${pk}`); assert.ok(Math.abs(x(0) - x(n - 1)) <= j, 'skarven'); assert.deepEqual(p.errors, []);
});

test('MIDI: toner, inlärd ratt', async () => {
  const p = await open({}, () => { window.mi = { name: 'Testklaviatur' }; navigator.requestMIDIAccess = async () => ({ inputs: new Map([['1', window.mi]]) }); });
  await p.click('#more summary'); await p.click('#midi'); await wait(p, 300); const m = (...d) => p.evaluate(d => mi.onmidimessage({ data: d }), d);
  await m(0x90, 41, 110); await wait(p, 400); assert.ok(await loud(p) > 0.03); await m(0x80, 41, 0); await wait(p, 800); assert.ok(await loud(p) < 0.001);
  await p.click('#more summary'); await p.click('#learn'); await p.locator('#macros .knob:nth-child(5) svg').focus(); await p.keyboard.press('ArrowUp'); await m(0xb0, 21, 10); await m(0xb0, 21, 127); await wait(p, 500); await p.click('#undo'); assert.equal(await p.textContent('#macros .knob:nth-child(5) span'), '2 %'); await p.click('#redo'); assert.equal(await p.textContent('#macros .knob:nth-child(5) span'), '100 %'); assert.deepEqual(p.errors, []);
});

test('reservmotorn låter när AudioWorklet saknas', async () => {
  const p = await open({}, () => { Object.defineProperty(BaseAudioContext.prototype, 'audioWorklet', { get: () => undefined }); }); await p.click('#play'); await wait(p, 900); assert.ok(await loud(p) > 0.03); await p.click('#play');
});

test('alla ljud går att välja, inget sticker ut på någon skärm', async () => {
  const p = await open(); const names = new Set(); for (let i = 0; i < 37; i++) { names.add(await p.textContent('#name')); await p.click('#next'); } assert.equal(names.size, 37); assert.deepEqual(p.errors, []);
  for (const [w, h, fit] of [[1920, 1080, 1], [1440, 1000, 1], [1440, 900, 1], [1440, 790, 1], [1280, 750, 1], [1280, 700], [1180, 780, 1], [1024, 768], [768, 1024], [390, 844], [360, 640]]) {
    await p.setViewportSize({ width: w, height: h });
    for (const v of ['ton', 'filter', 'form', 'rorelse', 'monster']) for (const s of ['krom', 'penta']) {
      await p.selectOption('#scale', s); await p.click(`#views [data-v=${v}]`);
      const r = await p.evaluate(() => { const v = document.getElementById('view'), last = v.lastElementChild.getBoundingClientRect().bottom, k = document.getElementById('keys').getBoundingClientRect(), t = document.getElementById('tabs').getBoundingClientRect(), m = document.getElementById('macros').getBoundingClientRect(); return { x: document.documentElement.scrollWidth - innerWidth, under: last - k.top, over: document.getElementById('sounds').getBoundingClientRect().bottom - m.top }; });
      assert.ok(r.x <= 0, `${w}x${h} ${v}: ${r.x} px åt sidan`); if (fit) { assert.ok(r.under <= 0, `${w}x${h} ${v}: ${r.under.toFixed()} px under plattorna`); assert.ok(r.over <= 0, `${w}x${h} ${v}: ${r.over.toFixed()} px över`); }
    }
  }
});
