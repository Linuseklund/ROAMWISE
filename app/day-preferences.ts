import { distance, timeMinutes, type Point } from './planner';
export type MealPreference={area?:string;areaPoint?:Point;food?:string;strict?:boolean;placeId?:string;placeName?:string;atDestination?:boolean};
export type MealPreferences=Record<string,MealPreference>;
export type ActivityPreference={area?:string;areaPoint?:Point;period?:string};
export type ActivityPreferences=Record<string,ActivityPreference>;
/** Areas within this distance of a geocoded area centre count as "in" the area. */
export const AREA_RADIUS_KM=2.5;
export function matchesArea(p:{area?:string;title?:string;name?:string;lat?:number;lon?:number},area='',areaPoint?:Point){
 if(!area||area==='Längs rutten')return true;
 if(`${p.area||''} ${p.title||p.name||''}`.toLowerCase().includes(area.toLowerCase()))return true;
 // Map data rarely names the neighbourhood, so a geocoded area centre decides by distance.
 return !!areaPoint&&Number.isFinite(p.lat)&&Number.isFinite(p.lon)&&distance(areaPoint,{lat:p.lat!,lon:p.lon!})<=AREA_RADIUS_KM;
}
export function matchesFood(p:{description?:string;details?:string[];cuisine?:string},food=''){
 if(!food||food==='Alla')return true;
 const text=`${p.description||''} ${(p.details||[]).join(' ')} ${p.cuisine||''}`.toLowerCase();
 return food==='Grönt & lätt'?/grönt & lätt|vegetari|vegan|salad|sallad/.test(text):text.includes(food.toLowerCase());
}
export function activityWindows<T extends {category:string;notBefore?:number;notAfter?:number;finishBy?:number;afterMeal?:string}>(places:T[],preferences:ActivityPreferences,meals:Record<string,string>){
 const lunch=meals.Lunch?timeMinutes(meals.Lunch):780;
 return places.map(p=>{const period=preferences[p.category]?.period;return {...p,afterMeal:period==='Efter lunch'?'Lunch':p.afterMeal,notBefore:period==='Efter lunch'?Math.max(p.notBefore??0,lunch+60):p.notBefore,finishBy:period==='Före lunch'?Math.min(p.finishBy??Infinity,lunch):p.finishBy};});
}
