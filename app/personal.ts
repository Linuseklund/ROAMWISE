import type { CatalogPlace } from './catalog';
import { distance, type Point } from './planner';

// Personal ranking of suggested places. The catalogue answers "what is near";
// this decides "what suits this traveller" from signals present in the map data.

export type TravelStyle = 'Blandat' | 'Kända höjdpunkter' | 'Lokalt & genuint' | 'Lugnt & grönt';

export const travelStyles: { key: TravelStyle; hint: string }[] = [
  { key: 'Blandat', hint: 'Lite av allt: kända platser och lokala favoriter.' },
  { key: 'Kända höjdpunkter', hint: 'Landmärken och institutioner som stadens besökare inte vill missa.' },
  { key: 'Lokalt & genuint', hint: 'Oberoende ställen framför kedjor och turistmagneter.' },
  { key: 'Lugnt & grönt', hint: 'Parker, utsikter och kaféer. Lugnare tempo, mindre nattliv.' },
];

const calmDetails = /parker|trädgårdar|utsiktsplatser|stränder|kaffe & bageri|botanisk|grönt & lätt/i;

/** Higher is better. Distance to the search centre always counts, so suggestions stay walkable. */
export function personalScore(p: CatalogPlace, style: TravelStyle = 'Blandat', center?: Point | null): number {
  let score = 0;
  if (center && Number.isFinite(p.lat) && Number.isFinite(p.lon)) score -= distance(center, { lat: p.lat!, lon: p.lon! }) * 2;
  if (p.openingHours) score += 2; // Plannable: the schedule can respect its hours.
  if (p.website) score += 1;
  const details = `${p.details.join(' ')} ${p.cuisine || ''}`;
  switch (style) {
    case 'Kända höjdpunkter':
      if (p.fame) score += 12;
      if (p.chain) score -= 1;
      break;
    case 'Lokalt & genuint':
      if (p.chain) score -= 8;
      if (p.fame) score -= 3;
      break;
    case 'Lugnt & grönt':
      if (calmDetails.test(details)) score += 8;
      if (p.category === 'Nattklubbar') score -= 6;
      if (p.chain) score -= 2;
      break;
    default:
      if (p.fame) score += 4;
      if (p.chain) score -= 3;
  }
  return score;
}

/** Stable sort by personal score: equal scores keep the catalogue's (distance) order. */
export function rankPlaces<T extends CatalogPlace>(items: T[], style: TravelStyle = 'Blandat', center?: Point | null): T[] {
  return items.map((item, index) => ({ item, index, score: personalScore(item, style, center) }))
    .sort((a, b) => b.score - a.score || a.index - b.index)
    .map((entry) => entry.item);
}

/**
 * How many suggestions to fetch per non-food interest so the day is filled:
 * roughly an hour per stop (visit plus walking) over the free part of the day,
 * spread across the chosen interests. The planner drops what does not fit.
 */
export function stopsPerCategory(hours: number, categories: number, meals = 0): number {
  if (categories <= 0 || hours <= 0) return 0;
  const freeMinutes = Math.max(0, hours * 60 - meals * 70);
  const total = Math.floor(freeMinutes / 60);
  return Math.min(4, Math.max(1, Math.round(total / categories)));
}
