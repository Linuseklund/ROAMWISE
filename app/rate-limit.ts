import { env } from 'cloudflare:workers';

/**
 * Fixed-window request counter per client, stored in D1 (`rate_limits`).
 *
 * The key is a SHA-256 of the client IP, the bucket name and the window number,
 * so the table never holds an IP address. A request is allowed while the
 * client's count in the current window is at most `limit`. When D1 or the table
 * is unavailable the request is allowed: limiting protects upstream services and
 * storage, it must not take the app down.
 */
export type Bucket = { name: string; limit: number; windowSeconds: number };

export const buckets = {
  catalog: { name: 'catalog', limit: 300, windowSeconds: 600 },
  geo: { name: 'geo', limit: 120, windowSeconds: 600 },
  walking: { name: 'walking', limit: 120, windowSeconds: 600 },
  tripCreate: { name: 'trip-create', limit: 20, windowSeconds: 3600 },
} satisfies Record<string, Bucket>;

const hex = (bytes: ArrayBuffer) => Array.from(new Uint8Array(bytes)).map(b => b.toString(16).padStart(2, '0')).join('');

export function clientAddress(request: Request) {
  return request.headers.get('cf-connecting-ip') || request.headers.get('x-real-ip') || 'local';
}

export async function allow(request: Request, bucket: Bucket, now = Date.now()): Promise<boolean> {
  const db = env.DB as D1Like | undefined;
  if (!db) return true;
  const window = Math.floor(now / 1000 / bucket.windowSeconds);
  try {
    const key = hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(`${clientAddress(request)}|${bucket.name}|${window}`)));
    const row = await db.prepare('INSERT INTO rate_limits (key, expires_at, count) VALUES (?, ?, 1) ON CONFLICT(key) DO UPDATE SET count = count + 1 RETURNING count')
      .bind(key, (window + 1) * bucket.windowSeconds * 1000).first();
    // Old windows are useless; drop them now and then instead of on every request.
    if (Math.random() < 0.01) await db.prepare('DELETE FROM rate_limits WHERE expires_at < ?').bind(now).run();
    return Number(row?.count ?? 0) <= bucket.limit;
  } catch (error) {
    console.error('Rate limit unavailable', error instanceof Error ? error.message : 'unknown');
    return true;
  }
}

export function tooMany(bucket: Bucket) {
  return Response.json({ error: 'För många förfrågningar just nu. Vänta en stund och försök igen. Dina val är kvar.' }, { status: 429, headers: { 'Cache-Control': 'no-store', 'Retry-After': String(bucket.windowSeconds) } });
}

/**
 * Browsers send `Sec-Fetch-Site`. Refuse calls that another website's page makes
 * through a visitor's browser. Non-browser clients can omit the header, so this
 * only stops cross-site use; the per-client limit above covers scripts.
 */
export function crossSite(request: Request) {
  const site = request.headers.get('sec-fetch-site');
  return site === 'cross-site' || site === 'same-site';
}

export function forbidden() {
  return Response.json({ error: 'Ogiltigt ursprung.' }, { status: 403, headers: { 'Cache-Control': 'no-store' } });
}

type D1Like = { prepare(sql: string): { bind(...values: unknown[]): { first(): Promise<Record<string, unknown> | null>; run(): Promise<unknown> } } };
