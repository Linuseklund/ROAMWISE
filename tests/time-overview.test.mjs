import test from 'node:test';
import assert from 'node:assert/strict';
import {mealMinute,timeOverview} from '../app/meals.ts';

test('overnight from afternoon, including the exact end time',()=>{
  assert.equal(mealMinute('01:00',960,1500),1500);
  assert.deepEqual(timeOverview(960,1500,{Middag:'01:00'},{Middag:{atDestination:true}}),{label:'9 tim',outside:[]});
});
test('flexible breakfast can start late but fixed breakfast cannot',()=>{
  const meals={Frukost:'09:00'};
  assert.deepEqual(timeOverview(600,660,meals,{}).outside,[]);
  assert.deepEqual(timeOverview(600,660,meals,{Frukost:{strict:true}}).outside,['Frukost']);
});
test('custom lunch duration and arrival buffer',()=>{
  assert.deepEqual(timeOverview(720,765,{Lunch:'12:00'},{Lunch:{minutes:30}}),{label:'45 min',outside:[]});
  assert.deepEqual(timeOverview(720,764,{Lunch:'12:00'},{Lunch:{minutes:30}}).outside,['Lunch']);
});
