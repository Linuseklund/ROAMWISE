# Stage 6: Comprehension Test

*   **Target:** `docs/designs/roamwise.md`. FeatureRange is lines 1–361; DetailedRange is lines 362–463.
*   **Reviewer:** `egm-comprehension`. No document standard and no GoldfishContext.
*   **Date:** 2026-12-10

## What this proposes

The document proposes no change. It is an as-built record of Roamwise at commit `7987a73`. Roamwise is a Swedish-language, mobile-first web app. A traveller enters a city, start and end addresses, a date, a time window and some interests, and the app returns a timed walking itinerary of real places from open map data. The itinerary respects opening hours, meal times and the end time, and a "guide" mode can re-plan it during the day. The same deployment also serves three static, hand-curated New York store guides (`/vinyl`, `/sneakers`, `/nyc`). Where the code does not record why a choice was made, the document marks the reasoning as inferred and lists it under Open Questions.

## How the existing system works, per this document

One Cloudflare Worker, built with vinext, serves a React client and four thin API routes:

*   `/api/catalog` returns places.
*   `/api/geo` geocodes addresses.
*   `/api/walking` returns walking legs from Valhalla.
*   `/api/trip` saves the trip to D1.

The catalog and geo routes call public OpenStreetMap-family services and NYC Open Data. If those fail, they fall back to Photon and then to a curated NYC reserve list.

All planning runs in the browser:

1.  Geocode the start and end points.
2.  Fetch candidate places within 3 km of the start, the midpoint and the end.
3.  Rank them with a simple score built from distance, known hours, website and the fame/chain flags.
4.  Assign restaurants to meals by trying every combination.
5.  Apply the before-lunch and after-lunch windows.
6.  Build the schedule greedily, nearest place first.
7.  If the walk to the end plus a 15-minute buffer runs past the end time, drop unpinned stops, `extra` stops first.

Each browser has one trip, identified by a hashed `__Host-` cookie. The trip is autosaved 400 ms after the last change, and each save carries a revision number so that a stale save is rejected.

## Findings

No Blockers. Every section could be paraphrased.

| # | Severity | Scope | Finding |
| :- | :- | :- | :- |
| C1 | 🟡 Major | Overview; CUJ 1; Pipeline steps 1, 4, 5, 7 | The input model is incomplete. Style, tempo, transport mode, food preferences, area preferences, meal times and "Låst tid", activity windows, hand-picked places and the first stop are all used but never introduced with their values and defaults. In CUJ 1 the reader cannot tell where lunch at 12:30 comes from or why there is no dinner. |
| C2 | 🟡 Major | Pipeline step 3; CUJ 1 | The styles are never listed, and how each one shifts the score is undefined. "Blandat" is not translated. |
| C3 | 🟡 Major | CUJ 2; CUJ 3; Pipeline step 6 | "Pinned" is never defined. The reader cannot tell what pins a stop, or whether meals stay because they are pinned or because of a separate rule. |
| C4 | 🟡 Major | G5; CUJ 2; CUJ 3; Plan item 2 | Guide actions and visit states are only partly described. Missing: what arrive, complete and swap do, what the visit states are, and what happens when the trip is not today. `findTips` and the taxi and booking dialogs appear only in the file map. |
| C5 | 🟡 Major | G5; CUJ 3 | The source of "current position" (GPS or last stop) and the behaviour when location permission is denied are not stated. |
| C6 | 🟡 Major | G4; Data sources table | The time zone for a city outside the ~120 known ones is not explained. It is also not stated what "city bounds" are for, or which flow fails when the Nominatim lookup errors. |
| C7 | 🟡 Major | Pipeline step 2; Data sources; Plan item 8 | Catalogue browsing and picking is a user feature that no CUJ or overview mentions. The difference between `purpose=route` and browsing requests is not explained. |
| C8 | 🟢 Nit | CUJ 4; table; step 2; Q6; item 6 | The reserve list has four names. Its use by `/api/geo` is missing from the Technical Plan. |
| C9 | 🟢 Nit | Non-Goals; step 7; CUJ 1 | It is unclear whether "mixed" and "Promenad + lokaltrafik" are the same mode. |
| C10 | 🟢 Nit | Pipeline step 7 | The units and grouping in the transit formula are ambiguous. It needs a worked example. |
| C11 | 🟢 Nit | Overview vs CUJ 1 | Interest labels differ ("food" vs "Restaurants"). |
| C12 | 🟢 Nit | Steps 1, 2, 6 | "Meal ordering" and "midpoint" are undefined. It is unclear which stop an area preference applies to. |
| C13 | 🟢 Nit | Diagram; table | SODA, DOHMH and SoQL are not expanded, and the dataset has no URL. "One row per business ID, paged, or ranked…" is hard to parse. |
| C14 | 🟢 Nit | Table; CUJ 4 | It is not stated whether mirrors are tried one after another or in parallel. |
| C15 | 🟢 Nit | CUJ 5 | "Offline-style" overstates what works offline: there are no tiles or service worker described. |
| C16 | 🟢 Nit | Plan item 11; Verification | "Bounded" and "local binding simulation" are unexplained. `build/sites-vite-plugin.ts` is not mapped to a role. |

Reviewer summary: the architecture, data flow, saved trip and scheduler connect. The weakness is the user-facing model, which uses inputs, styles, pinning, guide actions, the position source, time zones and catalogue browsing without introducing them.
