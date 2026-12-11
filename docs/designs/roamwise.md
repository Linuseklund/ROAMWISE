# Roamwise: Personal City Day Planner

*   **Author:** Linuseklund
*   **Status:** In Review (EGM review round 1 resolved; see [review reports](./roamwise-review/consolidated_review_report.md))
*   **Date:** 2026-12-11

> This is an as-built design. It describes the app on `main` at commit
> `7987a73`, plus the load and abuse fixes made on branch
> `claude/blissful-hamilton-poglos` after the review. It was written from the
> code, not from an earlier brief. When the code does not say *why* a choice
> was made, the text marks the reason as "inferred" and lists the question
> under Open Questions.

--------------------------------------------------------------------------------

## Overview

Roamwise is a mobile-first web app that plans one day on foot in any city. The
traveller enters a start and an end, a time window and their interests (the
full list is under [Traveller inputs](#traveller-inputs)). Roamwise finds places
near the route in open map data, ranks them for the traveller, and builds a
timed itinerary. The itinerary respects opening hours where they are known,
meal times, and the end time. During the day, *guide mode* re-plans the rest of
the day after each action: arrive, finish, stay longer, skip, swap, or "I'm
hungry".

The same deployment also serves three hand-curated New York guides. `/vinyl`
lists record stores for house and dance music, `/sneakers` lists sneaker and
streetwear stores, and `/nyc` shows both lists on one map and can be installed
on a phone's home screen. These guides share no planning code with the
planner (see Q5).

The interface is in Swedish. In this document, Swedish labels have an English
gloss the first time they appear. The app runs as one Cloudflare Worker built
with vinext, a Vite-based implementation of the Next.js App Router. It stores
one saved trip per browser in Cloudflare D1.

## Problem Statement

A visitor with one free day in an unfamiliar city has to use several tools to
plan it:

*   a map app for distances;
*   review sites to find places;
*   each place's own page for its opening hours;
*   their own arithmetic for questions like "can I still make lunch at 12:30 if
    I spend 90 minutes in the museum?".

Map apps route between places the traveller has already chosen. They do not
choose places, fit them into a time window, or re-plan when the day slips.

Roamwise answers one question: *given where I start, where I must end, by when,
and what I like, what should I do, in what order, and at what time?* It keeps
answering it as the day changes.

## Goals

*   **G1. Fit the day into the time window.** The planned route must end at or
    before the end time. That includes the walk to the end address and a
    15-minute buffer. When the route cannot fit, the plan says so and lists the
    stops it dropped.
*   **G2. Respect opening hours that can be read.** A stop whose OpenStreetMap
    `opening_hours` value can be parsed is only scheduled inside an open
    interval long enough for the visit. A stop whose hours cannot be parsed is
    still scheduled, but it is labelled "Öppettider måste kontrolleras" (check
    the opening hours).
*   **G3. Keep meals at meal times.** Each meal starts no more than 90 minutes
    after the chosen time. With a locked time it starts exactly at that time.
    A restaurant whose hours show it closed then is never used. Restaurants
    with known hours are preferred. One with unknown hours can still be used,
    and it is labelled as above.
*   **G4. Work in any city.** Any city that OpenStreetMap can geocode can be
    planned. Cities in the built-in list (`app/world-cities.ts`) also get a time
    zone and suggested neighbourhoods.
*   **G5. Re-plan during the day.** Each guide action recomputes the rest of the
    day from the current local time and position.
*   **G6. Degrade rather than fail where a fallback exists.** Place search falls
    back from Overpass to Photon, and in New York to the reserve list.
    Geocoding falls back to Photon and then to a few named NYC areas. The
    traveller is told when results are limited. City bounds lookup and walking
    routes have no fallback: they return an error, and walking legs keep their
    estimated times.
*   **G7. Keep the trip across reloads without an account.** The trip saves
    automatically and is restored when the same browser comes back.

## Non-Goals

*   Bookings, tickets or reservations. The app links out and says that nothing
    is booked.
*   Public-transport timetables or live disruptions. The mixed walking and
    transit mode uses a fixed time allowance, not a journey planner.
*   Multi-day trips, shared trips, or trips that follow the traveller to
    another device.
*   Reviews, ratings or prices. Ranking uses only what the map data contains.
*   The shortest possible route. Stops are ordered by a greedy rule.
*   Full OpenStreetMap `opening_hours` syntax. Holiday, month, week and sunrise
    rules are treated as unknown.
*   Accounts or sign-in.

## Critical User Journeys (CUJs)

### CUJ 1: Plan a day in a known city

*   **Given**: a phone with no saved trip. City Paris, start "Hôtel de Ville",
    end "Gare du Nord", tomorrow 10:00–19:00. Interests: restaurants, museums,
    sights. All other inputs keep their defaults.
*   **When**: the traveller taps the plan button.
*   **Then**: both addresses are geocoded. For each interest, places within
    3 km of the start, the end and the midpoint between them are fetched.
    Breakfast (09:00) falls before the start and dinner (18:00) cannot finish
    by 19:00, so only lunch is planned, near 12:30. Each stop shows its arrival
    time, walking minutes, opening-hours status and a Google Maps directions
    link. Walking times routed by Valhalla replace the estimates as they
    arrive. The trip is saved.

### CUJ 2: Re-plan during the day

*   **Given**: a planned trip for today in the city's time zone, before the end
    time.
*   **When**: the traveller starts the guide, taps "arrived" at the museum,
    then "stay longer".
*   **Then**: the visit gets 20 more minutes and is pinned. Every later stop is
    recomputed from the current local time. Unpinned stops that no longer fit
    move to the dropped list.

### CUJ 3: "I'm hungry"

*   **Given**: the guide is running and no visit is in progress.
*   **When**: the traveller taps the food button.
*   **Then**: restaurants matching the food filter within 3 km of the current
    position are fetched. The first one that keeps the plan feasible is put
    first and pinned. If none fits, the app suggests shorter visits or a later
    end time.

### CUJ 4: Map data is unavailable

*   **Given**: a New York trip, and the Overpass servers do not answer.
*   **When**: the planner asks for places near the route.
*   **Then**: Photon returns nearby named places, with a warning that subtypes
    and hours may be missing. If that fails too, the reserve list is used, with
    the warning "Begränsat reservutbud…" (limited reserve list). Interests that
    still have no places are named, and the route is built from the rest.

### CUJ 5: Browse the NYC store guide (bundled store data)

*   **Given**: a traveller in New York opens `/nyc` or the installed
    home-screen app.
*   **When**: they filter for "open now" or tap a store.
*   **Then**: stores appear on a map with open or closed status in New York
    time, the nearest subway stations, and an estimated subway-and-walk
    journey. The store data is bundled with the app. The map tiles still need
    the network.

## Architecture

### Components

```text
                Browser (React, Swedish UI)
 ┌──────────────────────────────────────────────────────────────┐
 │ app/page.tsx  ── planner page: state, pipeline, guide actions│
 │   ├─ day-controls.tsx, catalog-browser.tsx (inputs/pickers)  │
 │   ├─ use-trip-save.ts      (autosave to /api/trip)           │
 │   ├─ use-walking-paths.ts  (routed walking legs)             │
 │   ├─ concurrency.ts        (request queues)                  │
 │   └─ pure modules: planner, meals, opening, personal,        │
 │      day-preferences, proximity, trip-time, world-cities     │
 │ app/nyc|vinyl|sneakers ── static curated guides (Leaflet)    │
 └───────────────┬──────────────────────────────────────────────┘
                 │ same-origin fetch
 ┌───────────────▼──────────────────────────────────────────────┐
 │ Cloudflare Worker (worker/index.ts → vinext App Router)      │
 │  rate-limit.ts guards every route below                      │
 │  /api/catalog  /api/geo  /api/walking  /api/trip             │
 └──┬───────────┬─────────────┬───────────────┬────────────┬───┬┘
    │           │             │               │            │   │
 NYC Open    Overpass     Photon          Nominatim    Valhalla  D1
 Data        (4 mirrors)  (komoot)        (OSM)        (osm.de)  (trips,
                                                                rate_limits)
```

Planning runs in the browser. The Worker routes are adapters: they call outside
services, cap response size and time, normalise the data, and fall back when a
source fails. Inferred reason: each guide action re-plans, and doing it in the
browser avoids a server round trip on a mobile connection.

### Traveller inputs

These are the values the traveller controls. The defaults are part of how the
app behaves.

| Input | Values | Default |
| :- | :- | :- |
| City | Free text. Cities in the built-in list are matched in Swedish, English or local spelling | New York |
| Start / end address | Free text, map tap, or the phone's position | Bryant Park, New York |
| Date, start time, end time | Local to the city's time zone | Today in the city's time zone, 09:00–21:00 |
| Time zone | Any IANA zone. Set from the built-in city list, else from the built-in city nearest the start (within 400 km), else the browser's zone | America/New_York |
| Interests | Restaurants, clothing, sneakers & shoes, other shops, museums, galleries, sights, music & stage, bars & clubs, each with subtypes (`app/catalog.ts`) | Restaurants, clothing, museums, sights |
| Travel style | Blandat (mixed), Kända höjdpunkter (famous highlights), Lokalt & genuint (local & independent), Lugnt & grönt (calm & green) | Mixed |
| Tempo | Lugnt (calm), Normalt (normal), Högt (brisk) | Normal |
| Transport | Promenad (walking), Promenad + lokaltrafik (walking + transit, called `mixed` in code) | Walking |
| Meals | Frukost (breakfast), Lunch, Middag (dinner), each on or off with its own time. For each meal: up to 90 minutes late, or Låst tid (locked time); an area; a food filter; a chosen restaurant. Dinner can be set at the end address | 09:00, 12:30, 18:00, up to 90 minutes late |
| Activity timing | For each non-food interest: När det passar (any time), Före lunch (before lunch), Efter lunch (after lunch); and an area | Any time, along the route |
| Priority places | Places picked in the catalog and marked PRIORITERAD (priority) | none |

A meal is planned only if its time is no more than 90 minutes before the start
and it can begin at least 45 minutes before the end. Dinner at the end address
is always planned. Visit length comes from the place data. Without it, a
restaurant gets 70 minutes, a museum 75 and anything else 45.

### Planning pipeline (`app/page.tsx`, using the pure modules)

1.  **Resolve points.** The start, the end and each area preference are
    geocoded through `/api/geo`, one request per second. A pin dropped on the
    map is used as it is. An area more than 60 km from the start is ignored,
    and that stop is planned along the route.
2.  **Fetch candidates.** This runs for each interest that the traveller has
    not already filled with priority places. It asks `/api/catalog` for places
    within 3 km of one or more search centres, with at most three requests in
    flight at once. The centres are the start, the end and the straight-line
    midpoint between them, or the chosen area. Each meal with an area or a food
    filter gets its own search.
3.  **Rank.** `personal.ts` prefers places that are near the search centre,
    have known hours and have a website. It then shifts the score by travel
    style using two flags from the map data: `fame` (the place has a
    Wikipedia or Wikidata entry) and `chain` (the place has a brand). Mixed
    style mildly favours famous places and disfavours chains. Highlights style
    strongly favours famous places. Local style strongly disfavours chains.
    Calm style favours parks, viewpoints and cafés and disfavours bars.
    `stopsPerCategory` keeps about one stop per free hour, divided across the
    interests, with 1 to 4 per interest. The first stop of each interest is a
    normal stop. The rest are marked `extra`.
4.  **Assign meals.** `meals.ts` tries every way of assigning a different
    restaurant to each planned meal, using the first 24 restaurants (at most
    24 × 23 × 22 = 12 144 assignments). It prefers restaurants that are known
    to be open, are tagged for that meal, and lie near the point on the
    start-to-end line where the meal falls (breakfast at the start, lunch
    halfway, dinner at the end).
5.  **Apply activity timing.** "Before lunch" means the stop must end by the
    lunch time. "After lunch" means it starts at least an hour after lunch and
    after the lunch stop.
6.  **Schedule.** `planner.ts`:
    *   orders the candidates nearest-first from the origin, unless a first
        stop is forced;
    *   for each step, computes the earliest arrival at every remaining stop
        that respects travel time, opening intervals, meal windows, activity
        timing, and the order breakfast → lunch → dinner;
    *   takes the earliest one, except when going elsewhere first would miss a
        meal or a time-bound stop;
    *   adds the leg to the end address;
    *   if the arrival plus 15 minutes is later than the end time, removes the
        last unpinned `extra` stop (or, when none is left, the last unpinned
        stop) and tries again;
    *   returns the route, the dropped stops, the margin and `feasible`.
7.  **Travel times.** A leg uses the Valhalla walking time once
    `use-walking-paths.ts` has fetched it. Until then it uses a straight-line
    estimate scaled for street detours at the chosen tempo. In walking +
    transit mode, a leg that is quicker by transit is shown as transit. Transit
    time is a fixed allowance for access, waiting and the ride. The constants
    are in `planner.ts`.

### Pinning and guide states

A **pinned** stop is never dropped to make the day fit. Five things pin a stop:

*   every meal stop;
*   a place the traveller marks as a priority;
*   a dinner set at the end address;
*   the stop the traveller is visiting;
*   a stop chosen by "stay longer" or "I'm hungry".

Removing a stop unpins it. If a pinned stop cannot be scheduled, the plan is
marked infeasible.

**Guide mode.** Starting the guide records the local time. The guide refuses to
start if the trip's date and end time are not today in the city's time zone.
The current position is the last stop the traveller arrived at or finished. It
is the phone's location only after the traveller taps "update position", and
if location is denied, the last stop is used.

Each stop is in one of three states: **upcoming**, **visiting** or **done**.

| Action | Effect |
| :- | :- |
| Arrived | Marks the stop as visiting and starts counting down its remaining time. |
| Finished | Marks the stop as done, records its actual times and re-plans from it. |
| Stay longer | Adds 20 minutes and pins the stop. |
| Skip | Drops the stop. One step can be undone. |
| Swap | Skips the stop and puts the next unused candidate of the same interest first. |
| I'm hungry | See CUJ 3. |
| Tips | Looks for the largest gap of at least 30 minutes and offers up to three nearby places that fit in it without moving a meal later. |

### Data sources

| Request | Primary source | Fallback |
| :- | :- | :- |
| NYC restaurants | [NYC Open Data, DOHMH restaurant inspections](https://data.cityofnewyork.us/Health/DOHMH-New-York-City-Restaurant-Inspection-Results/43nn-pn8j), one row per business, queried with the Socrata query language | Route searches only: OpenStreetMap, then the reserve list |
| Other places | Overpass query built from the fixed tag selectors in `catalog.ts`. Mirrors are tried one after another (3 of 4, or 2 for route searches) | Photon search by tag near the centre, then the NYC reserve list |
| City bounds | Nominatim search | none: error |
| Address → point | NYC reserve-list name match first, then Nominatim | Photon, then two named NYC areas (Times Square, Lower East Side) |
| Point → address | Nominatim reverse | none: error |
| Walking legs (2–12 points, ≤ 100 km) | Valhalla | none: estimates stay |

The **reserve list** (`app/midtown-backup.ts`) holds 13 NYC places. Each one's
name, address and hours were compared with its official website on 2026-09-08
or 2026-09-09. A live source "fails" when it returns an HTTP error, times out,
or finds nothing. Only `/api/catalog` falls back to the reserve list.
`/api/geo` uses the same entries to resolve their exact names before calling
Nominatim.

User input reaches the Socrata query only through quoted literals. It reaches
Overpass only through the fixed selectors.

### Saved trip (`app/api/trip/route.ts`, `app/use-trip-save.ts`)

*   **Identity.** `GET` issues a random 32-byte key in an `HttpOnly`, `Secure`,
    `SameSite=Strict` `__Host-` cookie. The cookie's one-year lifetime is
    renewed on every read and save. The D1 row is keyed by the SHA-256 of the
    key, so the cookie value is never stored.
*   **Schema.** `trips(owner, state, revision, updated_at)`. `state` is the
    page's snapshot as JSON, `version: 1`. It contains the inputs in the table
    above, the start and end addresses and points, the fetched candidates, the
    chosen, pinned, skipped and completed stops, and the guide clock. It also
    contains the last position from "update position", if the traveller used
    it.
*   **Concurrency.** `PUT` sends the revision it last saw. A new row is
    inserted only for revision 0, and an update applies only when the stored
    revision matches. On a mismatch the server returns 409. The tab then stops
    saving and shows "the trip changed in another tab; reload".
*   **Limits.**
    *   The body may be at most 200 000 characters. A full day is well under
        100 KB.
    *   `PUT` requires a same-origin `Origin` header.
    *   Each client may create at most 20 new trips per hour.
    *   A trip not read or saved for 180 days is deleted by a sweep that runs
        on about 2% of saves.
*   **Client.** Saves 400 ms after the last change, and again when the page is
    hidden. It sends one request at a time, always with the newest snapshot.
*   **Format rule.** Any change to the shape of `state` bumps `version`. The
    client ignores a saved state with another version, so old trips reset
    instead of breaking.

### Curated NYC guides (`app/nyc`, `app/vinyl`, `app/sneakers`)

These are static TypeScript lists of stores. Each store has coordinates, weekly
hours and notes, and the hours were checked against the stores' own sites in
October 2026. Open or closed status uses the current New York time.
`vinyl/subway.ts` estimates journeys from a bundled station list. The map uses
Leaflet, loaded in the browser.

## Alternatives Considered

The repository records no rejected options. Each rationale below is inferred
from the code and needs the author's confirmation (Q1).

### Alternative A: Plan on the server

*   **Pros**: one implementation for any client.
*   **Cons**: every guide action would need a round trip on a mobile
    connection.
*   **Reason for Rejection**: inferred. The planner re-runs on every guide
    action and on every input change, and running it in the browser keeps that
    working with poor signal.

### Alternative B: A commercial places API (Google Places, Foursquare)

*   **Pros**: ratings, prices, photos, more reliable hours, a service level
    agreement.
*   **Cons**: cost per request, API keys, and terms that restrict caching and
    display.
*   **Reason for Rejection**: inferred. Open data costs nothing to query and
    covers any city. The price is missing hours and public servers with no
    guarantee of service.

### Alternative C: Browser-only storage (localStorage)

*   **Pros**: meets G7 as stated (one trip, one browser). It would need no
    cookie, no D1 table, no conflict handling, no retention rule and no
    storage abuse limits.
*   **Cons**: a trip would be lost when the browser clears site data. It would
    still need coordination between tabs.
*   **Reason for Rejection**: the code does not say why D1 was chosen. Unless
    the author names something D1 gives that G7 needs, this is a candidate to
    replace the server store (Q2).

### Alternative D: Optimal ordering (a travelling-salesman solver with time windows)

*   **Pros**: shorter walks and possibly more stops in the same window.
*   **Cons**: more code, and an order that is harder to explain.
*   **Reason for Rejection**: inferred. The greedy schedule with meal and
    deadline protection is predictable. No measurement compares the two.

## Risks & Mitigations

| Risk | Impact | Mitigation |
| :- | :- | :- |
| **Upstream usage policies.** One plan makes about 2 geocodes plus 1 per area, 1–3 catalog calls per interest (each up to 3 Overpass tries), and a few Valhalla batches. Nominatim allows 1 request per second per application. | A block by Nominatim or Overpass. The fallbacks then become the normal path. | Geocodes are sent one per second per traveller. Catalog calls run at most 3 at a time. Geocoding answers are cached at Cloudflare's edge for a day. Overpass and Photon search centres are rounded to about 100 m so that nearby travellers share the cache. **Accepted:** there is no app-wide throttle across travellers. If traffic grows, it would go in front of the upstream `fetch` calls in the route modules. |
| **Open proxies.** Anyone can call `/api/catalog`, `/api/geo` and `/api/walking`. | Worker cost, and upstream calls made under Roamwise's User-Agent. | Calls marked cross-site by the browser (`Sec-Fetch-Site`) are refused. Each client is limited per 10 minutes: catalog 300, geo 120, walking 120. Counts are kept in D1 under a hashed key. **Accepted:** a script can rotate IP addresses. |
| **Storage abuse.** | D1 fills and saving fails for everyone. | 200 KB cap, 20 new trips per client per hour, 180-day expiry. |
| **Stolen cookie.** | Someone else can read and overwrite that trip. | `HttpOnly`, `Secure`, `SameSite=Strict`. **Accepted:** there is no other control, and a trip holds no account data. |
| **Silent degradation.** | Fallbacks hide an outage. | Each catalog fallback writes a `catalog_fallback` line to the Worker log. **Accepted:** there are no alerts. |
| **Stale curated data.** | Wrong hours, or a store that has closed. | The reserve list and guides show their check dates and link to the official sites. **Accepted:** there is no recheck schedule (Q4). |
| **Rate limiting depends on D1.** | — | If D1 or the table is unavailable, requests are allowed, so a D1 outage cannot take the app down. |

### Caching

| What | Where | Key | Time |
| :- | :- | :- | :- |
| Catalog upstream answers (Socrata, Overpass, Photon) | Cloudflare fetch cache | Upstream URL, with centres rounded to ~100 m | 10 min |
| Geocoding answers (Nominatim, Photon) | Cloudflare fetch cache | Upstream URL | 1 day |
| Walking legs | Cloudflare fetch cache | Valhalla request | 1 day |
| `/api/catalog`, `/api/geo`, `/api/walking` responses | Browser only (`Cache-Control: public`) | Request URL | 5 min, 10 min, 1 day |
| `/api/trip` | Not cached (`no-store`) | — | — |

### Timeouts the traveller sees

*   A route search waits up to 26 s per request.
*   The catalog browser waits up to 35 s.
*   Other planner requests wait up to 50 s.
*   "I'm hungry" has no client timeout.

## Open Questions

*   **Q1.** Can the author confirm or replace the inferred rationales for
    Alternatives A, B and D?
*   **Q2.** Does D1 give something G7 needs (Alternative C)? If not, the server
    store, its cookie and its limits can be removed.
*   **Q3.** Is Swedish-only the intended audience?
*   **Q4.** Who re-checks the reserve list and the NYC guides, and how often?
*   **Q5.** Should the NYC guides stay in this deployment? They repeat three
    helpers from the planner: a distance function, a New York clock, and a
    weekly-hours model next to `opening.ts`. If they stay, they should reuse
    the planner's versions.
*   **Q6.** Should `app/page.tsx`, which holds about 60 state values and all
    guide actions, move its guide actions into a pure trip-state reducer? That
    reducer would also define the saved `state` shape.
*   **Q7.** The NYC reserve fallback is decided in two places. The Worker uses
    it on error, and the client retries with `reserve=1`. Should only the
    Worker decide?

## Additional Resources

*   [OpenStreetMap `opening_hours` specification](https://wiki.openstreetmap.org/wiki/Key:opening_hours). `app/opening.ts` supports weekday ranges and time ranges only.
*   [Nominatim usage policy](https://operations.osmfoundation.org/policies/nominatim/)
*   [Overpass API](https://wiki.openstreetmap.org/wiki/Overpass_API), [Photon](https://photon.komoot.io), [Valhalla](https://valhalla.github.io/valhalla/)
*   [Socrata query language (SoQL)](https://dev.socrata.com/docs/queries/)
*   EGM review reports: [`roamwise-review/`](./roamwise-review/consolidated_review_report.md)

## Future Improvements

*   When the day does not fit, drop the stop with the lowest score per minute
    of detour, instead of the last one in the list.
*   Replace the starter-template `README.md` with a project README that links
    to this design.
*   Delete the unused starter files `app/chatgpt-auth.ts`, `db/index.ts` and
    `examples/d1/`. Delete the tracked `.DS_Store` files and ignore them.
*   Commit `.openai/hosting.json` so the repository builds outside the hosting
    platform.

--------------------------------------------------------------------------------

## Detailed Implementation Plan

The app already exists. This section is a map of its source files for finding
your way in the code. It is not a specification to rebuild from. The only
changes are the ones listed under *Changes on this branch*.

### Source map

| Area | Files | Responsibility |
| :- | :- | :- |
| Planner page | `app/page.tsx`, `app/layout.tsx`, `app/globals.css`, `app/day-controls.tsx`, `app/catalog-browser.tsx`, `app/use-mobile-dialogs.ts` | Inputs, the planning pipeline, guide actions, dialogs, styles (including Leaflet's) |
| Pure planning | `app/planner.ts`, `app/meals.ts`, `app/day-preferences.ts`, `app/opening.ts`, `app/personal.ts`, `app/proximity.ts`, `app/trip-time.ts`, `app/walking.ts` | Scheduling, meals, timing windows, hours parsing, ranking, distances, local clock, walking-leg keys |
| Data | `app/catalog.ts`, `app/world-cities.ts`, `app/midtown-backup.ts` | Interest selectors, built-in cities, NYC reserve list |
| Client hooks | `app/use-trip-save.ts`, `app/use-walking-paths.ts`, `app/concurrency.ts` | Autosave, routed walking legs (in batches of up to 12 points; failed legs are retried only when the traveller taps retry), request queues |
| API | `app/api/catalog/route.ts`, `app/api/geo/route.ts`, `app/api/walking/route.ts`, `app/api/trip/route.ts`, `app/rate-limit.ts` | Adapters and fallbacks (see Data sources), saved trip, per-client limits |
| NYC guides | `app/nyc/{page,layout,guide,stores,install}.ts(x)`, `app/vinyl/{page,layout,stores,subway,subway-stations}.ts(x)`, `app/sneakers/{page,layout,stores}.ts(x)`, `public/nyc*` | Curated guides. All three layouts use the home-screen install data |
| Database | `db/schema.ts`, `db/trips.ts`, `drizzle/0000_past_pride.sql`, `drizzle/0001_rate_limits_and_trip_expiry.sql`, `drizzle/meta/*`, `drizzle.config.ts` | `trips` and `rate_limits` tables. `db/trips.ts` returns the raw D1 binding |
| Runtime and build | `worker/index.ts`, `vite.config.ts`, `build/sites-vite-plugin.ts`, `next.config.ts`, `package.json`, `.openai/hosting.json` (supplied by the host, not committed) | Worker entry with image optimisation; local D1 binding; copies migrations into `dist` |
| Scripts | `scripts/install-ci.sh`, `scripts/build-verified.sh`, `scripts/sites-env.sh` | Locked install (8 min limit). Build (3 min limit, set with `SITES_BUILD_TIMEOUT`; the build is killed when it is reached). A wrapper that moves `HOME`, the temp folder and the npm cache into `.sites-runtime/` |
| Tests | `tests/register-ts.mjs` and 15 `tests/*.test.mjs` files | `register-ts.mjs` resolves `.ts` imports and stubs `cloudflare:workers` with `globalThis.__testCloudflareEnv` |
| Unused starter files | `app/chatgpt-auth.ts`, `db/index.ts`, `examples/d1/**` | Not used by the app (see Future Improvements) |

### Changes on this branch

| File | Change | Why |
| :- | :- | :- |
| `app/concurrency.ts` | Create | A request queue with a concurrency limit and a minimum gap between starts |
| `app/page.tsx` | Modify | Send geocodes one per second and catalog calls at most 3 at a time |
| `app/rate-limit.ts` | Create | Per-client fixed-window counts in D1, a cross-site check, and 429/403 responses |
| `app/api/{catalog,geo,walking}/route.ts` | Modify | Guard each route. Cache geocoding for a day. Round search centres. Log fallbacks |
| `app/api/trip/route.ts` | Modify | 200 KB cap, creation limit, 180-day expiry, reads refresh `updated_at` |
| `db/schema.ts`, `drizzle/0001_*.sql`, `drizzle/meta/*` | Modify / Create | `rate_limits` table, indexes on `updated_at` and `expires_at` |
| `package.json` | Modify | `npm test` runs every suite with the TypeScript loader |
| `tests/{concurrency,rate-limit}.test.mjs`, `tests/{trip-api,catalog-api}.test.mjs` | Create / Modify | Cover the limits and the expiry sweep |

This is a single phase. The migration `0001` must be applied to the production
D1 database. Until it is, rate limiting does nothing (it allows every request)
and the expiry sweep runs without its index.

### Verification Plan

*   **Prerequisites**: Node 22.18 or later, because the tests use
    `module.registerHooks` and load `.ts` files directly. Linux with `flock`,
    GNU `timeout`, `curl` and `sha256sum`. A `.openai/hosting.json` file
    containing `{"d1":"DB"}`.
*   **Install**: `npm run install:ci`
*   **Build**: `npm run build`
*   **Tests**: `npm test`, which builds and then runs
    `node --import ./tests/register-ts.mjs --test tests/*.test.mjs`. Expected
    result on this branch: 67 tests, all passing.
*   **Lint**: `npm run lint`. It reports 30 problems, all in code that predates
    this branch. This branch adds none.
*   **Coverage**: no target is set. This is a deliberate choice for an app of
    this size.
*   **CUJ coverage**:
    *   CUJ 1: `day-route`, `williamsburg-day`, `world`
    *   CUJ 2: `planner`
    *   CUJ 3: no direct test; meal assignment is covered by `meal-recovery`
    *   CUJ 4: `suggestion-recovery`, `corridor-recovery`, `geo-recovery`, `catalog-api`
    *   CUJ 5: `rendered-html` (rendering only)
    *   Limits: `rate-limit`, `trip-api`, `concurrency`
*   **Manual check**: run `npm run dev` and plan CUJ 1 for New York. Then block
    `overpass.private.coffee` and `overpass-api.de`, for example in the hosts
    file, and plan again. Expect the Photon warning "Den fullständiga
    kartsökningen svarade inte…" (the full map search did not answer). Reload
    the page and check that the same stops come back.

*Drafted with EGM*
