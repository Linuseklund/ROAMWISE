// Explicit allowlist: shared snapshots never include GPS, visit progress or cookies.
const fields=['fixedOrder','city','address','endAddress','startDate','startTime','endTime','timeZone','selected','price','mealTimes','mealPreferences','activityPreferences','transportMode','routeSource','chosenPlaces','startPoint','endPoint','categoryPreferences','tempo','pinnedIds','extraMinutes'];
export function routeCopy(state:any){
 const copy:any={version:1,routeLive:!!state.routeLive&&!!state.routeSource?.length,excludedIds:[],completed:[],guideOrigin:null,guideMinute:null,clockAnchor:null,clockBase:null,firstId:null,arrived:null,gpsOrigin:null,locationError:''};
 for(const k of fields)if(state[k]!==undefined)copy[k]=state[k];
 return copy;
}
export function validRouteState(s:any){return s?.version===1&&typeof s.city==='string'&&Array.isArray(s.routeSource)&&Array.isArray(s.chosenPlaces)&&Array.isArray(s.selected)&&typeof s.startTime==='string'&&typeof s.endTime==='string';}
