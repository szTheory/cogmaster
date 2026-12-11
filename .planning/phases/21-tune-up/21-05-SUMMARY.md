---
phase: 21-tune-up
plan: 05
subsystem: docs
tags: [docs-budget, conformance-split, cmake, negative-controls, css]

requires:
  - phase: 21
    plan: 02
    provides: the README edits this plan deliberately leaves alone
  - phase: 21
    plan: 04
    provides: the fail-closed control conventions and inventory discipline this plan extends

provides:
  - docs/ledger.md holding the compatibility and whole-list-ledger process, moved not copied
  - a shorter docs/conformance.md holding the test-data conformance content
  - the docs budget globbing docs/hardware/*.md under the unchanged 38,912-byte cap
  - the docs.budgets.hardware_over control registered in ci, hygiene and wasm32
  - every moved anchor repointed, plus the states.md api_names drift and the diagnose link

affects: [21-06, 21-07]

tech-stack:
  added: []
  patterns:
    - "a split moves sections so each lives in exactly one guide; headings keep their text so anchors resolve"
    - "the budget reads a glob rather than a list, so a future hardware guide cannot escape the cap"
    - "the hardware control extends the one fixture loop instead of adding a second tree shape"

key-files:
  created:
    - docs/ledger.md
  modified:
    - docs/conformance.md
    - docs/maintaining.md
    - docs/testing.md
    - tests/cmake/budgets.cmake
    - tests/policy/budget_cases.cmake
    - tests/inventory/ci.txt
    - tests/inventory/hygiene.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "The split moved, never copied: the library workflow, compat update, diagnose, ratchet, shared parser, format prose, audio and cartridge prose plus the whole-list ledger section now live only in docs/ledger.md"
  - "The save-continuation paragraph stayed in docs/conformance.md because docs/saves.md links it there as test-data conformance"
  - "docs.max_bytes stayed 38,912; the split brings conformance to 26,837 bytes and the tightest guide is docs/runner.md at 1,421 bytes headroom"
  - "docs/hardware/*.md is globbed under the same cap and the hardware_over control runs through the existing fixture loop with the same labels and TIMEOUT 10"

requirements-completed:
  - TUNE-22

coverage:
  - id: TUNE-22
    description: the docs budget covers every guide and conformance is split under one cap with headroom
    requirement: TUNE-22
    verification:
      kind: unit
      ref: docs.budgets and docs.budgets.hardware_over
      status: pass
    human_judgment: false

actuals:
  tokens: 8200
  tasks: 2
  commits: 2

duration: 10min
completed: 2026-12-10
status: complete
---

# Phase 21 Plan 05: Docs budget and conformance split Summary

**`docs/conformance.md` is split into `docs/ledger.md` (11,691 bytes) and a 26,837-byte test-data guide, and the docs budget now globs `docs/hardware/*.md` under the unchanged 38,912-byte cap with a passing over-cap control.**

## Performance

- **Duration:** 10 min
- **Started:** 2026-12-10T20:16:00Z (session)
- **Completed:** 2026-12-10
- **Tasks:** 2
- **Files modified:** 9 (one created)

## Accomplishments

- `docs/ledger.md` holds the compatibility and whole-list-ledger process, moved not copied; `docs/conformance.md` keeps the test-data content, including the save-continuation paragraph `docs/saves.md:101` links.
- Both links in `docs/maintaining.md` now name `ledger.md#whole-list-ledger`, the `diagnose` link in `docs/testing.md` names `ledger.md`, and no link anywhere names `conformance.md#whole-list-ledger`.
- `docs/testing.md`'s api_names sentence now names `states.md` beside `embedding.md`, `saves.md` and `boards.md`.
- `tests/cmake/budgets.cmake` globs `docs/hardware/*.md` under `docs.max_bytes`; `docs.budgets.hardware_over` writes an over-cap `docs/hardware/a.md` and fails naming it.
- The control is registered, sorted, in `tests/inventory/ci.txt`, `tests/inventory/hygiene.txt` and `tests/inventory/wasm32.txt`.
- `docs/testing.md`'s Budgets sentence names `docs/hardware/*.md` as under the ceiling.

## Task Commits

1. **Task 1: Move the ledger process out of conformance and repoint every link** - `6b9212a` (docs)
2. **Task 2: Budget every hardware guide and prove an over-cap one fails** - `2710a7b` (test)

## Files Created/Modified

- `docs/ledger.md` - new guide for the compatibility ledger and its process
- `docs/conformance.md` - shortened to test-data conformance
- `docs/maintaining.md` - both whole-list-ledger links repointed
- `docs/testing.md` - diagnose link, api_names list and Budgets sentence
- `tests/cmake/budgets.cmake` - the `docs/hardware/*.md` glob
- `tests/policy/budget_cases.cmake` - the `hardware_over` case
- `tests/inventory/ci.txt`, `tests/inventory/hygiene.txt`, `tests/inventory/wasm32.txt` - `docs.budgets.hardware_over`

## Decisions Made

- The save-continuation paragraph stayed in `docs/conformance.md` because `docs/saves.md:101` links it as test-data conformance.
- The split kept every moved heading's text, so `ledger.md#whole-list-ledger` resolves and the staying conformance anchors are unchanged.
- No ceiling was raised; the hardware guides inherit the existing `docs.max_bytes` value through the glob.
- `docs.api_names`' DOC list (which already named `states.md`) and `policy.claims_scoped`'s file set were left untouched; only testing.md's prose list drifted.

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered

None.

## Evidence

- `cmake -DROOT="$PWD" -P tests/cmake/budgets.cmake` - exit 0; `repository: 917 check lines / 9939 src lines, strict one tenth`.
- Link/anchor command (`! grep -rq 'conformance.md#whole-list-ledger' ... && ... && grep -q 'ledger.md' docs/conformance.md`) - exit 0.
- Anchor existence: `conformance.md#regenerating-the-sample`, `conformance.md#the-nightly-full-run`, `conformance.md#assembled-fixtures` and `ledger.md#whole-list-ledger` all present.
- `grep -q 'docs/hardware/\*\.md' docs/testing.md` - exit 0.
- `cmake --preset ci` - exit 0 (inventories match).
- `ctest --preset ci -R '^docs\.budgets'` - 9/9 passed, exit 0.
- `cmake --workflow --preset hygiene` - 85/85 passed, exit 0.
- `ctest --preset ci -R 'docs\.api_names|policy\.claims_scoped'` - 4/4 passed, exit 0.
- `git diff --name-only origin/main...HEAD -- src include` - empty.
- `git diff --name-only HEAD~2..HEAD -- README.md` - empty.
- Sizes: `docs/conformance.md` 26,837 B; `docs/ledger.md` 11,691 B; tightest guide `docs/runner.md` 37,491 B, headroom 1,421 B.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- TUNE-22 is closed; no ceiling moved and the hardware guides are budgeted.
- Ready for the remaining phase 21 plans.

---
*Phase: 21-tune-up*
*Completed: 2026-12-10*

## Self-Check: PASSED
