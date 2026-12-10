# Stage 8: Intermediate Zoom Out Review

*   **Target:** `docs/designs/roamwise.md` (full file, unchanged since Stage 5)
*   **GoldfishContext:** `zoom_out_report.md`. The reviewer also audited `comprehension_report.md` and `critic_report.md`.
*   **Reviewer:** `egm-zoom-out` (standard `zoom-out-standard`)
*   **Date:** 2026-12-10

Context sufficiency passes. Verdict: no Blockers, 6 Majors, 5 Nits. Revise before approval.

The design is still simple. The main risk now comes from remediation: Stages 5–7 together ask for 67 additions. If every one is applied, this as-built record turns into a copy of the code.

## Stage 5 re-check

*   **Still hold:** Z1 (guides scope; duplicated helpers confirmed) and Z2 (the fallback is owned in two places). Z4 and Z6–Z10 are unchanged.
*   **Merged:** Z3 is merged with D1.
*   **Conflicts:** Z5 conflicts with Stage 6/7 requests (see F3).

## Findings

| # | Severity | Scope | Finding | Ask |
| :- | :- | :- | :- | :- |
| F1 | 🟡 Major | Alternatives; Saved trip; Q3; NFR Security | D5(a) should go further. A store in localStorage meets G7 ("one trip per browser", no cross-device) and would remove D1, the cookie, the 409 protocol, the abuse surface (D3), the retention question (Q3) and the cookie-theft risk. | Add the alternative. The author states what D1 gives that localStorage does not, or marks it for removal. Do not add D3 rate limiting or alerts before that decision. |
| F2 | 🟡 Major | Q2; step 2; NFR Performance | D1/Z3 are proportionate if kept small: state the calls per plan and per action, accept the block risk, add a client concurrency cap, and send Nominatim geocodes one at a time (at most 1 req/s is policy, not optimisation). Reject queues, self-hosting, the I1 Durable Object gateway, the geohash cache with pre-warming, and the I3 circuit breakers. | Name the seam where caching and throttling would go, without designing it. |
| F3 | 🟡 Major | Steps 3, 7; G4; Q4 | Remediation directions conflict: Z5 says remove constants, while C10/T12/T11/D8/C2 ask for more detail. | Rule: user-facing contract values (inputs, defaults, meal window, 15-min buffer, 3 km radius) go once, in one table. Internal tuning is described in words with module pointers. List only the timeouts the user sees. |
| F4 | 🟡 Major | Stage 5 I1–I6 | Reject I1 and I3 (see F2). I2: reject leader election and merging; show a "changed in another tab, reload" message instead. I4: reject; use the D10 version-bump rule. I5: reject; at most a Future Improvement to drop stops by value. I6: reject the job; add a "last verified" date and an owner/cadence. | Carry only the reduced forms forward. |
| F5 | 🟡 Major | NFR; D3; D4; D6 | Proportionate: per-request source logging; correct the caching claims (D2); correct the cookie lifetime, lower the body cap and expire trips (D3); a cheap same-origin check on the proxy routes (D4). Over-sized: D6 counters and alerting, D3 rate limiting and size alert, D4 Turnstile. | Record the over-sized items as accepted risks with a revisit trigger. |
| F6 | 🟡 Major | Whole doc | The volume of remediation (16 + 35 + 16 requested additions) is too high. | Keep the doc no longer than it is now. New content is limited to: an inputs table, one paragraph on pinning and guide states, one consolidated Risks section, and the localStorage alternative. Pay for it by shrinking the file inventory to a responsibilities table (Z5). |
| F7 | 🟢 Nit | Plan item 6; D9; C8 | The hard-coded NYC geocoding shortcuts (including a literal `'red rooster'` alias) are a local workaround. | Document them in one line, or question them. |
| F8 | 🟢 Nit | S3, S5–S9 | Formatting fixes are cheap. | Apply them. |
| F9 | 🟢 Nit | S4; C13 | URLs and acronym expansions are needed. | Add one line each. |
| F10 | 🟢 Nit | CUJ 5 | The title is misleading. | Retitle it. Do not add a service worker. |
| F11 | 🟢 Nit (positive) | T1–T5, T13/D11, D5(b)/T4/Z8, D7, D10, C6, C7 | Accuracy fixes are proportionate. | Apply them. Keep the brute-force meal search, the greedy scheduler and the client planner. |

## Remediation guidance

*   **Apply:**
    *   accuracy and clarity fixes, made as replacements
    *   the inputs table
    *   the pinning and guide-state paragraph
    *   a consolidated Risks section
    *   the localStorage alternative
    *   the client concurrency cap and sequential Nominatim calls
    *   source logging
    *   the same-origin check
    *   the 409 reload message
    *   trip expiry and a lower body cap
*   **Accept as a risk, or record only the seam:**
    *   shared caches and gateways
    *   circuit breakers
    *   rate limiting, alerting and Turnstile
*   **Reject:**
    *   I1–I6 as proposed (only the reduced forms in F4 go forward)
    *   the self-hosted provider and queue
    *   worked examples of internal formulas
