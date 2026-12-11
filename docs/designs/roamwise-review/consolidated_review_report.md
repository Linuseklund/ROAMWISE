# Consolidated EGM Review: Roamwise

*   **Target:** [`docs/designs/roamwise.md`](../roamwise.md)
*   **Mode:** uninterrupted. Stages 5 → 6 → 7 → 8 → 9 ran in order, single pass, with no checkpoints.
*   **Reviewers:** fresh-context Goldfish subagents. Each read only the target, its persona and its standard. Some also read the code to check claims.
*   **Stage reports:**
    *   [Stage 5: zoom out](./zoom_out_report.md)
    *   [Stage 6: comprehension](./comprehension_report.md)
    *   [Stage 7: critic](./critic_report.md)
    *   [Stage 8: intermediate zoom out](./intermediate_zoom_out_report.md)
    *   [Stage 9: implementation readiness](./implementation_readiness_report.md)
*   **Date:** 2026-12-11

## Result

| Stage | 🔴 | 🟡 | 🟢 |
| :- | -: | -: | -: |
| 5. Zoom out + inventive catalyst | 0 | 9 | 7 |
| 6. Comprehension | 0 | 7 | 9 |
| 7. Critic (design, structural, style) | 0 | 15 | 20 |
| 8. Intermediate zoom out | 0 | 6 | 5 |
| 9. Implementation readiness (readiness, codebase, style) | 3 | 14 | 20 |

Remediation followed the Stage 8 guidance:

*   Values the traveller sees go in one inputs table. Internal tuning constants are described in words and point to their modules.
*   Infrastructure that the evidence does not yet justify is recorded as an accepted risk rather than built.
*   The doc should not grow much. It went from 463 to 529 lines: the inputs, risks and caching tables replaced scattered prose and the file inventory.

The author asked for the app defects as well as the document to be fixed. The code fixes are in commit `0d9fb20`.

## Prioritised action items

Status: **Doc** = fixed in the design document. **Code** = fixed in the app, with tests. **Accepted** = recorded as an accepted risk in the doc. **Open** = listed as an open question for the author. **Rejected** = not applied; reason given.

### 🔴 Blockers

| ID | Item | Citation | Status |
| :- | :- | :- | :- |
| A1 | The build fails because `.openai/hosting.json` is not committed. | `roamwise.md` › Verification Plan: "`npm run build` (bounded vinext build)" | **Doc**: listed under prerequisites with its contents, and marked as supplied by the host. Committing the file is a Future Improvement: the hosting platform injects it, so the author should decide. |
| A2 | The documented test command fails without the TypeScript loader. The minimum Node version is not stated. | › Verification Plan: "`node --test tests/*.test.mjs`" | **Code + Doc**: `npm test` now runs every suite with `--import ./tests/register-ts.mjs` (67 pass). Node 22.18 or later is stated. |
| A3 | `/api/geo` uses `reservePlaces`, not `backupResults`, and uses it before calling Nominatim, not on failure. | › item 6: "`backupResults()` used by `/api/catalog` and `/api/geo` when live sources fail" | **Doc**: corrected in Data sources. |

### 🟡 Major

| ID | Item | Raw findings | Citation | Status |
| :- | :- | :- | :- | :- |
| A4 | One plan breaks Nominatim's 1 req/s policy and fires up to 24 parallel catalog calls. | D1, Z3, I1, F2 | › Q2: "no rate limiting and no shared cache" | **Code**: geocodes go one per second and catalog calls at most 3 at a time; geocoding is edge-cached for a day; search centres are rounded for cache sharing. **Accepted**: no app-wide throttle across travellers. **Rejected**: Durable Object gateway, geohash cache, pre-warming (F2: premature). |
| A5 | The proxy routes are open to anyone. | D4, F5 | › Components: "/api/catalog … /api/walking" | **Code**: cross-site browser calls are refused, plus per-client limits counted in D1. **Accepted**: IP rotation. **Rejected**: Turnstile (F5). |
| A6 | Storage abuse: unlimited 500 KB trips, never deleted. | D3, S2, Q3, F5 | › Saved trip: "Body ≤ 500 000 characters"; › NFR: "Trips are never deleted" | **Code**: 200 KB cap, 20 new trips per client per hour, 180-day expiry with an index; reads keep a trip alive. **Doc**: the cookie lifetime is now described as renewed on use. |
| A7 | No Risks & Mitigations section; named risks had no mitigation. | S1, S2, D6, I3 | › Non-Functional Requirements | **Doc**: a Risks & Mitigations table with an impact and a mitigation or acceptance for each risk. **Code**: catalog fallbacks are logged. **Rejected**: circuit breakers and alerting (F2, F5). |
| A8 | The caching claims overstated what is cached. | D2 | › NFR: "Catalogue and geo responses are cached publicly" | **Doc**: a caching table giving location, key and time for each item. |
| A9 | The traveller's inputs were never introduced. | C1, C2, C9, C11, T7, T8 | › Overview; › Planning pipeline step 3 | **Doc**: a Traveller inputs table with values, English glosses and defaults; styles described. |
| A10 | Pinning, guide actions, visit states and the source of the current position were undefined. | C3, C4, C5, D7, D9 | › CUJ 2: "pinned"; › G5 | **Doc**: a Pinning and guide states section, including tips. |
| A11 | The time zone for cities outside the built-in list was unexplained. | C6 | › G4 | **Doc**: the inputs table gives the rule (built-in city, then nearest built-in city within 400 km, then the browser's zone). |
| A12 | Catalog browsing and the route-search mode were missing. | C7 | › step 2 | **Doc**: mentioned under priority places and the Data sources table. |
| A13 | No browser-only storage alternative was considered. | D5a, F1 | › Alternatives Considered | **Doc**: Alternative C added. **Open**: Q2 asks what D1 gives that G7 needs. |
| A14 | The inferred rationales rested on unmeasured claims. | D5b, T4, Z8 | › Alternative A: "re-plans many times per minute" | **Doc**: the claims are softened and measurement is noted as missing. **Open**: Q1. |
| A15 | The goals overstated the code (G3 open restaurant, G6 fallbacks, privacy fields). | T1, T2, T3, T5 | › G3, G6; › NFR Security | **Doc**: G3 and G6 recalibrated; the saved fields are listed. |
| A16 | The file map was incomplete and too thin to rebuild from; the "Keep" list was an inventory, not a plan. | Z5, M2, M5, R1, R2, Y1, Y2, F6 | › Detailed Implementation Plan: "maps every source file" | **Doc**: replaced with a source map table (complete, unused starter files named) and a *Changes on this branch* table. The "re-create" claim is dropped. |
| A17 | `/api/geo` and `/api/walking` were not described. | M1 | › item 7 | **Doc**: rows in the Data sources table. |
| A18 | Test infrastructure, build prerequisites and "bounded" were undocumented. | M3, M4, Y3, N4 | › items 11, 12 | **Doc**: source map rows and Verification prerequisites. |
| A19 | The verification plan had no expected results or cases. | M6, R3, R6, Y4 | › Verification Plan | **Doc**: expected 67 passing, CUJ-to-suite map, coverage decision, a manual check with exact hosts and warning text. |
| A20 | The NYC guides' scope and their duplicated helpers. | Z1 | › Curated NYC guides | **Open**: Q5. |
| A21 | The reserve fallback is decided in two places. | Z2 | › step 2 | **Open**: Q7. A code change would alter user-visible fallback behaviour, so it is left for the author. |
| A22 | `page.tsx` holds all state and guide actions. | Z4 | › Q4 | **Open**: Q6, with the reducer option stated. |
| A23 | The README is still the starter template. | Z6 | › Additional Resources | **Doc**: Future Improvement. The README is not rewritten here. |
| A24 | Heading hierarchy, missing URLs, section names. | S3, S4, S5, S6 | › Additional Resources | **Doc**: promoted to H2, URLs added, standard names used, Open Questions moved after the design. |
| A25 | A 409 conflict silently stops saving. | I2, F4 | › Saved trip: "stops saving until reload" | **Doc**: the existing message "changed in another tab; reload" is documented. **Rejected**: leader election and merge (F4). |
| A26 | "Hand-checked" was unverifiable. | Y5 | › item 6 | **Doc**: says what was compared, against what, and when. |

### 🟢 Nit

| ID | Items | Status |
| :- | :- | :- |
| A27 | 24³ was wrong; the correct count is 12 144 (T13, D11) | **Doc** |
| A28 | Timeout list incomplete (D8) | **Doc**: the timeouts the traveller sees, including "I'm hungry" with none |
| A29 | CUJ 5 "offline-style" (S10, T6, C15, F10) | **Doc**: retitled. A service worker was not added. |
| A30 | Format rule for the saved state (D10, I4) | **Doc**: "any shape change bumps `version`". **Rejected**: versioned upgraders. |
| A31 | Diagram missing D1; horizontal rules; label styles (S7, S8, S9) | **Doc** |
| A32 | Terms: catalog/catalogue, user/traveller, interest labels, transit mode names (T8, T9, C9, C11) | **Doc** |
| A33 | Transit formula, "meal ordering", "midpoint" (C10, C12, T12) | **Doc**: described in words; constants point to `planner.ts` (F3 rule). |
| A34 | Acronyms and mirror order (C13, C14) | **Doc** |
| A35 | Unused starter code, `.DS_Store` (Z7) | **Doc**: Future Improvement. The files were not deleted, to keep this change focused on the review. |
| A36 | Install metadata, retry wording, test list, globs, single phase, duplicate provenance (N1, N2, N3, R5, R7, Y6–Y14) | **Doc** |
| A37 | Drop stops by value, not position (I5) | **Doc**: Future Improvement. **Rejected**: 2-opt pass (F4). |
| A38 | Scheduled recheck of curated data (I6) | **Rejected** as a job (F4). **Open**: Q4 (owner and cadence). |
| A39 | Hard-coded NYC geocoding shortcuts (F7) | **Doc**: Data sources row. |

## Traceability matrix

| Raw finding | → | Item |
| :- | :- | :- |
| Z1 / Z2 / Z3 / Z4 / Z5 / Z6 / Z7 / Z8 / Z9 / Z10 | → | A20 / A21 / A4 / A22 / A16 / A23 / A35 / A14 / A2 / (kept as is) |
| I1 / I2 / I3 / I4 / I5 / I6 | → | A4 / A25 / A7 / A30 / A37 / A38 |
| C1, C2, C9, C11 / C3, C4, C5 / C6 / C7 / C8 / C10, C12 / C13, C14 / C15 / C16 | → | A9 / A10 / A11 / A12 / A3 / A33 / A34 / A29 / A18 |
| D1 / D2 / D3 / D4 / D5 / D6 / D7 / D8 / D9 / D10 / D11 | → | A4 / A8 / A6 / A5 / A13, A14 / A7 / A10 / A28 / A10, A39 / A30 / A27 |
| S1, S2 / S3–S6 / S7–S9 / S10 | → | A7 / A24 / A31 / A29 |
| T1, T2, T3, T5 / T4 / T6 / T7–T12 / T13 / T14 | → | A15 / A14 / A29 / A32, A33, A9 / A27 / A24 |
| F1 / F2 / F3 / F4 / F5 / F6 / F7 / F8–F11 | → | A13 / A4 / A33 / A25, A30, A37, A38 / A5, A6, A7 / A16 / A39 / A24, A34, A29, A27 |
| B1 / B2 / B3 / M1 / M2, M5 / M3, M4 / M6 / N1–N4 | → | A1 / A2 / A3 / A17 / A16 / A18 / A19 / A36, A18 |
| R1, R2 / R3, R6 / R4 / R5, R7 | → | A16 / A19 / A3 / A36 |
| Y1, Y2 / Y3 / Y4 / Y5 / Y6–Y14 | → | A16 / A18 / A19 / A26 / A36 |

## Not re-reviewed

The revised document has not been through a second Goldfish pass. EGM allows at most one re-audit per stage. Running Stages 7 and 9 again on the revised doc would check the fixes from a fresh context.
