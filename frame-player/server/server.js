#!/usr/bin/env node
// Frame Player – liten server utan beroenden.
// Laddar upp, lagrar och serverar videor till Samsung Frame-appen.
//
//   node server.js            (port 8080)
//   PORT=9000 node server.js
//
// Kräver Node 18+. Om ffmpeg finns installerat konverteras .mov/.avi/.mkv
// (t.ex. ProRes/HAP från TouchDesigner) automatiskt till H.264 MP4.

'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const os = require('os');
const { spawn, spawnSync } = require('child_process');

const PORT = Number(process.env.PORT) || 8080;
const ROOT = __dirname;
const DATA_DIR = process.env.DATA_DIR || path.join(ROOT, 'data');
const VIDEO_DIR = path.join(DATA_DIR, 'videos');
const STATE_FILE = path.join(DATA_DIR, 'playlist.json');
const PUBLIC_DIR = path.join(ROOT, 'public');
const PLAYER_DIR = path.join(ROOT, '..', 'tv');

fs.mkdirSync(VIDEO_DIR, { recursive: true });

const HAS_FFMPEG = spawnSync('ffmpeg', ['-version']).status === 0;
const PLAYABLE = new Set(['.mp4', '.m4v', '.webm']);
const CONVERTIBLE = new Set(['.mov', '.avi', '.mkv', '.mxf']);

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.webmanifest': 'application/manifest+json; charset=utf-8',
  '.png': 'image/png',
  '.svg': 'image/svg+xml',
  '.mp4': 'video/mp4',
  '.m4v': 'video/mp4',
  '.webm': 'video/webm',
  '.mov': 'video/quicktime',
};

// ---------- state ----------

const DEFAULT_SETTINGS = { crossfade: 1.5, shuffle: false, fit: 'contain', showTitle: false, sound: true };

function loadState() {
  let state = { version: 1, settings: { ...DEFAULT_SETTINGS }, items: [] };
  try {
    const raw = JSON.parse(fs.readFileSync(STATE_FILE, 'utf8'));
    state = { ...state, ...raw, settings: { ...DEFAULT_SETTINGS, ...(raw.settings || {}) } };
  } catch (_) { /* first run */ }
  // Sync with files on disk: drop missing, add unknown.
  const files = fs.readdirSync(VIDEO_DIR).filter((f) => PLAYABLE.has(path.extname(f).toLowerCase()));
  state.items = state.items.filter((it) => it.status === 'converting' || files.includes(it.file));
  for (const f of files) {
    if (!state.items.some((it) => it.file === f)) {
      state.items.push(newItem(f));
    }
  }
  return state;
}

function newItem(file, extra = {}) {
  return {
    id: Math.random().toString(36).slice(2, 10),
    file,
    title: path.basename(file, path.extname(file)).replace(/[_-]+/g, ' '),
    enabled: true,
    status: 'ready',
    added: new Date().toISOString(),
    ...extra,
  };
}

let state = loadState();

// ---------- live-kanal (Server-Sent Events) ----------
// TV:n och mobilen håller en öppen anslutning till /api/events och får
// ändringar och fjärrkontrollskommandon direkt.
const sseClients = new Set();
let nowPlaying = { currentId: null, paused: false, index: -1, total: 0, at: null };

function broadcast(event, data) {
  const msg = `event: ${event}\ndata: ${JSON.stringify(data)}\n\n`;
  for (const res of sseClients) res.write(msg);
}

setInterval(() => { for (const res of sseClients) res.write(': ping\n\n'); }, 20000).unref();

function save() {
  state.version += 1;
  const tmp = STATE_FILE + '.tmp';
  fs.writeFileSync(tmp, JSON.stringify(state, null, 2));
  fs.renameSync(tmp, STATE_FILE);
  broadcast('playlist', { version: state.version });
}
save();

function publicItem(it) {
  let size = 0;
  try { size = fs.statSync(path.join(VIDEO_DIR, it.file)).size; } catch (_) { /* converting */ }
  return { ...it, size, url: '/videos/' + encodeURIComponent(it.file) };
}

// ---------- helpers ----------

function safeName(name) {
  const ext = path.extname(name).toLowerCase();
  const base = path.basename(name, path.extname(name))
    .normalize('NFKD').replace(/[^\w\s.-]/g, '').trim().replace(/\s+/g, '_').slice(0, 80) || 'video';
  let candidate = base + ext;
  let n = 2;
  while (fs.existsSync(path.join(VIDEO_DIR, candidate))) candidate = `${base}_${n++}${ext}`;
  return candidate;
}

function json(res, code, body) {
  const data = JSON.stringify(body);
  res.writeHead(code, {
    'Content-Type': MIME['.json'],
    'Cache-Control': 'no-store',
    'Access-Control-Allow-Origin': '*',
  });
  res.end(data);
}

function readBody(req, limit = 1e6) {
  return new Promise((resolve, reject) => {
    let size = 0;
    const chunks = [];
    req.on('data', (c) => {
      size += c.length;
      if (size > limit) { reject(new Error('too large')); req.destroy(); return; }
      chunks.push(c);
    });
    req.on('end', () => {
      try { resolve(chunks.length ? JSON.parse(Buffer.concat(chunks).toString('utf8')) : {}); }
      catch (e) { reject(e); }
    });
    req.on('error', reject);
  });
}

function serveFile(req, res, file, { cache = 'no-cache' } = {}) {
  fs.stat(file, (err, st) => {
    if (err || !st.isFile()) { res.writeHead(404); res.end('Not found'); return; }
    const type = MIME[path.extname(file).toLowerCase()] || 'application/octet-stream';
    const headers = {
      'Content-Type': type,
      'Accept-Ranges': 'bytes',
      'Cache-Control': cache,
      'Access-Control-Allow-Origin': '*',
    };
    // Range-stöd: krävs för att TV:ns videospelare ska kunna söka/streama.
    const range = req.headers.range && /bytes=(\d*)-(\d*)/.exec(req.headers.range);
    if (range) {
      let start = range[1] ? parseInt(range[1], 10) : st.size - parseInt(range[2], 10);
      let end = range[1] && range[2] ? parseInt(range[2], 10) : st.size - 1;
      if (isNaN(start) || start < 0) start = 0;
      if (end >= st.size) end = st.size - 1;
      if (start > end) {
        res.writeHead(416, { 'Content-Range': `bytes */${st.size}` });
        res.end();
        return;
      }
      res.writeHead(206, { ...headers, 'Content-Range': `bytes ${start}-${end}/${st.size}`, 'Content-Length': end - start + 1 });
      if (req.method === 'HEAD') { res.end(); return; }
      fs.createReadStream(file, { start, end }).pipe(res);
    } else {
      res.writeHead(200, { ...headers, 'Content-Length': st.size });
      if (req.method === 'HEAD') { res.end(); return; }
      fs.createReadStream(file).pipe(res);
    }
  });
}

function staticFrom(dir, rel, req, res) {
  const target = path.normalize(path.join(dir, rel));
  if (target !== dir && !target.startsWith(dir + path.sep)) { res.writeHead(403); res.end(); return; }
  serveFile(req, res, target);
}

// ---------- ffmpeg conversion ----------

function convert(srcPath, item) {
  const outPath = path.join(VIDEO_DIR, item.file);
  const tmpOut = outPath + '.part.mp4';
  // 16:9-ram: skala in och fyll ut med svart om källan inte redan är 16:9.
  const vf = 'scale=w=1920:h=1080:force_original_aspect_ratio=decrease:force_divisible_by=2,' +
             'pad=1920:1080:(ow-iw)/2:(oh-ih)/2:color=black,format=yuv420p';
  const args = ['-y', '-i', srcPath, '-vf', vf, '-c:v', 'libx264', '-preset', 'medium', '-crf', '18',
    '-profile:v', 'high', '-level', '4.2', '-movflags', '+faststart', '-c:a', 'aac', '-b:a', '192k', tmpOut];
  console.log(`[convert] ${path.basename(srcPath)} -> ${item.file}`);
  const p = spawn('ffmpeg', args, { stdio: ['ignore', 'ignore', 'pipe'] });
  let tail = '';
  p.stderr.on('data', (d) => { tail = (tail + d.toString()).slice(-2000); });
  p.on('close', (code) => {
    fs.rm(srcPath, { force: true }, () => {});
    const it = state.items.find((x) => x.id === item.id);
    if (!it) { fs.rm(tmpOut, { force: true }, () => {}); return; }
    if (code === 0) {
      fs.renameSync(tmpOut, outPath);
      it.status = 'ready';
      console.log(`[convert] klar: ${item.file}`);
    } else {
      fs.rm(tmpOut, { force: true }, () => {});
      it.status = 'error';
      it.error = 'Konvertering misslyckades';
      console.error(`[convert] fel:\n${tail}`);
    }
    save();
  });
}

// ---------- routes ----------

async function handle(req, res) {
  const url = new URL(req.url, 'http://x');
  const p = decodeURIComponent(url.pathname);

  if (req.method === 'OPTIONS') {
    res.writeHead(204, {
      'Access-Control-Allow-Origin': '*',
      'Access-Control-Allow-Methods': 'GET,POST,PUT,PATCH,DELETE,OPTIONS',
      'Access-Control-Allow-Headers': 'Content-Type,X-Filename',
    });
    res.end();
    return;
  }

  // Spellista för TV:n: bara färdiga, aktiverade klipp.
  if (p === '/api/playlist' && req.method === 'GET') {
    return json(res, 200, {
      version: state.version,
      settings: state.settings,
      items: state.items.filter((it) => it.enabled && it.status === 'ready').map(publicItem),
    });
  }

  // Live-kanal: playlist-ändringar, fjärrkontrollskommandon och "spelas nu".
  if (p === '/api/events' && req.method === 'GET') {
    res.writeHead(200, {
      'Content-Type': 'text/event-stream; charset=utf-8',
      'Cache-Control': 'no-store',
      'Connection': 'keep-alive',
      'Access-Control-Allow-Origin': '*',
    });
    res.write('retry: 3000\n');
    res.write(`event: hello\ndata: ${JSON.stringify({ version: state.version, nowPlaying })}\n\n`);
    res.isTv = url.searchParams.get('role') === 'tv';
    sseClients.add(res);
    if (res.isTv) broadcast('tv', { connected: true });
    req.on('close', () => {
      sseClients.delete(res);
      if (res.isTv && ![...sseClients].some((r) => r.isTv)) broadcast('tv', { connected: false });
    });
    return;
  }

  // Fjärrkontroll från mobilen: { action: next | prev | toggle | play | pause | goto, id? }
  if (p === '/api/command' && req.method === 'POST') {
    const body = await readBody(req);
    const actions = ['next', 'prev', 'toggle', 'play', 'pause', 'goto'];
    if (!actions.includes(body.action)) return json(res, 400, { error: 'Okänt kommando' });
    if (body.action === 'goto' && !state.items.some((it) => it.id === body.id)) return json(res, 404, { error: 'Finns inte' });
    broadcast('command', { action: body.action, id: body.id || null });
    const tvs = [...sseClients].filter((r) => r.isTv).length;
    return json(res, 200, { ok: true, tvs });
  }

  // TV:n rapporterar vad som spelas.
  if (p === '/api/status' && req.method === 'POST') {
    const body = await readBody(req);
    nowPlaying = {
      currentId: typeof body.currentId === 'string' ? body.currentId : null,
      paused: !!body.paused,
      index: Number(body.index) || 0,
      total: Number(body.total) || 0,
      at: new Date().toISOString(),
    };
    broadcast('status', nowPlaying);
    return json(res, 200, { ok: true });
  }

  if (p === '/api/status' && req.method === 'GET') {
    return json(res, 200, { ...nowPlaying, tvConnected: [...sseClients].some((r) => r.isTv) });
  }

  if (p === '/api/items' && req.method === 'GET') {
    return json(res, 200, { version: state.version, settings: state.settings, ffmpeg: HAS_FFMPEG, items: state.items.map(publicItem) });
  }

  // Uppladdning: rå filkropp, filnamn i X-Filename (enkelt och strömmande, inga multipart-beroenden).
  if (p === '/api/upload' && req.method === 'PUT') {
    const original = decodeURIComponent(req.headers['x-filename'] || 'video.mp4');
    const ext = path.extname(original).toLowerCase();
    const needsConvert = CONVERTIBLE.has(ext);
    if (!PLAYABLE.has(ext) && !needsConvert) return json(res, 400, { error: `Filtypen ${ext || '?'} stöds inte. Använd MP4 (H.264).` });
    if (needsConvert && !HAS_FFMPEG) return json(res, 400, { error: `${ext}-filer kräver ffmpeg på servern. Exportera som MP4/H.264 från TouchDesigner, eller installera ffmpeg.` });

    const finalName = needsConvert ? safeName(path.basename(original, ext) + '.mp4') : safeName(original);
    const dest = needsConvert ? path.join(os.tmpdir(), `frame-${Date.now()}${ext}`) : path.join(VIDEO_DIR, finalName + '.part');
    const out = fs.createWriteStream(dest);
    req.pipe(out);
    out.on('error', () => json(res, 500, { error: 'Kunde inte spara filen' }));
    req.on('aborted', () => { out.destroy(); fs.rm(dest, { force: true }, () => {}); });
    out.on('finish', () => {
      const item = newItem(finalName, { title: path.basename(original, ext).replace(/[_-]+/g, ' ') });
      if (needsConvert) {
        item.status = 'converting';
        state.items.push(item);
        save();
        convert(dest, item);
      } else {
        fs.renameSync(dest, path.join(VIDEO_DIR, finalName));
        state.items.push(item);
        save();
      }
      json(res, 201, publicItem(item));
    });
    return;
  }

  const m = /^\/api\/items\/([\w]+)$/.exec(p);
  if (m) {
    const it = state.items.find((x) => x.id === m[1]);
    if (!it) return json(res, 404, { error: 'Finns inte' });
    if (req.method === 'PATCH') {
      const body = await readBody(req);
      if (typeof body.title === 'string') it.title = body.title.slice(0, 120);
      if (typeof body.enabled === 'boolean') it.enabled = body.enabled;
      save();
      return json(res, 200, publicItem(it));
    }
    if (req.method === 'DELETE') {
      state.items = state.items.filter((x) => x !== it);
      fs.rm(path.join(VIDEO_DIR, it.file), { force: true }, () => {});
      save();
      return json(res, 200, { ok: true });
    }
  }

  if (p === '/api/order' && req.method === 'POST') {
    const { ids } = await readBody(req);
    if (!Array.isArray(ids)) return json(res, 400, { error: 'ids saknas' });
    state.items.sort((a, b) => {
      const ia = ids.indexOf(a.id), ib = ids.indexOf(b.id);
      return (ia < 0 ? 1e9 : ia) - (ib < 0 ? 1e9 : ib);
    });
    save();
    return json(res, 200, { ok: true });
  }

  if (p === '/api/settings' && req.method === 'POST') {
    const body = await readBody(req);
    const s = state.settings;
    if (typeof body.crossfade === 'number') s.crossfade = Math.max(0, Math.min(10, body.crossfade));
    if (typeof body.shuffle === 'boolean') s.shuffle = body.shuffle;
    if (body.fit === 'contain' || body.fit === 'cover') s.fit = body.fit;
    if (typeof body.showTitle === 'boolean') s.showTitle = body.showTitle;
    if (typeof body.sound === 'boolean') s.sound = body.sound;
    save();
    return json(res, 200, s);
  }

  if (p.startsWith('/videos/') && (req.method === 'GET' || req.method === 'HEAD')) {
    return staticFrom(VIDEO_DIR, p.slice('/videos/'.length), req, res);
  }

  // Samma spelare som Tizen-appen – kan också öppnas i valfri webbläsare.
  if (p === '/player') { res.writeHead(302, { Location: '/player/' }); res.end(); return; }
  if (p.startsWith('/player/')) {
    return staticFrom(PLAYER_DIR, p.slice('/player/'.length) || 'index.html', req, res);
  }

  if (req.method === 'GET' || req.method === 'HEAD') {
    return staticFrom(PUBLIC_DIR, p === '/' ? 'index.html' : p.slice(1), req, res);
  }

  res.writeHead(405);
  res.end();
}

const server = http.createServer((req, res) => {
  handle(req, res).catch((e) => {
    console.error(e);
    if (!res.headersSent) json(res, 500, { error: String(e.message || e) });
  });
});
server.requestTimeout = 0; // stora uppladdningar får ta tid

server.listen(PORT, '0.0.0.0', () => {
  const ips = Object.values(os.networkInterfaces()).flat()
    .filter((i) => i && i.family === 'IPv4' && !i.internal).map((i) => i.address);
  console.log('\nFrame Player-server igång');
  console.log(`  På datorn:          http://localhost:${PORT}`);
  for (const ip of ips) console.log(`  Mobil och TV:       http://${ip}:${PORT}`);
  console.log(`  ffmpeg: ${HAS_FFMPEG ? 'ja – .mov/.avi/.mkv konverteras automatiskt' : 'nej – ladda upp MP4 (H.264)'}\n`);
});
