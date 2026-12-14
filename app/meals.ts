import { matchesArea, matchesMeal, type MealPreferences } from './day-preferences';
import { openingIntervals } from './opening';
import {distance,timeMinutes,type Point} from './planner';
export type MealTimes=Record<string,string>;
export const defaultMeals:MealTimes={Frukost:'09:00',Lunch:'12:30',Middag:'18:00'};
export const mealSlots={...defaultMeals,Fika:'16:00'};
export const mealDuration=(meal:string)=>meal==='Frukost'?45:meal==='Fika'?30:meal==='Lunch'?60:90;
type Food={id:string|number;category:string;minutes:number;openingHours?:string;mealTypes?:string[];lat?:number;lon?:number;area?:string;description?:string;notBefore?:number;notAfter?:number;terminal?:boolean};
export function mealMinute(time:string,start:number,deadline:number){
  const minute=timeMinutes(time);
  return minute<start && minute+1440<=deadline ? minute+1440 : minute;
}
export function timeOverview(start:number,deadline:number,meals:MealTimes,prefs:MealPreferences){
  const duration=deadline-start;
  if(!Number.isFinite(duration)||duration<=0)return {label:'Välj olika start- och sluttider',outside:[]};
  const label=[Math.floor(duration/60)?Math.floor(duration/60)+' tim':'',duration%60?duration%60+' min':''].filter(Boolean).join(' ');
  const outside=Object.entries(meals).filter(([meal,time])=>{
    const minute=mealMinute(time,start,deadline);
    const pref=prefs[meal];
    if(pref?.atDestination)return minute<start+15 || minute>deadline;
    return minute+(pref?.strict?0:90)<start || Math.max(minute,start)+(pref?.minutes||mealDuration(meal))+15>deadline;
  }).map(([meal])=>meal);
  return {label,outside};
}
export function withMeals<T extends Food>(places:T[], meals:MealTimes, start:number, date?:string, locked:{id:string|number;meal?:string}[]=[], journey?:{origin:Point;destination:Point}, preferences:MealPreferences={},deadline=start>=1080?start+1439:1439) {
  const entries=Object.entries(meals).filter(([meal,time])=>meal in mealSlots && time).map(([meal,time])=>{
    const minute=mealMinute(time,start,deadline);

    return {meal,minute};
  }).sort((a,b)=>a.minute-b.minute);
  // Filter for each meal before bounding its candidate pool; late breakfast
  // matches and explicitly selected venues must not disappear at index 60.
  const food=places.filter(p=>p.category==='Restauranger');
  const assignments=new Map<string|number,typeof entries[number]>();
  for(const p of locked){const slot=entries.find(e=>e.meal===p.meal);if(slot)assignments.set(p.id,slot);}
  for(const slot of entries){const pref=preferences[slot.meal];if(pref?.placeId){const p=food.find(p=>String(p.id)===pref.placeId);if(p)assignments.set(p.id,slot);}}
  const pending=entries.filter(e=>!locked.some(p=>p.meal===e.meal)&&!preferences[e.meal]?.placeId);
  const pools=pending.map(slot=>{
    const pref=preferences[slot.meal]||{};
    const fraction=slot.meal==='Frukost'?0:slot.meal==='Middag'?1:.5;
    const target=journey?{lat:journey.origin.lat+(journey.destination.lat-journey.origin.lat)*fraction,lon:journey.origin.lon+(journey.destination.lon-journey.origin.lon)*fraction}:null;
    return food.flatMap(p=>{
      if(!matchesArea(p,pref.area)||!matchesMeal(p,slot.meal,pref))return [];
      const intervals=openingIntervals(p.openingHours,date);
      if(intervals!==null&&!intervals.some(([a,b])=>Math.max(start,slot.minute,a)<=slot.minute+(pref.strict?0:90)&&Math.max(start,slot.minute,a)+(pref.minutes||mealDuration(slot.meal))<=b))return [];
      const penalty=target&&Number.isFinite(p.lat)&&Number.isFinite(p.lon)?Math.min(20,distance(target,{lat:p.lat!,lon:p.lon!})*4):0;
      return [{p,score:100+(intervals?5:0)+(p.mealTypes?12:0)-penalty}];
    }).sort((a,b)=>b.score-a.score).slice(0,8);
  });
  let best=new Map(assignments),bestScore=-Infinity;
  function search(index:number,score:number) {
    if(index===pending.length){if(score>bestScore){bestScore=score;best=new Map(assignments);}return;}
    const slot=pending[index];
    for(const candidate of pools[index]){
      if(assignments.has(candidate.p.id))continue;
      assignments.set(candidate.p.id,slot);search(index+1,score+candidate.score);assignments.delete(candidate.p.id);
    }
    search(index+1,score);
  }
  search(0,0);
  return places.map(p=>{const slot=best.get(p.id);return {...p,meal:slot?.meal,minutes:slot?(preferences[slot.meal]?.minutes||mealDuration(slot.meal)):p.minutes,notBefore:slot?.minute??p.notBefore,notAfter:slot?slot.minute+(preferences[slot.meal]?.strict?0:90):p.notAfter,terminal:!!(slot&&preferences[slot.meal]?.atDestination)};});
}
