// Saves a take: MP4 video rendered frame by frame, a still picture, or the motion itself.
import { Muxer, ArrayBufferTarget } from './vendor/mp4-muxer.js';

const CODECS = [['avc', 'avc1.640033'], ['avc', 'avc1.64002a'], ['avc', 'avc1.640028'], ['avc', 'avc1.4d0028'], ['avc', 'avc1.42e028'], ['vp9', 'vp09.00.41.08']];

export async function pickCodec(width, height, fps) {
  if (!('VideoEncoder' in window)) return null;
  for (const [kind, codec] of CODECS) {
    const config = { codec, width, height, framerate: fps, bitrate: Math.round(width * height * fps * .22), latencyMode: 'quality', ...(kind === 'avc' ? { avc: { format: 'avc' } } : {}) };
    try { if ((await VideoEncoder.isConfigSupported(config)).supported) return { kind, config }; } catch { /* try the next one */ }
  }
  return null;
}

// draw(t) paints the face at time t on `canvas`. Every frame is drawn, however slow the computer is.
export async function makeVideo({ canvas, draw, from, to, fps, codec, onProgress, cancelled }) {
  const { kind, config } = codec, target = new ArrayBufferTarget();
  const mux = new Muxer({ target, fastStart: 'in-memory', video: { codec: kind, width: config.width, height: config.height, frameRate: fps } });
  let failed = null;
  const enc = new VideoEncoder({ output: (c, m) => mux.addVideoChunk(c, m), error: e => failed = e });
  enc.configure(config);
  const frames = Math.max(1, Math.round((to - from) * fps));
  try {
    for (let i = 0; i < frames; i++) {
      if (cancelled()) return null;
      if (failed) throw failed;
      draw(from + i / fps);
      const f = new VideoFrame(canvas, { timestamp: Math.round(i * 1e6 / fps), duration: Math.round(1e6 / fps) });
      enc.encode(f, { keyFrame: i % (fps * 2) === 0 }); f.close();
      onProgress((i + 1) / frames);
      do await new Promise(r => setTimeout(r)); while (enc.encodeQueueSize > 4 && !failed);
    }
    await enc.flush();
    if (failed) throw failed;
    mux.finalize();
  } finally { if (enc.state !== 'closed') enc.close(); }
  return new Blob([target.buffer], { type: 'video/mp4' });
}

// Same column layout as Apple's ARKit face data in Live Link Face, which Unreal and Blender add-ons read.
const ARKIT = `EyeBlinkLeft EyeLookDownLeft EyeLookInLeft EyeLookOutLeft EyeLookUpLeft EyeSquintLeft EyeWideLeft EyeBlinkRight EyeLookDownRight
EyeLookInRight EyeLookOutRight EyeLookUpRight EyeSquintRight EyeWideRight JawForward JawRight JawLeft JawOpen MouthClose MouthFunnel MouthPucker
MouthRight MouthLeft MouthSmileLeft MouthSmileRight MouthFrownLeft MouthFrownRight MouthDimpleLeft MouthDimpleRight MouthStretchLeft
MouthStretchRight MouthRollLower MouthRollUpper MouthShrugLower MouthShrugUpper MouthPressLeft MouthPressRight MouthLowerDownLeft
MouthLowerDownRight MouthUpperUpLeft MouthUpperUpRight BrowDownLeft BrowDownRight BrowInnerUp BrowOuterUpLeft BrowOuterUpRight CheekPuff
CheekSquintLeft CheekSquintRight NoseSneerLeft NoseSneerRight TongueOut HeadYaw HeadPitch HeadRoll LeftEyeYaw LeftEyePitch LeftEyeRoll
RightEyeYaw RightEyePitch RightEyeRoll`.split(/\s+/);

export function toCSV(take, ch, fps) {
  const find = c => ch[c[0].toLowerCase() + c.slice(1).replace(/Left$/, '_L').replace(/Right$/, '_R')], two = { BrowInnerUp: 'browInnerUp', CheekPuff: 'cheekPuff' };
  const cols = ARKIT.map(c => {
    if (two[c]) return t => (take.at(t, ch[two[c] + '_L']) + take.at(t, ch[two[c] + '_R'])) / 2;
    const k = ch[{ JawLeft: 'jawLeft', JawRight: 'jawRight', MouthLeft: 'mouthLeft', MouthRight: 'mouthRight' }[c]] ?? find(c);
    return k === undefined ? () => 0 : t => take.at(t, k);
  });
  const two0 = n => String(n).padStart(2, '0'), rows = [['Timecode', 'BlendShapeCount', ...ARKIT].join(',')];
  const n = Math.max(1, Math.round((take.to - take.from) * fps));
  for (let i = 0; i < n; i++) {
    const t = take.from + i / fps, s = i / fps | 0;
    rows.push([`00:${two0(s / 60 | 0)}:${two0(s % 60)}:${two0(i % fps)}.000`, 61, ...cols.map(f => f(t).toFixed(5))].join(','));
  }
  return new Blob([rows.join('\n') + '\n'], { type: 'text/csv' });
}

export function toJSON(take, channels) {
  const moving = channels.map((name, k) => ({ name, k })).filter(({ k }) => { for (let i = 0; i < take.n; i++) if (Math.abs(take.data[i * take.C + k]) > 1e-4) return true; });
  return new Blob([JSON.stringify({
    app: 'Grimas', rate: 60, samples: take.n, from: take.from, to: take.to,
    units: 'expressions 0 to 1, head in radians', channels: Object.fromEntries(moving.map(({ name, k }) =>
      [name, Array.from({ length: take.n }, (_, i) => Math.round(take.data[i * take.C + k] * 1e4) / 1e4)])),
  })], { type: 'application/json' });
}

export function fromJSON(text, ch, count, Take) {
  const o = JSON.parse(text), n = o.samples | 0;
  if (o.app !== 'Grimas' || o.rate !== 60 || n < 2 || n > 60 * 60 + 1) throw new Error('not a take');
  const data = new Float32Array(n * count);
  for (const [name, v] of Object.entries(o.channels || {})) if (ch[name] !== undefined && Array.isArray(v)) for (let i = 0; i < n; i++) data[i * count + ch[name]] = Math.max(-1.5, Math.min(1.5, +v[i] || 0));
  const t = new Take(count, data);
  t.from = Math.max(0, Math.min(t.length, +o.from || 0)); t.to = Math.max(t.from + .1, Math.min(t.length, +o.to || t.length));
  return t;
}

// Hands a file to the person: claude.ai's own save, the share sheet on phones, or a normal download.
let hosted; if (self.claude?.use) hosted = self.claude.use('downloads').catch(() => null);
export async function deliver(blob, filename) {
  const d = await hosted;
  if (d) { await d.save({ filename, data: blob }); return; }
  if (self.claude?.use) throw new Error('saving is not available here');
  const file = new File([blob], filename, { type: blob.type });
  if (matchMedia('(pointer:coarse)').matches && navigator.canShare?.({ files: [file] })) {
    try { await navigator.share({ files: [file] }); return; } catch (e) { if (e.name === 'AbortError') return; }
  }
  const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = filename; a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
}
