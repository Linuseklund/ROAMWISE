# Stage 5: Initial Zoom Out Review

*   **Target:** `docs/designs/roamwise.md` (lines 1–463, full file)
*   **GoldfishContext:** none
*   **Reviewers:** `egm-zoom-out` (standard `zoom-out-standard`), `egm-inventive-catalyst` (Mode: REVIEW)
*   **Date:** 2026-12-10

## Zoom Out (Skeptical Architect)

Context sufficiency passes. Verdict: no Blockers, 6 Majors, 4 Nits. Revise before approval.

| # | Severity | Scope | Finding | Ask |
| :- | :- | :- | :- | :- |
| Z1 | 🟡 Major | Overview; "Curated NYC guides"; CUJ 5; Plan item 9 | The `/nyc`, `/vinyl`, `/sneakers` guides are a second product with no stated link to the planner goals G1–G7. They duplicate planner helpers: their own haversine (`app/vinyl/subway.ts`), `newYorkNow()` alongside `localClock()` (`app/trip-time.ts`), and a second opening-hours model (`WeekHours`) alongside `opening.ts`. | State why the guides are in scope and record the shared helpers, or put them out of scope. |
| Z2 | 🟡 Major | Pipeline step 2; Data sources table | The NYC reserve fallback is decided in two places: in the Worker's `catch` (`backupResults`) and by the client retrying with `reserve=1`. | Give the fallback one owner (the Worker, per G6) and drop the `reserve=1` client contract. |
| Z3 | 🟡 Major | Q2; Data sources; NFR Performance | Upstream fan-out is not quantified (interests × 3 centres × up to 2 mirrors + geocoding + Valhalla, repeated per guide action). A block by Nominatim/Overpass is a dead end. | State calls per plan and per action, name the seam where throttling or caching goes, and state the response to a block. |
| Z4 | 🟡 Major | Components; Q4; Future Improvements | All re-planning logic for G5 lives in the 700-line `app/page.tsx`. The saved snapshot is assembled from component internals, so the D1 format is tied to the view. | Take a position: accept it, or move guide actions into a pure reducer that also defines the saved shape. |
| Z5 | 🟡 Major | Pipeline steps 3 and 7; Detailed Implementation Plan | Tuning constants and handler names in high-level sections go stale. The "Keep" file list is an inventory, not a plan. | Describe signals and purpose, point to modules for constants, and replace the file list with one responsibilities table. |
| Z6 | 🟡 Major | Additional Resources; Future Improvements | The README is still the starter template, so there is nothing to align the inferred principles against. | The author confirms Alternatives A–D. Make the README replacement a precondition. |
| Z7 | 🟢 Nit | Alternative C; Non-Goals; Plan item 10 | Unused `chatgpt-auth.ts` and Drizzle client are kept "for later" (YAGNI). | Delete them or justify them. |
| Z8 | 🟢 Nit | Alternative A | "re-plans many times per minute" is unsupported; guide actions are taps. | Use the no-round-trip / poor-signal reason instead. |
| Z9 | 🟢 Nit | Q1; Verification Plan | `npm test` runs one file while the plan runs `tests/*.test.mjs`. | Fix the script and drop Q1. |
| Z10 | 🟢 Nit (positive) | Pipeline step 4; Alternative D | The brute-force meal search, the greedy scheduler and the client-side planner are appropriately simple. | Keep them. |

## Inventive Catalyst (Mode: REVIEW)

False compromises detected. The reviewer spot-checked `app/api/trip/route.ts`, `app/use-trip-save.ts` and the `cf.cacheTtl` settings. They match the document.

| # | Severity | Scope | False compromise | Proposed resolution | Secondary liabilities |
| :- | :- | :- | :- | :- | :- |
| I1 | 🟡 Major | Q2; NFR Performance; Alternative B | "Free to run" is treated as incompatible with "reliable". The URL-keyed `cf.cacheTtl` cache barely hits because URLs contain coordinates. | Stale-while-revalidate place cache keyed by city + category + coarse geohash cell, plus a single rate-limiting gateway (for example a Durable Object) that merges identical in-flight requests. Pre-warm the ~120 known cities. | Stale hours; storage and eviction; an extra hop and a point of contention; refresh code to maintain. |
| I2 | 🟡 Major | Saved trip → Concurrency | On a 409 the tab silently stops saving until reload, which undermines G7, and the reload discards that tab's state. | Treat a 409 as a sync signal: GET the latest version, then apply a policy or prompt, and re-PUT. Or prevent conflicts with BroadcastChannel / Web Locks leader election. | More client code; last-writer-wins can overwrite; browser support differs. |
| I3 | 🟡 Major | Data sources; CUJ 4; NFR timeouts | The fixed, stateless fallback chain makes every user wait out every timeout while Overpass is down. | A circuit breaker per upstream with shared short-lived state; adaptive mirror order and timeouts. | Coordination storage; breaker flapping; harder to reproduce which source was used (log it). |
| I4 | 🟢 Nit | Rollout & Rollback | A format change wipes every saved trip, including one mid-day. | Versioned read-time upgraders, with reset as the fallback. | Upgrader code accumulates; a buggy upgrader can corrupt trips. |
| I5 | 🟢 Nit | Alternative D; Pipeline step 6 | Greedy vs full TSP is presented as the only choice. Trimming drops by position, not by value. | A bounded 2-opt/or-opt pass that never makes the result worse; drop the extra stop with the lowest score per detour minute. | Device-dependent results under a time budget; stops the user has seen may be reordered. |
| I6 | 🟢 Nit | Q6; Curated NYC guides | Curated lists only stay correct with manual checks. | A scheduled reconciliation against OSM that flags differences, plus a "last verified" date per entry. | Extra Overpass load; false positives; another job to own. |

Not raised: Q1, Q3, Q4. They are already acknowledged in the document.
