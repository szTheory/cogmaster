---
phase: 21-tune-up
plan: 02
subsystem: docs
tags: [docs, readme, planning-state, ci-critical-path]

requires:
  - phase: 21
    plan: 01
    provides: the fresh 40-run read, its run ids and seconds, and be32 as the longest single job

provides:
  - the measured CI critical path in docs/maintaining.md with the command and both chains
  - the README Start/Pause and Select/Reset sentence scoped by console
  - a corrected Pending Todo path and a reconciled v2.1 debt line

affects: [21-03, 21-04, 21-06, 21-07]

tech-stack:
  added: []
  patterns:
    - "critical path = longest `needs:` chain, not the longest single job"
    - "every docs number traceable to the 21-01 fresh read, not a guess or an older run"

key-files:
  created: []
  modified:
    - docs/maintaining.md
    - README.md
    - .planning/STATE.md
    - .planning/PRODUCT-ROADMAP.md

key-decisions:
  - "The maintaining guide states the two chains with their component seconds and sums: normal PR 751 s (changes 27, build 557, wasm32 146, hash-equality 14, CI required 7) and release input 985 s (changes 27, build 557, rehearsal 382, cleanup 12, CI required 7)"
  - "be32 at 632 s is named as the longest single job but not part of the critical path, because it runs beside build (it needs only changes)"
  - "README scopes Select to the Master System only, matching the non-Game-Gear branch in libretro/libretro.c"

requirements-completed: [TUNE-27]

coverage:
  - id: TUNE-27
    description: measured critical path in the maintaining guide, README Start/Pause sentence, and stale planning lines cleared
    requirement: TUNE-27
    verification:
      kind: other
      ref: the grep checks and docs.budgets
      status: pass
    human_judgment: false

actuals:
  tokens: 1354
  tasks: 3
  commits: 3

duration: 2min
completed: 2026-12-11
status: complete
---

# Phase 21 Plan 02: Tune-up Summary

**The maintaining guide now states the measured CI critical path with its command and both chains, the README says what RetroPad Start and Select do on each console, and the planning state carries no stale todo or roadmap line.**

## Performance

- **Duration:** 2 min
- **Started:** 2026-12-11T01:04:33Z
- **Completed:** 2026-12-11T01:05:45Z
- **Tasks:** 3
- **Files modified:** 4

## Accomplishments

- `docs/maintaining.md` defines the critical path as the longest `needs:` chain, gives the normal-PR and release-input chains with their seconds, names be32 as the longest single job, cites run 48511202080's 997 s wall clock, and records the `ci-durations.sh` command.
- The guide states that `release.yml`'s `release-ci` is a `uses:` reusable-workflow call with no job timeout of its own, and that its called jobs carry theirs.
- `README.md` states the Master System Pause/Reset and Game Gear Start mappings in one sentence, with Select scoped to the Master System.
- `.planning/STATE.md` points the Pending Todo at `.planning/todos/done/post-merge-ci-follow-ups.md` with a done status; `.planning/PRODUCT-ROADMAP.md` drops the SEED-007 review leftovers this phase clears and keeps the still-open items.
- SEED-021 is recorded once and still named in STATE.

## Measured critical path

From the fresh 40-run read in `21-01-SUMMARY.md` (command: `sh scripts/ci-durations.sh <workflow file> 40`, successful runs only):

| Chain | Components (seconds) | Sum |
|-------|----------------------|-----|
| Normal pull request | changes 27 + build 557 + wasm32 146 + hash-equality 14 + CI required 7 | 751 s |
| Release input | changes 27 + build 557 + rehearsal 382 + cleanup 12 + CI required 7 | 985 s |
| Longest single job | be32 632 s (runs beside build from `changes`, so it does not lengthen the path) | 632 s |
| Observed wall clock | run 48511202080 (the 557 s build) | 997 s |

## Release-time owner hand-off

Not a gate and not verified here; the ship step should carry it: ask for the one untested play step (save a state, play on, load it back) and a second session if wanted (rule 6).

## Task Commits

1. **Task 1: The measured critical path in the maintaining guide** — `bb5657a` (docs)
2. **Task 2: The README's Start/Pause and Select/Reset sentence** — `2f25a13` (docs)
3. **Task 3: Clear the stale planning lines and verify the seed record** — `bf2b4cb` (docs)

## Verification

- Task 1 greps: `grep -q 'sh scripts/ci-durations.sh'`, `grep -q 'longest `needs:` chain'`, `grep -q 'release-ci'` — exit 0.
- Task 1 budgets: `cmake -DROOT="$PWD" -P tests/cmake/budgets.cmake` — exit 0 (`894 check lines / 9939 src lines`).
- Task 2 greps for `RetroPad Start`, `Pause`, `Console Reset`, `Master System`, `Game Gear` — exit 0; README 5,245 bytes, under 12,288.
- Task 2: `cmake --preset ci` exit 0, `cmake --build --preset ci` exit 0, `ctest --preset ci -R '^docs\.(readme_play|budgets)'` 10/10 passed, exit 0.
- Task 3: done-path grep exit 0 and stale-pending grep finds nothing; SEED-021 count is 1 and STATE names it — exit 0.
- Phase check: `git diff --name-only origin/main...HEAD -- src include` printed nothing; only the four named files changed.

## Files Created/Modified

- `docs/maintaining.md` — the CI speed opening rewritten as the measured critical path with the command and the reusable-call note.
- `README.md` — one Start/Pause and Select/Reset sentence after the load-content paragraph.
- `.planning/STATE.md` — the Pending Todo path corrected to `done/` with a done status.
- `.planning/PRODUCT-ROADMAP.md` — the v2.1 debt line reconciled: SEED-015 ledger rows plus SEED-007's still-open items kept, the cleared review leftovers dropped.

## Decisions Made

- Computed the chain sums from the 21-01 fresh table (751 s and 985 s) rather than the discuss-read 748 s, so every number is traceable to the fresh read.
- Scoped Select to the Master System in the README because `libretro/libretro.c` wires Reset only in the non-Game-Gear branch (`in.reset` set in the `else` of the GG test).

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered

None.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- The maintaining guide now names the measured critical path and how to reproduce it; plans 21-03 to 21-07 can cite it.
- The planning docs carry no stale todo path or cleared SEED-007 review leftover.

## Self-Check: PASSED

- All four modified files exist.
- Commits `bb5657a`, `2f25a13` and `bf2b4cb` are ancestors of HEAD.
- `git diff --name-only origin/main...HEAD -- src include` printed nothing.
