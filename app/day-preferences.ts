import { foodTerms } from './catalog';
import { timeMinutes } from './planner';
export type MealPreference={area?:string;food?:string;strict?:boolean;placeId?:string;placeName?:string;atDestination?:boolean;minutes?:number;cuisines?:string[];dining?:string};
export type MealPreferences=Record<string,MealPreference>;
export type ActivityPreference={area?:string;period?:string;count?:number};
export type ActivityPreferences=Record<string,ActivityPreference>;
export function matchesArea(p:{area?:string;title?:string;name?:string},area=''){
 return !area||area==='Längs rutten'||`${p.area||''} ${p.title||p.name||''}`.toLowerCase().includes(area.toLowerCase());
}
export function matchesFood(p:{description?:string;details?:string[];cuisine?:string},food=''){
 if(!food||food==='Alla')return true;
 const text=`${p.description||''} ${(p.details||[]).join(' ')} ${p.cuisine||''}`.toLowerCase();
 if(food==='Bagels & deli')return /bagel/.test(text);
 if(food==='Pasta')return /pasta|spaghetti|tagliatelle|ravioli/.test(text);
 if(food==='Cappuccino')return /cappuccino/.test(text);
 if(food==='Kaffe & bageri')return /kaffe|bageri|coffee|cafe|café|bakery|bagel|cappuccino/.test(text);
 if(foodTerms[food])return [food,...foodTerms[food]].some(term=>text.includes(term.toLowerCase()));
 return food==='Grönt & lätt'?/grönt & lätt|vegetari|vegan|salad|sallad/.test(text):text.includes(food.toLowerCase());
}
export function activityWindows<T extends {category:string;notBefore?:number;notAfter?:number;finishBy?:number;afterMeal?:string}>(places:T[],preferences:ActivityPreferences,meals:Record<string,string>){
 const lunch=meals.Lunch?timeMinutes(meals.Lunch):780;
 return places.map(p=>{const period=preferences[p.category]?.period;return {...p,afterMeal:period==='Efter lunch'?'Lunch':p.afterMeal,notBefore:period==='Efter lunch'?Math.max(p.notBefore??0,lunch+60):p.notBefore,finishBy:period==='Före lunch'?Math.min(p.finishBy??Infinity,lunch):p.finishBy};});
}

export function matchesMeal(p:{title?:string;name?:string;description?:string;details?:string[];cuisine?:string;mealTypes?:string[];dining?:string},meal:string,pref:MealPreference={}) {
 // Inspection registers include onboard and restricted-access food services.
 // Keep these searchable, but do not automatically treat them as walk-in meals.
 const venue=`${p.title||p.name||''} ${p.description||''} ${(p.details||[]).join(' ')}`;
 if(/\bcircle line\b|\bcruises?\b|\bprivate club\b|\bmembers only\b|\bschool cafeteria\b/i.test(venue))return false;
 const text=`${p.description||''} ${(p.details||[]).join(' ')} ${p.cuisine||''}`.toLowerCase();
 if(p.mealTypes&&!p.mealTypes.includes(meal))return false;
 if(!p.mealTypes&&['Lunch','Middag'].includes(meal)&&/coffee|tea|donuts|bakery|kaffe|bageri|ice cream|frozen dessert/.test(text))return false;
 if(meal==='Fika'&&!/coffee|cafe|café|kaffe|bageri|bakery|cappuccino/.test(text))return false;
 return matchesFood(p,pref.food)&&(!pref.cuisines?.length||pref.cuisines.includes('Alla')||pref.cuisines.some(c=>matchesFood(p,c)))&&(!pref.dining||pref.dining==='Alla'||p.dining===pref.dining);
}
