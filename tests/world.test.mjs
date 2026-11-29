import './register-ts.mjs';
import test from 'node:test';
import assert from 'node:assert/strict';
import { worldCities, findCity, nearestCity, popularCities } from '../app/world-cities.ts';
import { cityZone } from '../app/trip-time.ts';
import { rankPlaces, stopsPerCategory, personalScore } from '../app/personal.ts';
import { matchesArea } from '../app/day-preferences.ts';
import { selectorTags, optionQueries } from '../app/catalog.ts';
import { GET } from '../app/api/catalog/route.ts';

test('the city registry covers every continent with valid time zones and unique names', () => {
  assert.ok(worldCities.length >= 100);
  const seen = new Map();
  for (const c of worldCities) {
    assert.doesNotThrow(() => new Intl.DateTimeFormat('en', { timeZone: c.timeZone }), c.name);
    assert.ok(Math.abs(c.lat) <= 90 && Math.abs(c.lon) <= 180, c.name);
    for (const n of [c.name, c.label, ...c.aliases]) {
      const key = n.toLowerCase();
      assert.ok(!seen.has(key) || seen.get(key) === c.name, `${key} is used by ${seen.get(key)} and ${c.name}`);
      seen.set(key, c.name);
    }
  }
  for (const zone of ['Europe/', 'America/', 'Asia/', 'Africa/', 'Australia/']) assert.ok(worldCities.some(c => c.timeZone.startsWith(zone)), zone);
  for (const name of popularCities) assert.ok(findCity(name), name);
});

test('cities are found by Swedish, English or local name, ignoring case and accents', () => {
  assert.equal(findCity('Köpenhamn')?.name, 'Copenhagen');
  assert.equal(findCity('rom')?.name, 'Rome');
  assert.equal(findCity('PEKING')?.timeZone, 'Asia/Shanghai');
  assert.equal(findCity('Lissabon, Portugal')?.name, 'Lisbon');
  assert.equal(findCity('Sao Paulo')?.label, 'São Paulo');
  assert.equal(findCity('Atlantis'), undefined);
  assert.equal(cityZone('Tokyo'), 'Asia/Tokyo');
  assert.equal(cityZone('Buenos Aires'), 'America/Argentina/Buenos_Aires');
  assert.equal(cityZone('Okänd stad'), undefined);
});

test('an unlisted place takes the time zone of the nearest known city, but not across oceans', () => {
  assert.equal(nearestCity({ lat: 59.86, lon: 17.64 })?.name, 'Stockholm'); // Uppsala
  assert.equal(nearestCity({ lat: 34.4, lon: 132.46 })?.timeZone, 'Asia/Tokyo'); // Hiroshima
  assert.equal(nearestCity({ lat: 0, lon: -150 }), undefined);
});

const place = (id, extra = {}) => ({ id, name: id, category: 'Sevärdheter', area: '', address: '', lat: 48.8566, lon: 2.3522, details: ['Landmärken'], source: 'test', ...extra });

test('travel style changes which suggestions come first', () => {
  const items = [place('chain', { chain: true }), place('local'), place('landmark', { fame: true }), place('park', { details: ['Parker'] })];
  assert.equal(rankPlaces(items, 'Kända höjdpunkter')[0].id, 'landmark');
  assert.equal(rankPlaces(items, 'Lokalt & genuint').at(-1).id, 'chain');
  assert.notEqual(rankPlaces(items, 'Lokalt & genuint')[0].id, 'landmark');
  assert.equal(rankPlaces(items, 'Lugnt & grönt')[0].id, 'park');
  assert.ok(personalScore(place('club', { category: 'Nattklubbar' }), 'Lugnt & grönt') < personalScore(place('quiet'), 'Lugnt & grönt'));
});

test('distance still matters: a far famous place does not beat a near one for a normal day', () => {
  const center = { lat: 48.8566, lon: 2.3522 };
  const near = place('near'), far = place('far', { fame: true, lat: 48.95, lon: 2.6 });
  assert.equal(rankPlaces([far, near], 'Blandat', center)[0].id, 'near');
});

test('the number of suggestions grows with the time available', () => {
  assert.equal(stopsPerCategory(3, 3, 1), 1);
  assert.ok(stopsPerCategory(10, 2, 2) > stopsPerCategory(4, 2, 2));
  assert.ok(stopsPerCategory(12, 1, 0) <= 4);
  assert.equal(stopsPerCategory(6, 0), 0);
});

test('area wishes match by distance to the geocoded area when map data lacks the name', () => {
  const alfama = { lat: 38.7118, lon: -9.1301 };
  assert.ok(matchesArea({ lat: 38.7107, lon: -9.1366 }, 'Alfama', alfama));
  assert.ok(!matchesArea({ lat: 38.6916, lon: -9.2160 }, 'Alfama', alfama)); // Belém, ~7 km away
  assert.ok(matchesArea({ area: 'Brooklyn · Williamsburg' }, 'Williamsburg'));
  assert.ok(matchesArea({}, 'Längs rutten'));
});

test('category selectors translate to Photon tag filters', () => {
  const museum = selectorTags(optionQueries('Museum', ['Alla']));
  assert.deepEqual(museum, ['tourism:museum']);
  const food = selectorTags(optionQueries('Restauranger', ['Alla']));
  for (const tag of ['amenity:restaurant', 'amenity:cafe', 'amenity:fast_food']) assert.ok(food.includes(tag), tag);
  assert.ok(selectorTags(optionQueries('Butiker', ['Alla'])).includes('shop'));
});

test('nearby suggestions outside New York fall back to Photon when every map server fails', async () => {
  const original = globalThis.fetch, hosts = [];
  globalThis.fetch = async (input) => {
    const url = new URL(input); hosts.push(url.host);
    if (url.host !== 'photon.komoot.io') throw new Error('timeout');
    assert.deepEqual(url.searchParams.getAll('osm_tag'), ['tourism:museum']);
    return Response.json({ features: [
      { geometry: { coordinates: [-9.1366, 38.7107] }, properties: { osm_type: 'N', osm_id: 1, name: 'MUDE - Museu do Design', street: 'Rua Augusta', housenumber: '24', district: 'Baixa' } },
      { geometry: { coordinates: [-9.1301, 38.7118] }, properties: { osm_type: 'W', osm_id: 2, name: 'Museu do Fado', district: 'Alfama' } },
    ] });
  };
  try {
    const params = new URLSearchParams({ city: 'Lissabon', category: 'Museum', purpose: 'route', sort: 'near', radius: '3', origin: JSON.stringify({ lat: 38.7107, lon: -9.1366 }) });
    const res = await GET(new Request('http://localhost/api/catalog?' + params));
    const body = await res.json();
    assert.equal(res.status, 200);
    assert.equal(body.items.length, 2);
    assert.equal(body.items[0].id, 'node-1');
    assert.equal(body.items[0].address, 'Rua Augusta 24');
    assert.equal(body.items[1].area, 'Alfama');
    assert.match(body.warning, /Photon/);
    assert.ok(hosts.filter(h => h !== 'photon.komoot.io').length >= 2, 'tried Overpass servers first');
  } finally { globalThis.fetch = original; }
});

test('Overpass results carry fame and chain signals for personal ranking', async () => {
  const original = globalThis.fetch;
  globalThis.fetch = async () => Response.json({ elements: [
    { type: 'node', id: 7, lat: 35.7148, lon: 139.7967, tags: { name: 'Sensō-ji', tourism: 'attraction', wikidata: 'Q1205' } },
    { type: 'node', id: 8, lat: 35.7140, lon: 139.7960, tags: { name: 'Starbucks', amenity: 'cafe', brand: 'Starbucks', tourism: 'attraction' } },
  ] });
  try {
    const params = new URLSearchParams({ city: 'Tokyo', category: 'Sevärdheter', purpose: 'route', sort: 'near', radius: '3', origin: JSON.stringify({ lat: 35.7148, lon: 139.7967 }) });
    const body = await (await GET(new Request('http://localhost/api/catalog?' + params))).json();
    const temple = body.items.find(p => p.name === 'Sensō-ji'), cafe = body.items.find(p => p.name === 'Starbucks');
    assert.equal(temple.fame, true); assert.equal(temple.chain, false);
    assert.equal(cafe.chain, true);
  } finally { globalThis.fetch = original; }
});

test('meals outside the chosen time are skipped instead of pushing the day past its end', async () => {
  const { mealsWithinTrip, defaultMeals } = await import('../app/meals.ts');
  assert.deepEqual(Object.keys(mealsWithinTrip(defaultMeals, 600, 1080)), ['Frukost', 'Lunch']); // 10–18: dinner 18:00 does not fit
  assert.deepEqual(Object.keys(mealsWithinTrip(defaultMeals, 720, 1260)), ['Lunch', 'Middag']); // 12–21: breakfast has passed
  assert.ok('Middag' in mealsWithinTrip(defaultMeals, 600, 1080, ['Middag'])); // dinner at the destination may run late
});

test('when time runs out, extra suggestions are dropped before the best stop of each interest', async () => {
  const { plan } = await import('../app/planner.ts');
  const origin = { lat: 38.7223, lon: -9.1393 };
  const candidates = [
    { id: 'museum', category: 'Museum', minutes: 75, lat: 38.7118, lon: -9.1301 },
    { id: 'shop-1', category: 'Klädbutiker', minutes: 45, lat: 38.7230, lon: -9.1390 },
    { id: 'shop-2', category: 'Klädbutiker', minutes: 45, lat: 38.7235, lon: -9.1385, extra: true },
    { id: 'sight-2', category: 'Sevärdheter', minutes: 45, lat: 38.7240, lon: -9.1380, extra: true },
  ];
  const result = plan({ candidates, origin, destination: origin, start: 600, deadline: 600 + 210 });
  const ids = result.route.map(p => p.id);
  assert.ok(ids.includes('museum'), `museum kept, got ${ids}`);
  assert.ok(ids.includes('shop-1'), `best shop kept, got ${ids}`);
  assert.ok(result.omitted.every(p => p.extra), `only extras omitted, got ${result.omitted.map(p => p.id)}`);
});
