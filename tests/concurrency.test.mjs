import test from 'node:test';
import assert from 'node:assert/strict';
import { limiter } from '../app/concurrency.ts';
const sleep = ms => new Promise(r => setTimeout(r, ms));
test('limiter never runs more tasks at once than allowed and keeps order', async () => {
  const run = limiter(3); let active = 0, peak = 0; const started = [];
  const results = await Promise.all(Array.from({ length: 10 }, (_, i) => run(async () => { started.push(i); active++; peak = Math.max(peak, active); await sleep(5); active--; return i; })));
  assert.equal(peak, 3); assert.deepEqual(results, [...Array(10).keys()]); assert.deepEqual(started, [...Array(10).keys()]);
});
test('limiter spaces task starts and passes failures through', async () => {
  const run = limiter(1, 40); const starts = [];
  await Promise.allSettled([0, 1, 2].map(i => run(async () => { starts.push(Date.now()); if (i === 1) throw new Error('boom'); })));
  assert.equal(starts.length, 3); assert.ok(starts[1] - starts[0] >= 35 && starts[2] - starts[1] >= 35);
  await assert.rejects(run(async () => { throw new Error('x'); }), /x/);
});
