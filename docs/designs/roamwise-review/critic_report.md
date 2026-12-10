# Stage 7: Critic Review

*   **Target:** `docs/designs/roamwise.md`, FeatureRange (lines 1–361)
*   **GoldfishContext:** none
*   **Mode:** uninterrupted, single pass
*   **Reviewers:**
    *   `egm-design`, using `feature-spec-standard`
    *   `egm-structural`, using `feature-spec-standard`
    *   `egm-style`, with no standard
*   **Date:** 2026-12-10

## Design critic

No Blockers, 6 Majors, 5 Nits. The design critic checked several claims against the code and confirmed them: the trip cookie and revision handling, the catalogue limits and fallbacks, and the planner buffer.

| # | Severity | Scope | Finding | Recommendation |
| :- | :- | :- | :- | :- |
| D1 | 🟡 Major | Q2; NFR Performance; pipeline step 2 | A single plan already breaks Nominatim's 1 req/s limit. Start/end and every area preference are geocoded in parallel. The plan also fires up to 8 interests × 3 centres = 24 concurrent catalogue calls, each hitting the same first Overpass mirror. The app itself causes the "overloaded" upstream. | Add a risk entry with the request count per plan and what happens if the app is blocked. Then mitigate (concurrency cap or queue, a keyed or self-hosted provider, a shared cache) or accept the risk explicitly. |
| D2 | 🟡 Major | NFR Security; Q2 | The caching claims overstate what happens. `Cache-Control: public` on Worker responses is not stored at the edge. `/api/geo` sends Nominatim fetches with no `cf` cache. The catalogue cache key contains exact coordinates. The walking route's 86 400 s cache and 25 s timeout are not mentioned. | State what is cached, where, with which key and for how long. |
| D3 | 🟡 Major | Saved trip; NFR Security | Storage can be abused. Any caller gets a key. PUT accepts 500 KB per owner, checked only by an `Origin` header that scripts can forge. There is no rate limit or expiry, so about 20 000 rows fill D1's 10 GB and saves then fail for everyone. The cookie's one-year Max-Age is renewed on every GET and PUT, so "lives one year" is misleading. | Add the risk with mitigations: a lower cap, rate limiting, a TTL sweep and a size alert. Correct the cookie lifetime. |
| D4 | 🟡 Major | Components | `/api/catalog`, `/api/geo` and `/api/walking` are open GET proxies to the upstream services, sent under Roamwise's User-Agent. | State the risk and mitigate it (rate limit, Turnstile, same-origin check) or accept it with a cost ceiling. |
| D5 | 🟡 Major | Alternatives | (a) Browser-only persistence (localStorage) is missing as an alternative, although it matches "one trip, one browser, no account". (b) The inferred rationales rest on unsupported quantitative claims. | Add the localStorage-versus-D1 alternative. Have the author confirm the rationales. Measure or soften the Alternative D claim. |
| D6 | 🟡 Major | Risks; G6; Q6 | There is no observability. The operator cannot see when the app falls back, so a block would go unnoticed. Staleness of the curated lists has no signal. | Add an operations subsection: fallback and error counts per upstream, an alert, and a review cadence for the curated lists. |
| D7 | 🟢 Nit | CUJ 3; step 6 | The "I'm hungry" feasibility trial does not pin meals, but the live plan does, so the trial can accept a restaurant that the live plan then finds infeasible. Step 6 also never says that meals are always pinned. | State that meals are pinned. Note or fix the mismatch. |
| D8 | 🟢 Nit | NFR Performance | The timeout list is incomplete: catalogue browser 35 s, "I'm hungry" with no timeout, and the DOHMH and walking upstream timeouts. | List the actual budgets. |
| D9 | 🟢 Nit | Overview; CUJs | The gap-filling "tips" feature and the hard-coded NYC geocoding shortcuts are undocumented. | Add a note for each. |
| D10 | 🟢 Nit | Rollout & Rollback | The reset only works if `version` is bumped, and rolling back over newer v1 state is not covered. | State that every change to the state shape bumps `version`. |
| D11 | 🟢 Nit | NFR Performance | The assignment count is really 24·23·22 = 12 144, and it re-runs on every re-plan. | Correct the number. |

## Structural

No Blockers, 4 Majors, 6 Nits. Verdict: Revise.

| # | Severity | Scope | Finding |
| :- | :- | :- | :- |
| S1 | 🟡 Major | Whole scope | There is no "Risks & Mitigations" section. Risks are scattered across NFR bullets and Q2. |
| S2 | 🟡 Major | NFR Security; Q2 | Named risks (cookie theft, no retention limit, upstream rate policy) have no mitigation and no "accepted" decision. |
| S3 | 🟡 Major | "Additional Resources", "Future Improvements" | These H3 headings sit under the NFR H2 in the outline. |
| S4 | 🟡 Major | Additional Resources; Q2 | External references (the OSM opening_hours spec, NYC Open Data, the Nominatim policy) have no URLs. |
| S5 | 🟢 Nit | "The Problem", "Technical Plan (Architecture)" | These do not use the standard's names ("Problem Statement", "Proposed Architecture"). |
| S6 | 🟢 Nit | Open Questions | The section comes before the architecture it refers to. |
| S7 | 🟢 Nit | Horizontal rules | Rules are used inconsistently. |
| S8 | 🟢 Nit | Goals, Saved trip, Future Improvements | Bold lead-in labels are styled inconsistently. |
| S9 | 🟢 Nit | Components diagram | D1 has no connector stem. |
| S10 | 🟢 Nit | CUJ 5 title | "Offline-style" overstates what the journey supports. |

## Style

No Blockers, 5 Majors, 9 Nits.

| # | Severity | Scope | Finding | Fix |
| :- | :- | :- | :- | :- |
| T1 | 🟡 Major | G3 | The goal promises an open restaurant, but the code only prefers one when scoring. | Calibrate the goal to "preferred open; unknown hours are allowed and labelled". |
| T2 | 🟡 Major | G6; NFR Performance | The text says every source has a fallback, but city bounds and reverse geocoding have none. | Name which sources fall back and which return an error. |
| T3 | 🟡 Major | NFR Privacy | "Addresses, times, chosen places" does not match "the whole client snapshot". Addresses can be personal data. | List the fields that are saved. |
| T4 | 🟡 Major | Alternatives A, D | "Many times per minute", "cheap enough", "slower" and "fast" are unmeasured. | Use "re-plans on each guide action" and drop the adjectives. |
| T5 | 🟡 Major | NFR Performance | "Often slow or overloaded" has no evidence behind it. | State "no SLA; 1 req/s" plus the timeouts that bound the impact. |
| T6 | 🟢 Nit | CUJ 5 | "Offline-style" is vague. | Retitle the CUJ. |
| T7 | 🟢 Nit | Several | Swedish labels are not glossed, and "mixed" and "Promenad + lokaltrafik" are two names for one mode. | Gloss each label once and use one name. |
| T8 | 🟢 Nit | Overview vs CUJ 1; Problem | Interest names differ between sections, and the text switches between "user" and "traveller". | Use one term for each. |
| T9 | 🟢 Nit | Data sources; NFR | "catalogue" and "catalog" are both used. | Use "catalog". |
| T10 | 🟢 Nit | Overview; CUJ 1; Components | "Real", "thin adapters". | Use precise terms. |
| T11 | 🟢 Nit | G4; step 3; Q4 | "About" is used where exact values are known. | Give exact values. |
| T12 | 🟢 Nit | Step 7 | The transit formula has no units. | Write the formula with units. |
| T13 | 🟢 Nit | NFR | 24³ is 13 824, and the true maximum is 12 144. | Correct the number. |
| T14 | 🟢 Nit | Headings; Alternative C | The H3 headings have no H2 parent. "Covers the main case" is unbacked. | Promote the headings; write "covers CUJs 1–4". |
