#!/usr/bin/env node
// Face Capture-brygga: serverar index.html och vidarebefordrar ansiktsdata
// från webbläsaren (WebSocket, JSON) till TouchDesigner (OSC över UDP).
// Inga beroenden – kräver bara Node.js 18+.
//
//   node server.mjs [--port 8787] [--osc-host 127.0.0.1] [--osc-port 7000]

import http from "node:http";
import dgram from "node:dgram";
import crypto from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const args = Object.fromEntries(
  process.argv.slice(2).reduce((acc, a, i, all) => {
    if (a.startsWith("--")) acc.push([a.slice(2), all[i + 1]]);
    return acc;
  }, [])
);
const PORT = Number(args.port || 8787);
const OSC_HOST = args["osc-host"] || "127.0.0.1";
const OSC_PORT = Number(args["osc-port"] || 7000);
const DIR = path.dirname(fileURLToPath(import.meta.url));

// ---------- OSC-kodning ----------
function oscString(s) {
  const b = Buffer.from(s + "\0", "utf8");
  const pad = (4 - (b.length % 4)) % 4;
  return Buffer.concat([b, Buffer.alloc(pad)]);
}
function oscMessage(address, value) {
  const f = Buffer.alloc(4);
  f.writeFloatBE(value, 0);
  return Buffer.concat([oscString(address), oscString(",f"), f]);
}
function oscBundle(messages) {
  const parts = [oscString("#bundle"), Buffer.from([0, 0, 0, 0, 0, 0, 0, 1])]; // tidstagg: omedelbart
  for (const m of messages) {
    const size = Buffer.alloc(4);
    size.writeInt32BE(m.length, 0);
    parts.push(size, m);
  }
  return Buffer.concat(parts);
}

const udp = dgram.createSocket("udp4");
function sendFrame(ch) {
  const msgs = [];
  for (const [k, v] of Object.entries(ch)) {
    if (typeof v === "number" && Number.isFinite(v)) msgs.push(oscMessage("/" + k, v));
  }
  if (msgs.length) udp.send(oscBundle(msgs), OSC_PORT, OSC_HOST);
}

// ---------- HTTP ----------
const server = http.createServer((req, res) => {
  const url = req.url.split("?")[0];
  if (url === "/" || url === "/index.html") {
    res.writeHead(200, { "content-type": "text/html; charset=utf-8" });
    fs.createReadStream(path.join(DIR, "index.html")).pipe(res);
  } else {
    res.writeHead(404).end("Not found");
  }
});

// ---------- Minimal WebSocket-server (RFC 6455, textramar) ----------
server.on("upgrade", (req, socket) => {
  const key = req.headers["sec-websocket-key"];
  if (!key || req.headers.upgrade?.toLowerCase() !== "websocket") return socket.destroy();
  const accept = crypto.createHash("sha1")
    .update(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").digest("base64");
  socket.write(
    "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n" +
    `Sec-WebSocket-Accept: ${accept}\r\n\r\n`
  );
  socket.setNoDelay(true);
  const who = socket.remoteAddress;
  console.log(`[ws] ansluten: ${who}`);

  let buf = Buffer.alloc(0);
  let frames = 0, lastLog = Date.now();
  const fragments = [];

  const send = (opcode, payload = Buffer.alloc(0)) => {
    const len = payload.length;
    const head = len < 126 ? Buffer.from([0x80 | opcode, len])
      : len < 65536 ? Buffer.from([0x80 | opcode, 126, len >> 8, len & 255])
      : (() => { const h = Buffer.alloc(10); h[0] = 0x80 | opcode; h[1] = 127; h.writeBigUInt64BE(BigInt(len), 2); return h; })();
    socket.write(Buffer.concat([head, payload]));
  };

  const handleText = (text) => {
    let msg;
    try { msg = JSON.parse(text); } catch { return; }
    if (msg.type === "hello") {
      console.log(`[ws] ${msg.channels?.length ?? 0} kanaler → OSC ${OSC_HOST}:${OSC_PORT}`);
    } else if (msg.type === "frame" && msg.ch) {
      sendFrame(msg.ch);
      frames++;
      const now = Date.now();
      if (now - lastLog > 5000) {
        console.log(`[osc] ${(frames * 1000 / (now - lastLog)).toFixed(1)} bildrutor/s till TouchDesigner`);
        frames = 0; lastLog = now;
      }
    }
  };

  socket.on("data", (chunk) => {
    buf = Buffer.concat([buf, chunk]);
    while (buf.length >= 2) {
      const fin = buf[0] & 0x80, opcode = buf[0] & 0x0f;
      const masked = buf[1] & 0x80;
      let len = buf[1] & 0x7f, off = 2;
      if (len === 126) { if (buf.length < 4) return; len = buf.readUInt16BE(2); off = 4; }
      else if (len === 127) { if (buf.length < 10) return; len = Number(buf.readBigUInt64BE(2)); off = 10; }
      const maskOff = off; if (masked) off += 4;
      if (buf.length < off + len) return;
      const payload = Buffer.from(buf.subarray(off, off + len));
      if (masked) for (let i = 0; i < len; i++) payload[i] ^= buf[maskOff + (i & 3)];
      buf = buf.subarray(off + len);

      if (opcode === 0x8) { send(0x8); socket.end(); return; }
      if (opcode === 0x9) { send(0xA, payload); continue; }
      if (opcode === 0x1 || opcode === 0x0) {
        fragments.push(payload);
        if (fin) { handleText(Buffer.concat(fragments).toString("utf8")); fragments.length = 0; }
      }
    }
  });
  socket.on("close", () => console.log(`[ws] frånkopplad: ${who}`));
  socket.on("error", () => {});
});

server.listen(PORT, () => {
  console.log(`Face Capture körs på  http://localhost:${PORT}`);
  console.log(`OSC skickas till      ${OSC_HOST}:${OSC_PORT}  (OSC In CHOP i TouchDesigner)`);
});
