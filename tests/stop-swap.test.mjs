import test from 'node:test';
import assert from 'node:assert/strict';
import {plan} from '../app/planner.ts';
const origin={lat:59,lon:18};
const candidates=[1,2,3].map(id=>({...origin,id,lon:18+id*.001,minutes:20,category:'Museum'}));
const trip={origin,destination:origin,start:600,deadline:840,candidates,order:[3,1,2]};
test('replacement keeps the chosen order even with a closer stop',()=>{
  const result=plan(trip);
  assert.equal(result.feasible,true);
  assert.deepEqual(result.route.map(s=>s.id),trip.order);
});
test('reject a swap instead of skipping a later appointment',()=>{
  const result=plan({...trip,candidates:candidates.map(s=>s.id===2?{...s,notAfter:635}:s)});
  assert.equal(result.feasible,false);
  assert.deepEqual(result.conflicts.map(s=>s.id),[2]);
});
test('do not shorten a swapped route to make it appear feasible',()=>{
  const result=plan({...trip,deadline:650});
  assert.equal(result.feasible,false);
  assert.equal(result.route.length,3);
});
