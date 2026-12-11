---
phase: 21-tune-up
plan: 03
subsystem: ci
tags: [ci, classifier, merge-gate, fail-closed]

requires:
  - phase: 21
    plan: 02
    provides: the tested tooling-case and hygiene-test conventions this plan extends

provides:
  - an unreadable pull-request file listing classifies as release_inputs=unknown
  - the rehearsal runs on unknown and the merge gate allows a skip only on an explicit false
  - policy.classify.unknown pinning the five classifier cases in the ci and wasm32 lanes

affects: [21-04, 21-05, 21-06, 21-07]

tech-stack:
  added: []
  patterns:
    - "exact sentinel `(listing failed)` sets a fail-closed third value that outranks true and false"
    - "invalid-or-unknown CI values fail closed at the required check, never pass by omission"

key-files:
  created: []
  modified:
    - scripts/classify-changes.sh
    - .github/workflows/ci.yml
    - docs/testing.md
    - tests/policy/tooling_cases.cmake
    - tests/hygiene/tests.cmake
    - tests/hygiene/fixtures/needs.txt
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "The classifier tracks listing_failed separately and lets unknown outrank the release-input and empty-list booleans"
  - "The rehearsal condition is `release_inputs != 'false'` and the ci-required allowance is `release_inputs == \"false\"`, so empty or unknown fails closed"
  - "The Dependabot exception stays: its read-only token cannot rehearse and its own workflow refuses an unreadable diff"

requirements-completed: [TUNE-23]

coverage:
  - id: TUNE-23
    description: an unreadable pull-request listing classifies unknown and the merge gate fails closed
    requirement: TUNE-23
    verification:
      kind: unit
      ref: policy.classify.unknown and policy.ci_required
      status: pass
    human_judgment: false

actuals:
  tokens: 3022
  tasks: 2
  commits: 2

duration: 14min
completed: 2026-12-11
status: complete
---

# Phase 21 Plan 03: Tune-up Summary

**An unreadable pull-request file listing now classifies as `release_inputs=unknown`, the rehearsal runs for `true` and `unknown`, and the required check allows a skipped rehearsal only on an explicit `false`.**

## Performance

- **Duration:** 14 min
- **Completed:** 2026-12-11T01:12:06Z
- **Tasks:** 2
- **Files modified:** 8

## Accomplishments

- `scripts/classify-changes.sh` matches the exact sentinel line `(listing failed)`, tracks it separately and prints `heavy=true` / `release_inputs=unknown`; `unknown` wins even when a release-input path was also listed.
- Zero paths and a missing or non-integer count keep the existing fail-closed `heavy=true, release_inputs=true`.
- `ci.yml`'s rehearsal `if:` is `needs.changes.outputs.release_inputs != 'false'`, so `unknown` still rehearses.
- `ci.yml`'s `ci-required` jq predicate allows a skipped rehearsal or cleanup only when `release_inputs == "false"`, keeping the non-pull-request, nested-call and Dependabot alternatives; the comment now says an empty or unknown value fails closed.
- `tests/policy/tooling_cases.cmake` adds `policy.classify.unknown` with the sentinel alone, the sentinel beside planning-only paths, the sentinel beside a release-input path, and the two fetch-ok false/true controls; it is registered in `tests/inventory/ci.txt` and `tests/inventory/wasm32.txt`.
- `tests/hygiene/fixtures/needs.txt` gains unknown-plus-skipped (fail), unknown-plus-run (pass) and empty-plus-skipped (fail) beside the existing pass controls.
- `ci.classify` expects `unknown` for the sentinel, and `docs/testing.md` names the three `release_inputs` values.

## Task Commits

1. **Task 1: Prove the defect with a failing classifier test, then emit unknown** — `689edda` (fix)
2. **Task 2: Gate the rehearsal and the required check on an explicit false** — `8bd481e` (fix)

## Verification

- Before the fix: `cmake --preset ci` exit 0, `ctest --preset ci -R '^policy\.classify\.unknown$' --output-on-failure` exit 8 — the sentinel printed `heavy=true release_inputs=false`.
- After the fix: `sh -n scripts/classify-changes.sh` exit 0, `ctest --preset ci -R '^policy\.classify\.unknown$'` exit 0 (1/1 passed).
- Task 2: `cmake --workflow --preset hygiene` exit 0 (84/84 passed, including `policy.ci_required`, `policy.ci_required.actor_self_test` and `ci.classify`).
- Task 2 grep gate: `grep -q "release_inputs != 'false'" .github/workflows/ci.yml && grep -q 'release_inputs == "false"' .github/workflows/ci.yml && grep -c unknown tests/hygiene/fixtures/needs.txt` exit 0.
- Phase: `cmake --workflow --preset ci` exit 0; `git diff --name-only origin/main...HEAD -- src include` printed nothing.

## Files Created/Modified

- `scripts/classify-changes.sh` — the exact sentinel, the `listing_failed` flag and the `unknown` output value.
- `.github/workflows/ci.yml` — the rehearsal `!= 'false'` condition, the `== "false"` predicate, and the two comments.
- `docs/testing.md` — the `changes` row and the roll-up paragraph name the three values and fail-closed skip.
- `tests/policy/tooling_cases.cmake` — `policy.classify.unknown` and its five-case driver.
- `tests/hygiene/tests.cmake` — `ci.classify` expects `unknown` for the sentinel; the fault comment updated.
- `tests/hygiene/fixtures/needs.txt` — three new merge-gate cases.
- `tests/inventory/ci.txt`, `tests/inventory/wasm32.txt` — `policy.classify.unknown` registered, sorted.

## Decisions Made

- Kept the `heavy` boolean and extended only `release_inputs`'s vocabulary, so a consumer that knows `true|false` still reads `unknown` as a value it cannot mistake for `false`.
- Fixed the test driver's argument order after the first before-fix run showed an empty input (the before run was re-taken and recorded above at exit 8).

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered

- The first `policy.classify.unknown` driver draft passed the listing as the wrong positional argument, so the before-fix run showed an empty listing. Corrected the driver and re-ran; both the corrected before-fix run (exit 8) and the after-fix run (exit 0) are recorded above.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- A release-input change can no longer merge unrehearsed through an unreadable listing, and the merge gate fails closed on empty or unknown.
- The remaining phase 21 plans can rely on `release_inputs` carrying a third, fail-closed value.

## Self-Check: PASSED

- All eight modified files and this SUMMARY exist.
- Commits `689edda` and `8bd481e` are ancestors of HEAD.
- `git diff --name-only origin/main...HEAD -- src include` printed nothing.
