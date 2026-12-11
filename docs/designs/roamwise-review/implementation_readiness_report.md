# Stage 9: Implementation Readiness Test

*   **Target:** `docs/designs/roamwise.md`, DetailedRange (lines 362–463)
*   **GoldfishContext:** none
*   **Reviewers:**
    *   `egm-implementation-readiness` (standard `implementation-readiness-standard`)
    *   `egm-codebase-details` (standard `implementation-readiness-standard`)
    *   `egm-style` (no standard)
*   **Mode:** uninterrupted, single pass
*   **Date:** 2026-12-11

## Codebase details

Verdict: FAIL. 3 Blockers, 6 Majors, 4 Nits.

| # | Severity | Scope | Finding |
| :- | :- | :- | :- |
| B1 | 🔴 Blocker | Verification Plan → Build; item 11 | `vite.config.ts` imports `./.openai/hosting.json`, but that file is not in the repo, so `npm run build` fails at config load. The plan does not mention the file or its contents (`{"d1":"DB"}`). The author confirmed this by running the build. |
| B2 | 🔴 Blocker | Verification Plan → Unit Tests | `node --test tests/*.test.mjs` fails for the suites that do not import `tests/register-ts.mjs` (ERR_MODULE_NOT_FOUND). Confirmed: run without the loader, 8 of 14 files fail; with `--import ./tests/register-ts.mjs`, all 59 tests pass. The minimum Node version is also not stated: `registerHooks` needs Node 22.15 or later and `.ts` stripping needs 22.18 or later, but `engines` says ≥22.13. |
| B3 | 🔴 Blocker | Item 6 | `/api/geo` imports `reservePlaces`, not `backupResults`. It uses them before calling Nominatim, to look up known NYC names, not when a live source fails. |
| M1 | 🟡 Major | Item 7 | The sections item 7 points to don't describe `/api/geo` or `/api/walking`: timeouts, caps, fallbacks, special cases and response shapes. |
| M2 | 🟡 Major | "maps every source file" | The map leaves out `app/layout.tsx`, `globals.css`, `chatgpt-auth.ts`, the drizzle meta files, the config files, `public/nyc*` and `examples/d1/**`. |
| M3 | 🟡 Major | Item 12 | `tests/register-ts.mjs` is undocumented. It resolves `.ts` imports and stubs `cloudflare:workers`. |
| M4 | 🟡 Major | Verification; item 11 | Build prerequisites are undocumented: `install:ci` must run first; the build needs `flock`, `timeout`, `curl` and `sha256sum`; the `SITES_*` timeouts are configurable; `sites-env.sh` sets `HOME`. |
| M5 | 🟡 Major | Section purpose | One-line roles don't support the claim that a reader can "re-create or change it without reading the code". |
| M6 | 🟡 Major | Verification → E2E | The manual steps have no pass criteria: no city, no expected warning text, no method for blocking Overpass. |
| N1 | 🟢 Nit | Item 9 | The `/vinyl` and `/sneakers` layouts also use the install metadata. |
| N2 | 🟢 Nit | Item 8 | Walking legs are only retried by a manual `retry()`, not automatically. |
| N3 | 🟢 Nit | Item 12 | The test list is incomplete. |
| N4 | 🟢 Nit | Item 11 | `sites-env.sh` sets up the environment; it is not an install or build script. |

The reviewer confirmed these as accurate: the page actions, the exports named in items 3–5, the trips schema, that `db/index.ts` is unused, the `npm test` script, the worker's image optimisation, and `npm run lint`.

## Implementation readiness

No Blockers, 3 Majors, 4 Nits.

| # | Severity | Scope | Finding |
| :- | :- | :- | :- |
| R1 | 🟡 Major | Line 364; items 2–12 | The file map is incomplete (same files as M2). |
| R2 | 🟡 Major | Role lines | No signatures, types or error contracts. Either drop the "re-create" claim or add these. |
| R3 | 🟡 Major (Nit if the doc is accepted as as-built) | Verification Plan | No test cases. No expected result for the full suite. No mapping from CUJs to suites. No coverage decision. |
| R4 | 🟢 Nit | Item 6 | `backupResults` versus `reservePlaces` (same as B3). |
| R5 | 🟢 Nit | Items 9, 11, 12 | Globs are used where the exact paths are known. |
| R6 | 🟢 Nit | E2E | The steps can't be reproduced (same as M6). |
| R7 | 🟢 Nit | Whole plan | It doesn't say the plan has a single phase. |
| — | (outside range) | Q1 | Q1 says "13 other test files"; there are 12 others. |

## Style

No Blockers, 5 Majors, 9 Nits.

| # | Severity | Scope | Finding |
| :- | :- | :- | :- |
| Y1 | 🟡 Major | Section intro | "Every source file" and "re-create without reading the code" claim more than the section delivers. |
| Y2 | 🟡 Major | "Target Files to Create/Modify" | 11 of the 12 entries are "Keep", and the pending changes (README, `.DS_Store`) are missing. Rename the section or add those entries. |
| Y3 | 🟡 Major | Item 11; Verification | "Bounded" is undefined. |
| Y4 | 🟡 Major | E2E | There is no pass condition. |
| Y5 | 🟡 Major | Item 6 | "Hand-checked" is unverifiable. |
| Y6–Y14 | 🟢 Nit | Various | "Keep" is defined circularly; "every input" is absolute; "fail" is undefined; the item 7 cross-reference is unclear; vague qualifiers; "catalogue" versus "catalog"; `tests/*.mjs` versus `*.test.mjs` and the "unit" label; coverage is left as "Not defined"; the provenance note appears twice. |
