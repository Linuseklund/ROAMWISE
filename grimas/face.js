// The ICT face: loads face.json, mixes expressions, bends the neck, finds what the pointer hits.

export const HEAD = ['headYaw', 'headPitch', 'headRoll'];
const PIVOT = [0, -7, -1];                       // where the neck bends, in cm
const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
const smooth = t => (t = clamp(t, 0, 1), t * t * (3 - 2 * t));

export async function loadFace(url, onBytes) {
  const res = await fetch(url);
  if (!res.ok) throw new Error(`The face model did not load (${res.status})`);
  const parts = []; let got = 0;
  if (res.body?.getReader) {
    const r = res.body.getReader();
    for (;;) {
      const { done, value } = await r.read();
      if (done) break;
      parts.push(value); got += value.length; onBytes?.(got);
    }
  } else parts.push(new Uint8Array(await res.arrayBuffer()));
  const text = atob(JSON.parse(await new Blob(parts).text()).data), bytes = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) bytes[i] = text.charCodeAt(i);
  return new Face(bytes.buffer);
}

export class Face {
  constructor(buf) {
    const n = new DataView(buf).getUint32(0, true);
    const h = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, 4, n)));
    const at = o => 4 + n + o, V = this.count = h.verts;
    const q = new Uint16Array(buf, at(h.position), V * 3);
    this.rest = new Float32Array(V * 3);
    for (let i = 0; i < V * 3; i++) this.rest[i] = h.origin[i % 3] + q[i] / 65535 * h.span;
    this.ao0 = new Uint8Array(buf, at(h.ao), V);
    this.ao1 = new Uint8Array(buf, at(h.aoOpen), V);
    this.region = new Uint8Array(buf, at(h.region), V);
    this.regions = h.regions;
    this.landmarks = h.landmarks;
    this.groups = h.groups.map(g => new Uint16Array(buf, at(g.at), g.count));
    this.index = new Uint16Array(h.groups.reduce((s, g) => s + g.count, 0));
    let o = 0; for (const g of this.groups) { this.index.set(g, o); o += g.length; }
    this.shapes = h.shapes.map(s => ({
      name: s.name, q: s.q,
      index: new Uint16Array(buf, at(s.index), s.count),
      delta: new Int16Array(buf, at(s.delta), s.count * 3),
    }));
    this.channels = [...this.shapes.map(s => s.name), ...HEAD];
    this.ch = Object.fromEntries(this.channels.map((c, i) => [c, i]));

    // How much each vertex follows the head: 0 at the base of the neck, 1 from the jaw up.
    this.follow = new Float32Array(V);
    for (let i = 0; i < V; i++) {
      const u = this.rest[i * 3 + 1] + 0.42 * this.rest[i * 3 + 2];
      this.follow[i] = i < 11248 ? smooth((u + 17.5) / 8.5) : 1;
    }
    this.mixed = new Float32Array(V * 3);
    this.position = new Float32Array(V * 3);
    this.normal = new Float32Array(V * 3);
    this.ao = new Float32Array(V);
    this.turn = new Float32Array(9);
    this.pose(new Float32Array(this.channels.length));
  }

  // w holds one value per channel: 0..1 for expressions, radians for the head.
  pose(w) {
    const { mixed, position: P, rest, shapes, follow, count: V, ch } = this;
    mixed.set(rest);
    for (let k = 0; k < shapes.length; k++) {
      if (Math.abs(w[k]) < 1e-4) continue;
      const { index, delta, q } = shapes[k], f = w[k] * q;
      for (let i = 0, j = 0; i < index.length; i++, j += 3) {
        const v = index[i] * 3;
        mixed[v] += delta[j] * f; mixed[v + 1] += delta[j + 1] * f; mixed[v + 2] += delta[j + 2] * f;
      }
    }
    const a = w[ch.headYaw], b = w[ch.headPitch], c = w[ch.headRoll];
    const full = rotation(a, b, c, this.turn), part = new Float32Array(9);
    if (Math.abs(a) + Math.abs(b) + Math.abs(c) < 1e-5) P.set(mixed);
    else for (let i = 0, v = 0; i < V; i++, v += 3) {
      const t = follow[i], m = t >= 1 ? full : rotation(a * t, b * t, c * t, part);
      const x = mixed[v] - PIVOT[0], y = mixed[v + 1] - PIVOT[1], z = mixed[v + 2] - PIVOT[2];
      P[v] = m[0] * x + m[1] * y + m[2] * z + PIVOT[0];
      P[v + 1] = m[3] * x + m[4] * y + m[5] * z + PIVOT[1];
      P[v + 2] = m[6] * x + m[7] * y + m[8] * z + PIVOT[2];
    }
    // The inside of the mouth gets lighter as the lips part.
    const get = n => w[ch[n]] || 0;
    const open = clamp(Math.max((get('jawOpen') - get('mouthClose')) * 2.2, get('mouthUpperUp_L'), get('mouthUpperUp_R'),
      get('mouthLowerDown_L'), get('mouthLowerDown_R'), get('mouthFunnel') * .6), 0, 1);
    for (let i = 0; i < V; i++) this.ao[i] = (this.ao0[i] + (this.ao1[i] - this.ao0[i]) * open) / 255;
    this.normals();
  }

  normals() {
    const { position: P, normal: N, index: I } = this;
    N.fill(0);
    for (let i = 0; i < I.length; i += 3) {
      const a = I[i] * 3, b = I[i + 1] * 3, c = I[i + 2] * 3;
      const ux = P[b] - P[a], uy = P[b + 1] - P[a + 1], uz = P[b + 2] - P[a + 2];
      const vx = P[c] - P[a], vy = P[c + 1] - P[a + 1], vz = P[c + 2] - P[a + 2];
      const x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
      N[a] += x; N[a + 1] += y; N[a + 2] += z;
      N[b] += x; N[b + 1] += y; N[b + 2] += z;
      N[c] += x; N[c + 1] += y; N[c + 2] += z;
    }
    for (let i = 0; i < N.length; i += 3) {
      const l = 1 / (Math.hypot(N[i], N[i + 1], N[i + 2]) || 1);
      N[i] *= l; N[i + 1] *= l; N[i + 2] *= l;
    }
  }

  // Nearest front-facing hit: { tri: [a,b,c], bary: [..], point, region } or null.
  hit(o, d) {
    const { position: P, index: I } = this;
    let best = 1e9, at = -1, bu = 0, bv = 0;
    for (let i = 0; i < I.length; i += 3) {
      const a = I[i] * 3, b = I[i + 1] * 3, c = I[i + 2] * 3;
      const e1x = P[b] - P[a], e1y = P[b + 1] - P[a + 1], e1z = P[b + 2] - P[a + 2];
      const e2x = P[c] - P[a], e2y = P[c + 1] - P[a + 1], e2z = P[c + 2] - P[a + 2];
      const px = d.y * e2z - d.z * e2y, py = d.z * e2x - d.x * e2z, pz = d.x * e2y - d.y * e2x;
      const det = e1x * px + e1y * py + e1z * pz;
      if (det < 1e-9) continue;
      const tx = o.x - P[a], ty = o.y - P[a + 1], tz = o.z - P[a + 2];
      const u = tx * px + ty * py + tz * pz; if (u < 0 || u > det) continue;
      const qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x;
      const v = d.x * qx + d.y * qy + d.z * qz; if (v < 0 || u + v > det) continue;
      const t = (e2x * qx + e2y * qy + e2z * qz) / det;
      if (t > 0 && t < best) { best = t; at = i; bu = u / det; bv = v / det; }
    }
    if (at < 0) return null;
    const tri = [I[at], I[at + 1], I[at + 2]], bary = [1 - bu - bv, bu, bv];
    const top = bary.indexOf(Math.max(...bary));
    return { tri, bary, region: this.regions[this.region[tri[top]]] };
  }

  at(array, h) {
    const r = [0, 0, 0];
    for (let k = 0; k < 3; k++) for (let c = 0; c < 3; c++) r[c] += array[h.tri[k] * 3 + c] * h.bary[k];
    return r;
  }

  // How far, and which way, expression k moves the grabbed point, with the head as it is turned now.
  pull(k, h) {
    const s = this.shapes[k], r = [0, 0, 0];
    for (let n = 0; n < 3; n++) {
      const i = find(s.index, h.tri[n]); if (i < 0) continue;
      for (let c = 0; c < 3; c++) r[c] += s.delta[i * 3 + c] * s.q * h.bary[n];
    }
    const m = this.turn;
    return [0, 3, 6].map(o => m[o] * r[0] + m[o + 1] * r[1] + m[o + 2] * r[2]);
  }

  nearest(p, limit = 11248) {
    let best = 1e9, at = 0;
    for (let i = 0; i < limit; i++) {
      const d = (this.rest[i * 3] - p[0]) ** 2 + (this.rest[i * 3 + 1] - p[1]) ** 2 + (p[2] === undefined ? -.05 * this.rest[i * 3 + 2] : (this.rest[i * 3 + 2] - p[2]) ** 2);
      if (d < best) { best = d; at = i; }
    }
    return at;
  }
}

function find(a, v) {
  let lo = 0, hi = a.length - 1;
  while (lo <= hi) { const m = lo + hi >> 1; if (a[m] === v) return m; if (a[m] < v) lo = m + 1; else hi = m - 1; }
  return -1;
}

// Turn (left is positive), then nod (down is positive), then tilt.
function rotation(y, p, r, m) {
  const cy = Math.cos(y), sy = Math.sin(y), cp = Math.cos(p), sp = Math.sin(p), cr = Math.cos(r), sr = Math.sin(r);
  m[0] = cy * cr + sy * sp * sr; m[1] = -cy * sr + sy * sp * cr; m[2] = sy * cp;
  m[3] = cp * sr; m[4] = cp * cr; m[5] = -sp;
  m[6] = -sy * cr + cy * sp * sr; m[7] = sy * sr + cy * sp * cr; m[8] = cy * cp;
  return m;
}
