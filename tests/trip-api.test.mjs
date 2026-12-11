import './register-ts.mjs';
import test from 'node:test';
import assert from 'node:assert/strict';
import {DatabaseSync} from 'node:sqlite';
import {readFileSync} from 'node:fs';
import {readdirSync} from 'node:fs';
const sqlite=new DatabaseSync(':memory:');for(const file of readdirSync(new URL('../drizzle/',import.meta.url)).filter(f=>f.endsWith('.sql')).sort())sqlite.exec(readFileSync(new URL('../drizzle/'+file,import.meta.url),'utf8'));
const db={prepare(sql){return {bind(...values){return {first:async()=>sqlite.prepare(sql).get(...values)||null,run:async()=>({meta:{changes:Number(sqlite.prepare(sql).run(...values).changes)}})};}};}};
globalThis.__testCloudflareEnv={DB:db};
const {default:worker}=await import('../dist/server/index.js');
const env={ASSETS:{fetch:async()=>new Response('Missing',{status:404})}};
const run=(method='GET',cookie='',body,origin='https://example.test')=>worker.fetch(new Request('https://example.test/api/trip',{method,headers:{cookie,origin,'Content-Type':'application/json'},body:body?JSON.stringify(body):undefined}),env,{waitUntil(){}});
const state={version:1,city:'New York',routeSource:[{id:'a'}],chosenPlaces:[],completed:[{id:'done'}],clockAnchor:1000};
test('private trip saves, restores progress and refuses cross-visitor access and stale writes',async()=>{
 const r=await run();assert.equal(r.status,200);const cookie=r.headers.get('set-cookie').split(';')[0];assert.match(r.headers.get('set-cookie'),/HttpOnly/);assert.match(r.headers.get('set-cookie'),/Secure/);
 assert.equal((await r.json()).state,null);
 const saved=await run('PUT',cookie,{state,revision:0});assert.equal(saved.status,200);assert.equal((await saved.json()).revision,1);
 const restored=await run('GET',cookie);assert.deepEqual((await restored.json()).state,state);
 const stranger=await run();assert.equal((await stranger.json()).state,null);
 assert.equal((await run('PUT',cookie,{state,revision:0})).status,409);
 assert.equal((await run('PUT',cookie,{state,revision:1},'https://other.test')).status,403);
 assert.equal((await run('PUT','',{state,revision:1})).status,401);
 assert.equal((await run('PUT',cookie,{state:{...state,completed:[{id:'done'},{id:'second'}]},revision:1})).status,200);
 assert.equal((await (await run('GET',cookie)).json()).state.completed.length,2);
});

test('oversized trips are refused and new trips are limited per client',async()=>{
 const fresh=async()=>(await run()).headers.get('set-cookie').split(';')[0];
 const big={...state,routeSource:[{id:'x',note:'a'.repeat(210000)}]};
 assert.equal((await run('PUT',await fresh(),{state:big,revision:0})).status,413);
 sqlite.exec('DELETE FROM rate_limits');
 const statuses=[];for(let i=0;i<21;i++)statuses.push((await run('PUT',await fresh(),{state,revision:0})).status);
 assert.deepEqual(statuses.slice(0,20),Array(20).fill(200));assert.equal(statuses[20],429);
 sqlite.exec('DELETE FROM rate_limits');
});
test('trips untouched for 180 days can be expired by the sweep',async()=>{
 const before=sqlite.prepare('SELECT count(*) AS n FROM trips').get().n;
 sqlite.prepare("INSERT INTO trips (owner,state,revision,updated_at) VALUES ('old','{}',1,?)").run(Date.now()-181*86400000);
 const random=Math.random;Math.random=()=>0;
 try{assert.equal((await run('PUT',(await run()).headers.get('set-cookie').split(';')[0],{state,revision:0})).status,200);}finally{Math.random=random;}
 assert.equal(sqlite.prepare("SELECT count(*) AS n FROM trips WHERE owner='old'").get().n,0);
 assert.equal(sqlite.prepare('SELECT count(*) AS n FROM trips').get().n,before+1);
 sqlite.exec('DELETE FROM rate_limits');
});
