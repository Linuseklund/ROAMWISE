import test from 'node:test';
import assert from 'node:assert/strict';
import { DatabaseSync } from 'node:sqlite';
import { readFileSync, readdirSync } from 'node:fs';
const sqlite = new DatabaseSync(':memory:');
for (const file of readdirSync(new URL('../drizzle/', import.meta.url)).filter(f => f.endsWith('.sql')).sort()) sqlite.exec(readFileSync(new URL('../drizzle/' + file, import.meta.url), 'utf8'));
const db = { prepare(sql) { return { bind(...v) { return { first: async () => sqlite.prepare(sql).get(...v) || null, run: async () => sqlite.prepare(sql).run(...v) }; } }; } };
globalThis.__testCloudflareEnv = { DB: db };
const { allow, crossSite } = await import('../app/rate-limit.ts');
const request = ip => new Request('https://example.test/api/geo', { headers: { 'cf-connecting-ip': ip } });
const bucket = { name: 'test', limit: 3, windowSeconds: 60 };
test('each client gets its own budget per window and the key never holds the IP', async () => {
  const now = 1_800_000_000_000;
  const a = []; for (let i = 0; i < 4; i++) a.push(await allow(request('203.0.113.1'), bucket, now));
  assert.deepEqual(a, [true, true, true, false]);
  assert.equal(await allow(request('203.0.113.2'), bucket, now), true);
  assert.equal(await allow(request('203.0.113.1'), bucket, now + 60_000), true);
  assert.ok(!sqlite.prepare('SELECT key FROM rate_limits').all().some(r => r.key.includes('203.0.113')));
});
test('limiting fails open when the database is unavailable', async () => {
  globalThis.__testCloudflareEnv.DB = undefined;
  try { assert.equal(await allow(request('203.0.113.9'), { ...bucket, limit: 0 }), true); } finally { globalThis.__testCloudflareEnv.DB = db; }
});
test('cross-site browser calls are recognised; same-origin and non-browser calls are not', () => {
  const r = site => new Request('https://example.test/', { headers: site ? { 'sec-fetch-site': site } : {} });
  assert.equal(crossSite(r('cross-site')), true); assert.equal(crossSite(r('same-site')), true);
  assert.equal(crossSite(r('same-origin')), false); assert.equal(crossSite(r('none')), false); assert.equal(crossSite(r()), false);
});
