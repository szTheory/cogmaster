---
phase: 21-tune-up
plan: 04
subsystem: testing
tags: [quality-gate, cmake, fail-closed, negative-controls]

requires:
  - phase: 21
    plan: 03
    provides: the fail-closed tooling-test conventions and the inventory discipline this plan extends

provides:
  - every ceiling and floor in quality.json is validated as ^[0-9]+$ before any comparison
  - a null, empty or non-integer limit fails the gate instead of silently disabling it
  - fourteen bad-value controls across both sections and two valid-integer controls

affects: [21-05, 21-06, 21-07]

tech-stack:
  added: []
  patterns:
    - "string(JSON GET) returns an empty string for a null value, so a regex check is the only loud absence"
    - "every negative control pairs a section with a raw JSON value so the type matrix stays one helper"

key-files:
  created: []
  modified:
    - tests/cmake/quality.cmake
    - tests/policy/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "The integer check is ^[0-9]+$ after every GET, in both the measured loop and the base-file ratchet loop"
  - "Both the base value and the head value are validated before the ratchet compares them, so a broken base cannot disable it"
  - "The value matrix reuses quality_control through one section-and-value helper; the null-floor pair stays the tracer's own control"

requirements-completed:
  - TUNE-24

coverage:
  - id: TUNE-24
    description: a null, empty or non-integer ceiling or floor fails the quality gate instead of disabling it
    requirement: TUNE-24
    verification:
      kind: unit
      ref: policy.quality controls in the ci preset
      status: pass
    human_judgment: false

actuals:
  tokens: 2075
  tasks: 2
  commits: 2

duration: 12min
completed: 2026-12-10
status: complete
---

# Phase 21 Plan 04: Quality gate integer validation Summary

**Every ceiling and floor in `quality.json` is now checked as `^[0-9]+$` before it is compared, so a null, empty or non-integer limit fails loudly instead of vanishing as zero.**

## Performance

- **Duration:** 12 min
- **Started:** 2026-12-10T00:00:00Z (session)
- **Completed:** 2026-12-10
- **Tasks:** 2
- **Files modified:** 4

## Accomplishments

- `tests/cmake/quality.cmake` validates every ceiling and floor GET in both the measured loop and the base-file ratchet loop, with `quality: <kind> <key>: <value> is not a non-negative integer`.
- The tracer defect is recorded: the same fixture exits 0 at `origin/main` (printing `floor=`) and 1 at HEAD.
- Fourteen bad-value controls (null, empty, `abc`, `1.5`, `true`, `[]`, `{}` as both a ceiling and a floor) plus `valid_ceiling` and `valid_floor`, all registered once and sorted in `tests/inventory/ci.txt` and `tests/inventory/wasm32.txt`.
- The existing `ceiling`, `floor`, `missing_key`, `malformed` and ratchet controls are unchanged and still pass.

## Task Commits

1. **Task 1: Prove the null-floor defect, then validate every ceiling and floor value** - `e69bdc3` (fix)
2. **Task 2: The full type matrix and the valid-integer controls** - `6276db7` (test)

## Files Created/Modified

- `tests/cmake/quality.cmake` - the measured-loop and base-loop integer validation
- `tests/policy/tests.cmake` - `floor_null`, `base_null`, the thirteen matrix controls, `valid_ceiling`, `valid_floor`
- `tests/inventory/ci.txt` - seventeen new names, sorted
- `tests/inventory/wasm32.txt` - the same seventeen names, sorted

## Decisions Made

- The regex is `^[0-9]+$` after every GET, mirroring `tests/compat/exit.cmake`; `string(JSON)` normalises floats, so a type check alone would miss `1.5`.
- The ratchet validates the base value and the head value before comparing, so a null base cannot slip through as a loosening check.
- The matrix helper keeps `quality_control` as the single registration path; only the section and raw value vary.

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered

None.

## Evidence

- Tracer before: `cmake -DQUALITY=.../fixture.json "-DMEASURED=tests.fixture=lines:.../three.txt" -P <origin/main quality.cmake>` printed `-- quality: tests.fixture measured=3 floor=` and exited 0.
- Tracer after: the same command against HEAD printed `quality: floor tests.fixture: is not a non-negative integer` and exited 1.
- `ctest --preset ci -R '^policy\.quality'` - 27/27 passed, exit 0.
- `cmake --workflow --preset ci` - exit 0.
- `git diff origin/main -- quality.json` - empty.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- TUNE-24 is closed; no real limit or reason changed and the ratchet is unrelaxed.
- Ready for the remaining phase 21 plans.

---
*Phase: 21-tune-up*
*Completed: 2026-12-10*

## Self-Check: PASSED
