# Roamwise: Personal City Day Planner

*   **Author:** Linuseklund
*   **Status:** In Review
*   **Date:** 2026-12-10

> This is an as-built design. It describes the system on `main` at commit
> `7987a73` ("Make Roamwise plan personal city days in major cities
> worldwide"). It was written from the code, not from a prior brief. Where the
> code does not say *why* a choice was made, the text says "inferred" and the
> question is listed under Open Questions.

--------------------------------------------------------------------------------

## Overview

Roamwise is a mobile-first web app that plans one day in a city on foot. The
traveller gives a city, a start address, an end address, a date, a start time,
an end time and a set of interests (food, clothes, sneakers, museums, galleries,
sights, music venues, bars). Roamwise looks up real places near the route from
open map data, picks the ones that suit the traveller's style, and builds a
timed itinerary that respects opening hours, meal times and the end time. While
the day runs, a "guide" mode recalculates the rest of the day as the traveller
arrives at stops, stays longer, skips stops or asks for food nearby.

The same deployment also serves three hand-curated New York guides: `/vinyl`
(house and dance record stores), `/sneakers` (sneaker and streetwear stores) and
`/nyc` (both lists on one map, installable as a home-screen app).

The user interface is in Swedish. The app runs as a single Cloudflare Worker
built with vinext (a Vite-based implementation of the Next.js App Router) and
stores one saved trip per browser in Cloudflare D1.

## The Problem

A visitor with one free day in an unfamiliar city has to combine several tools
to plan it: a map app for distances, review sites for places, the places' own
pages for opening hours, and their own arithmetic for "can I still make lunch at
12:30 if I spend 90 minutes in the museum?". Map apps route between places the
user already chose; they do not choose places, fit them to a time window, or
re-plan when the day slips.

Roamwise answers one question: *given where I start, where I must end, when,
and what I like, what should I do, in what order, and at what time?* It then
keeps answering it as the day changes.

## Goals

*   **G1 – Fit the day to the time window.** The planned route, including the
    walk to the end address and a 15-minute buffer, ends at or before the
    traveller's end time. When it cannot, the plan says so (`feasible: false`)
    and lists the stops it dropped.
*   **G2 – Respect opening hours when they are known.** A stop with parseable
    OpenStreetMap `opening_hours` is only scheduled inside an open interval long
    enough for the visit. A stop without parseable hours is scheduled but
    labelled "Öppettider måste kontrolleras" (hours must be checked).
*   **G3 – Keep meals at meal times.** Breakfast, lunch and dinner are placed
    within 90 minutes after the chosen time (or exactly at it when "Låst tid" is
    set), at a restaurant that is open then.
*   **G4 – Work in any city.** Any city name that OpenStreetMap can geocode can
    be planned. About 120 major cities are known by name, with a time zone and
    suggested neighbourhoods.
*   **G5 – Re-plan during the day.** Arriving, finishing, staying 20 minutes
    longer, removing, swapping and "I'm hungry" each recompute the remaining
    schedule from the current local time and position.
*   **G6 – Degrade instead of failing.** When a data service is slow or down,
    the app falls back to another source and tells the traveller the result is
    limited, rather than showing nothing.
*   **G7 – Keep the trip across reloads without an account.** The current trip
    is saved automatically and restored when the same browser returns.

## Non-Goals

*   Bookings, tickets or reservations. The app links out and says no booking is
    made.
*   Public-transport timetables or live disruptions. "Promenad + lokaltrafik"
    uses a fixed time estimate, not a journey planner.
*   Multi-day trips, shared trips, or trips that follow the user across devices.
*   Reviews, ratings or prices. Personal ranking uses only signals in map data.
*   An optimal (shortest possible) route. Ordering is a greedy heuristic.
*   Full support for the OpenStreetMap `opening_hours` syntax (holidays,
    months, week numbers, sunrise). Unsupported rules are treated as unknown.
*   Accounts or sign-in. `app/chatgpt-auth.ts` exists from the starter template
    but no page uses it.

## Open Questions

*   **Q1 – Test wiring.** `npm test` runs only `tests/rendered-html.test.mjs`.
    The 13 other test files (planner, catalog, meals, walking, trip API, world
    cities, recovery scenarios) are not run by any script. Is this intentional?
*   **Q2 – Third-party usage policies.** The app calls public Nominatim,
    Overpass, Photon and Valhalla servers from the Worker with no API key, no
    rate limiting and no shared cache beyond Cloudflare's fetch cache.
    Nominatim's usage policy allows at most one request per second per
    application. What is the expected traffic, and is there a plan if a server
    blocks the app?
*   **Q3 – Trip retention.** Saved trips are kept forever; there is no expiry
    or deletion path, and the cookie lives one year. What retention is
    intended?
*   **Q4 – Size of `app/page.tsx`.** The planner page holds about 60 pieces of
    React state and all orchestration in one 700-line component. Is splitting
    it planned, or is it accepted?
*   **Q5 – Language.** Is Swedish-only the intended audience, or should the
    copy be translatable?
*   **Q6 – NYC reserve list upkeep.** The curated fallback places in
    `app/midtown-backup.ts` were checked on 2026-09-08/09. Who re-checks them,
    and how often?

## Critical User Journeys (CUJs)

### CUJ 1: Plan a day in a known city

*   **Given**: A first-time visitor on a phone, no saved trip. City "Paris",
    start "Hôtel de Ville", end "Gare du Nord", date tomorrow, 10:00–19:00,
    interests Restaurants, Museums, Sights, style "Blandat", walking.
*   **When**: The traveller taps the plan button.
*   **Then**: Both addresses are geocoded. For each interest, nearby places
    within 3 km of the start, the midpoint and the end are fetched. A lunch
    restaurant open around 12:30 is chosen. A timed list of stops is shown with
    arrival times, walking minutes, opening-hours status and a Google Maps
    directions link for each leg. Real walking times replace the estimates when
    the walking service answers. The trip is saved.

### CUJ 2: Re-plan during the day

*   **Given**: A planned trip whose date is today in the city's time zone, and
    the current local time is before the end time.
*   **When**: The traveller starts the guide, arrives at the museum, and taps
    "stay longer".
*   **Then**: The visit is extended by 20 minutes and pinned. All later stops are
    recomputed from the current local time. Unpinned stops that no longer fit
    are moved to the dropped list; meals stay.

### CUJ 3: "I'm hungry"

*   **Given**: The guide is running and no visit is in progress.
*   **When**: The traveller taps the food button.
*   **Then**: Restaurants within 3 km of the current position matching the food
    preferences are fetched. The first one that keeps the plan feasible is put
    first and pinned. If none fits, a message suggests shorter visits or a
    later end time.

### CUJ 4: Map data is unavailable

*   **Given**: All tried Overpass servers time out.
*   **When**: The planner asks for places near the route.
*   **Then**: Photon returns nearby named places with a warning that
    subcategories and hours may be missing. In New York, if that also fails,
    the curated reserve list is used with a warning. The route still builds
    with the remaining categories, and the categories without places are named.

### CUJ 5: Browse the NYC store guide offline-style

*   **Given**: A traveller in New York opens `/nyc` or the installed home-screen
    app.
*   **When**: They filter for "open now" or tap a store.
*   **Then**: Stores are shown on a map with open/closed status computed in New
    York time, the nearest subway stations, and an estimated subway-plus-walk
    journey. No server call is needed for the store data.

## Technical Plan (Architecture)

### Components

```text
                Browser (React, Swedish UI)
 ┌──────────────────────────────────────────────────────────────┐
 │ app/page.tsx  ── planner page, all state and orchestration   │
 │   ├─ day-controls.tsx, catalog-browser.tsx (inputs/pickers)  │
 │   ├─ use-trip-save.ts      (autosave to /api/trip)           │
 │   ├─ use-walking-paths.ts  (real walking legs /api/walking)  │
 │   └─ pure modules: planner, meals, opening, personal,        │
 │      day-preferences, proximity, trip-time, world-cities     │
 │ app/nyc|vinyl|sneakers ── static curated guides (Leaflet)    │
 └───────────────┬──────────────────────────────────────────────┘
                 │ same-origin fetch
 ┌───────────────▼──────────────────────────────────────────────┐
 │ Cloudflare Worker (worker/index.ts → vinext App Router)      │
 │  /api/catalog  places by city/category/options/position      │
 │  /api/geo      address → point, point → address              │
 │  /api/walking  real walking legs for up to 12 points         │
 │  /api/trip     GET/PUT the browser's saved trip              │
 └──┬───────────┬─────────────┬───────────────┬─────────────┬──┘
    │           │             │               │             │
 NYC Open    Overpass     Photon          Nominatim     Valhalla    D1 (trips)
 Data (SODA) (4 mirrors)  (komoot)        (OSM)         (osm.de)
```

The planning logic runs in the browser. The Worker routes are thin adapters
that call third-party services, bound response size and time, normalise the
data, and fall back when a source fails. Inferred reason: keeping the planner
client-side lets the guide re-plan on every tap with no server round trip.

### Planning pipeline (`app/page.tsx` → pure modules)

1.  **Resolve points.** Start and end addresses are geocoded through
    `/api/geo` unless the traveller picked them on the map. Free-text area
    preferences ("Södermalm") are geocoded once each; a result more than 60 km
    from the start is ignored and the stop is planned along the route.
2.  **Fetch candidates.** For each selected interest that the traveller has
    not filled with hand-picked places, `/api/catalog` is called with
    `purpose=route`, `radius=3` and `sort=near`, centred on the start, the
    midpoint and the end (or the chosen area). In New York, a failed call is
    retried with `reserve=1`.
3.  **Rank.** `personal.ts` scores each place: minus 2 points per km from the
    centre, plus 2 for known opening hours, plus 1 for a website, then a
    style-specific adjustment from the `fame` (has Wikipedia/Wikidata) and
    `chain` (has a brand) flags. `stopsPerCategory` decides how many to keep:
    about one stop per free hour, spread over the interests, between 1 and 4
    per interest. The first per interest is a normal stop; the rest are marked
    `extra`.
4.  **Assign meals.** `meals.ts` drops meals that fall outside the window and
    then tries every assignment of the first 24 restaurants to the remaining
    meal slots (at most 3), scoring open-at-the-time, tagged meal type, and
    closeness to the point on the start-to-end line where that meal happens
    (0 %, 50 %, 100 %). Each assigned restaurant gets `notBefore` = meal time
    and `notAfter` = meal time + 90 (or + 0 when locked).
5.  **Apply activity windows.** `day-preferences.ts` turns "Före lunch" into
    `finishBy` = lunch time and "Efter lunch" into `notBefore` = lunch + 60.
6.  **Schedule.** `planner.ts`:
    *   Orders candidates by nearest neighbour from the origin (or forces a
        chosen first stop).
    *   Walks the list, and at each step computes for every remaining stop the
        earliest arrival that respects travel time, `notBefore`, opening
        intervals, `notAfter`, `finishBy` and meal ordering. It picks the
        earliest feasible arrival, but switches to a meal or a time-bounded
        stop if going elsewhere first would miss it.
    *   Adds the leg to the destination. If arrival + buffer (15 min) is after
        the deadline, it removes the last `extra` unpinned stop, else the last
        unpinned stop, and repeats.
    *   Returns the route, dropped stops, margin and `feasible`.
7.  **Travel times.** A leg uses the real Valhalla walking time when
    `use-walking-paths.ts` has fetched it, else straight-line distance × 1.3
    at 3.5/4.5/5.5 km/h by tempo. In "mixed" mode, a leg whose walk exceeds
    `20 + distance × 1.4 / 20 km/h` minutes is labelled transit with that time.

### Data sources (`app/api/catalog/route.ts`)

| Request | Primary source | Fallback |
| :--- | :--- | :--- |
| NYC restaurants | NYC Open Data DOHMH inspection results (one row per business ID, paged, or ranked by distance for up to 50 000 IDs) | OSM (route searches only), then the reserve list |
| Everything else | Overpass query built from fixed selectors in `catalog.ts` (first 3 of 4 mirrors, 2 for route searches) | Photon reverse search by OSM tags, then the NYC reserve list |
| City bounds | Nominatim search | none (error) |

Responses over 8 MB are rejected. Route searches use 5 s per call, catalogue
browsing 7–12 s. User input reaches SoQL only through `literal()` quoting and
reaches Overpass only through fixed selectors.

### Saved trip (`app/api/trip/route.ts`, `app/use-trip-save.ts`)

*   **Identity.** `GET` issues a random 32-byte key in an `HttpOnly`, `Secure`,
    `SameSite=Strict` `__Host-` cookie (one year). The D1 row key is the
    SHA-256 of that key, so the database never stores the cookie value.
*   **Schema.** `trips(owner TEXT PK, state TEXT, revision INT, updated_at
    INT)`. `state` is the whole client snapshot as JSON, `version: 1`.
*   **Concurrency.** `PUT` sends the revision it last saw. Insert happens only
    for revision 0; update happens only when the stored revision matches. A
    mismatch returns 409 and the client stops saving until reload.
*   **Limits.** Body ≤ 500 000 characters; `PUT` requires a same-origin
    `Origin` header.
*   **Client.** Saves 400 ms after the last change and when the page is hidden,
    one request at a time, always sending the newest snapshot.

### Curated NYC guides (`app/nyc`, `app/vinyl`, `app/sneakers`)

Static TypeScript lists of stores with coordinates, weekly hours and notes,
checked by hand in October 2026. Open/closed status uses the current New York
time. `vinyl/subway.ts` estimates journeys from a bundled station list using
fixed walking (80 m/min, ×1.3) and train (25 km/h) factors plus wait and
transfer minutes. Leaflet is loaded in the browser for the map.

## Alternatives Considered

The repository has no record of rejected options. The alternatives below are
the ones the code visibly avoids; each rationale is inferred and needs the
author's confirmation.

### Alternative A: Plan on the server

*   **Pros**: One implementation for any client; heavy searches stay near data.
*   **Cons**: Every guide action (arrive, stay longer, skip) would need a
    round trip on a mobile connection.
*   **Reason for Rejection**: Inferred: the guide re-plans many times per
    minute of use, and the planner is cheap enough to run on a phone.

### Alternative B: A commercial places API (Google Places, Foursquare)

*   **Pros**: Ratings, prices, photos, reliable hours, an SLA.
*   **Cons**: Cost per request, API keys, terms that restrict caching and
    display.
*   **Reason for Rejection**: Inferred: open data keeps the app free to run and
    lets it work in any city, at the cost of missing hours and slower servers.

### Alternative C: Accounts instead of an anonymous cookie

*   **Pros**: Trips across devices; a deletion path.
*   **Cons**: Sign-in friction before a traveller sees any value.
*   **Reason for Rejection**: Inferred: one trip per browser covers the main
    case; `chatgpt-auth.ts` is available if accounts are wanted later.

### Alternative D: Optimal route ordering (TSP with time windows)

*   **Pros**: Shorter walks and more stops in the same window.
*   **Cons**: Harder to explain and slower on a phone; gains are small for
    5–10 stops.
*   **Reason for Rejection**: Inferred: the greedy schedule with meal and
    deadline protection is predictable and fast.

--------------------------------------------------------------------------------

## Non-Functional Requirements

*   **Security & Privacy.**
    *   No personal data beyond the trip contents (addresses, times, chosen
        places) is stored. The cookie value is never stored, only its hash.
    *   Catalogue and geo responses are cached publicly for 5–10 minutes; trip
        responses are `no-store`.
    *   `PUT /api/trip` checks `Origin`; `SameSite=Strict` blocks cross-site
        sends.
    *   Positions sent by the browser (`origin`, `route`, `points`) are checked
        to be finite and in range; at most 100 route points and 12 walking
        points are accepted.
    *   Risk: anyone who obtains the cookie can read and overwrite that trip;
        there is no other control. Trips are never deleted (Q3).
*   **Performance & Latency.**
    *   Route searches are bounded by 5 s per upstream call; the browser
        gives up after 26 s per route request and 50 s per other request.
    *   Upstream bodies are capped (8 MB catalogue, 2 MB walking).
    *   Meal assignment is at most 24³ ≈ 13 800 combinations.
    *   Risk: public Overpass and Nominatim servers are often slow or
        overloaded; the fallbacks keep the app working with poorer data.
*   **Rollout & Rollback.** Each deployment is a Worker build of one commit;
    rollback is redeploying the previous commit. The saved-trip format carries
    `version: 1`; the client ignores a saved state with another version, so a
    format change resets old trips rather than breaking them.

--------------------------------------------------------------------------------

### Additional Resources

*   `README.md` – hosting, build and install-script notes from the vinext
    starter template.
*   OpenStreetMap `opening_hours` specification (the subset parsed is
    described in `app/opening.ts`).
*   NYC Open Data, DOHMH New York City Restaurant Inspection Results
    (`43nn-pn8j`).

### Future Improvements

*   **Wire all tests into `npm test`** so planner and API regressions are caught
    by the default command (Q1).
*   **Split `app/page.tsx`** into a trip-state reducer and smaller view
    components (Q4).
*   **Trip expiry** – delete rows not updated for a set period (Q3).
*   **Remove `.DS_Store` files** from the repository and add them to
    `.gitignore`.
*   **Replace the starter README** with a project README that links this
    design.

--------------------------------------------------------------------------------

## Detailed Implementation Plan

The system already exists. This section maps every source file to its role so
that a reader could re-create or change it without reading the code first. "Keep"
means the file exists and is described as it is.

### Target Files to Create/Modify

#### 1. `docs/designs/roamwise.md` (Create)

*   **Type / Scope**: Design document (this file).
*   **Proposed Changes**: Record the as-built architecture for review.

#### 2. `app/page.tsx` (Keep)

*   **Type / Scope**: React client component, route `/`.
*   **Role**: Holds every input and plan state; runs the planning pipeline
    (`buildRoute`), the guide actions (`startGuide`, `arriveAtStop`,
    `completeStop`, `stayLonger`, `removeStop`, `swapStop`, `undoRemove`,
    `hungry`, `findTips`), the map picker, the taxi and booking dialogs, and
    wires `useTripSave` and `useWalkingPaths`.

#### 3. `app/planner.ts` (Keep)

*   **Type / Scope**: Pure TypeScript module.
*   **Role**: `plan()` scheduler, `journeyLeg`/`walkLeg` travel estimates,
    haversine `distance`, time helpers, Google Maps `directions` link.

#### 4. `app/meals.ts`, `app/day-preferences.ts`, `app/opening.ts`, `app/personal.ts`, `app/proximity.ts` (Keep)

*   **Type / Scope**: Pure TypeScript modules.
*   **Role**: Meal assignment and trimming; area and food matching and activity
    windows; opening-hours parsing to minute intervals around the trip date;
    personal ranking and stops-per-interest; distance, near-route and detour
    metrics plus point validation.

#### 5. `app/catalog.ts`, `app/world-cities.ts`, `app/trip-time.ts`, `app/walking.ts` (Keep)

*   **Type / Scope**: Data and helper modules.
*   **Role**: Interest categories with OSM selectors and NYC cuisine terms;
    known cities with time zones and areas; local clock and minute-on-trip;
    walking-leg keys and polyline decoding.

#### 6. `app/midtown-backup.ts` (Keep)

*   **Type / Scope**: Curated data plus filter.
*   **Role**: 13 hand-checked NYC places and `backupResults()` used by
    `/api/catalog` and `/api/geo` when live sources fail.

#### 7. `app/api/catalog/route.ts`, `app/api/geo/route.ts`, `app/api/walking/route.ts`, `app/api/trip/route.ts` (Keep)

*   **Type / Scope**: Worker route handlers.
*   **Role**: As described in Technical Plan → Data sources and Saved trip.

#### 8. `app/use-trip-save.ts`, `app/use-walking-paths.ts`, `app/use-mobile-dialogs.ts`, `app/day-controls.tsx`, `app/catalog-browser.tsx` (Keep)

*   **Type / Scope**: React hooks and components.
*   **Role**: Autosave with revision handling; batched real walking legs with
    retry; mobile dialog behaviour; per-meal and per-interest controls;
    catalogue browsing and picking.

#### 9. `app/nyc/*`, `app/vinyl/*`, `app/sneakers/*` (Keep)

*   **Type / Scope**: Static guide pages and data.
*   **Role**: Curated store lists, subway station list and journey estimates,
    Leaflet map UI, home-screen install metadata for `/nyc`.

#### 10. `db/schema.ts`, `db/trips.ts`, `db/index.ts`, `drizzle/0000_past_pride.sql` (Keep)

*   **Type / Scope**: D1 schema and access.
*   **Role**: `trips` table; raw D1 binding used by `/api/trip`
    (`db/index.ts` Drizzle client is unused by the app).

#### 11. `worker/index.ts`, `vite.config.ts`, `build/sites-vite-plugin.ts`, `scripts/*.sh` (Keep)

*   **Type / Scope**: Build and runtime.
*   **Role**: Worker entry with image optimisation; local binding simulation;
    bounded install and build scripts.

#### 12. `tests/*.mjs` (Keep)

*   **Type / Scope**: `node:test` suites.
*   **Role**: Planner, catalogue, meals, walking, trip API, world cities,
    recovery scenarios and rendered HTML. Only `rendered-html.test.mjs` runs
    under `npm test` (Q1).

### Verification Plan

*   **Compilation/Build**: `npm run build` (bounded vinext build).
*   **Unit Tests**: `node --test tests/*.test.mjs` (after a build, because
    `rendered-html.test.mjs` imports `dist/server/index.js`).
*   **Static Analysis & Linting**: `npm run lint`.
*   **Test Coverage Requirement**: Not defined.
*   **E2E/Integration**: Manual: plan CUJ 1 in a known city and CUJ 4 with the
    network to Overpass blocked; confirm the warnings and the saved trip after
    reload.

--------------------------------------------------------------------------------

<!-- Provenance: Indicates initial structural drafting via EGM. -->

*Drafted with EGM*
