import type {CatalogPlace} from './catalog';
export const isLosAngeles=(city:string)=>/^(los angeles|la|l\.a\.)$/i.test(city.trim());
// Public venue details checked on the linked official sites 2026-09-13.
// Approximate area coordinates, NOT verified entrances or walking paths.
export const laReserve:CatalogPlace[]=[
 {id:'la-dupars',name:"Du-par’s Restaurant & Bakery",address:'6333 West 3rd Street',area:'Fairfax',category:'Restauranger',lat:34.072,lon:-118.36,mealTypes:['Frukost','Lunch'],openingHours:'Su-Th 06:00-21:00; Fr-Sa 06:00-24:00',details:['Amerikanskt','Kaffe & bageri','Frukost och bakverk; kontrollera aktuell meny'],website:'https://duparsla.com/',visitMinutes:45},
 {id:'la-canters',name:"Canter’s Deli",address:'419 North Fairfax Avenue',area:'Fairfax',category:'Restauranger',lat:34.079,lon:-118.361,mealTypes:['Frukost','Lunch','Middag'],details:['Bagels & deli','Hamburgare','Amerikanskt'],website:'https://cantersdeli.com/',visitMinutes:60},
 {id:'la-musso',name:'Musso & Frank Grill',address:'6667 Hollywood Boulevard',area:'Hollywood',category:'Restauranger',lat:34.1017,lon:-118.3354,mealTypes:['Middag'],openingHours:'Tu-Sa 17:00-23:00; Su 16:00-22:00',details:['Amerikanskt','Steakhouse','Kontrollera meny och boka bord separat'],website:'https://mussoandfrank.com/',visitMinutes:90},
 {id:'la-buffalo',name:'Buffalo Exchange · Melrose',address:'7912 Melrose Avenue',area:'Melrose',category:'Klädbutiker',lat:34.0837,lon:-118.362,openingHours:'Mo-Sa 11:00-20:00; Su 11:00-19:00',details:['Vintage','Secondhand'],website:'https://buffaloexchange.com/location/melrose-los-angeles/',visitMinutes:45},
 {id:'la-flightclub',name:'Flight Club Los Angeles',address:'535 North Fairfax Avenue',area:'Fairfax',category:'Sneakers',lat:34.0809,lon:-118.3615,openingHours:'Mo-Su 12:00-19:00',details:['Skobutiker','Sportbutiker','Sneakers'],website:'https://www.flightclub.com/storelocator',visitMinutes:45},
 {id:'la-walkoffame',name:'Hollywood Walk of Fame',address:'Hollywood Boulevard vid Highland Avenue',area:'Hollywood',category:'Sevärdheter',lat:34.1016,lon:-118.3386,details:['Landmärken','Promenad längs stjärnorna; ceremonier ingår inte'],website:'https://walkoffame.com/',visitMinutes:45}
].map(p=>({...p,source:'Begränsat reservutbud · Los Angeles',updated:'2026-09-13',details:[...p.details,'Ungefärlig kartposition; kontrollera entré och öppettider']}));
export function knownLA(q:string){
 if(!/los angeles/i.test(q))return null;
 const name=q.toLowerCase().replace(/(?:,\s*(?:los angeles|california|ca|usa))+$/g,'').trim();
 const place=laReserve.find(p=>[p.name.toLowerCase(),p.address.toLowerCase()].includes(name));
 if(place)return {...place,label:place.name,place};
 if(name==='the grove')return {lat:34.0727,lon:-118.3575,label:'The Grove · ungefärlig områdespunkt',place:undefined};
 if(name==='hollywood boulevard')return {lat:34.1016,lon:-118.3386,label:'Hollywood Boulevard · ungefärlig punkt vid Highland Avenue',place:undefined};
 return null;
}
