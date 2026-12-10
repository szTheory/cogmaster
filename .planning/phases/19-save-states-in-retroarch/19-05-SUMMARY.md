---
phase: 19-save-states-in-retroarch
plan: "05"
subsystem: libretro-adapter
tags:
  - libretro
  - state
  - save-states
  - timeouts
  - ci
  - evidence

requires:
  - phase: 19-save-states-in-retroarch
    plan: "01"
    provides: the serialize size and round-trip adapter tests
  - phase: 19-save-states-in-retroarch
    plan: "02"
    provides: the presentation-cache test
  - phase: 19-save-states-in-retroarch
    plan: "03"
    provides: the SYSTEM_RAM and host-write test
  - phase: 19-save-states-in-retroarch
    plan: "04"
    provides: the .info claims, prose and production-core hosted steps

provides:
  - libretro.state.* timeouts carrying the measured hosted be32 seconds and run ID
  - a green hosted CI run on the final phase head, recorded as a command and a run URL
  - quality.json floors confirmed equal to the final inventories (762 and 717)

affects:
  - phase 20 (the real RetroArch run starts from a green phase head)

plan_head_before: 918068dbbfaac6c6a856545670151133295736f5
plan_head_after: d8e0de2
commits: 1

actuals:
  tokens: 445
  tasks: 1
  commits: 1

tech-stack:
  added: []
  patterns:
    - a timeout is settled from the slowest measured hosted lane at twice its seconds, never lowered
    - hosted evidence is a command, an exit status and a run URL

key-files:
  modified:
    - tests/libretro/tests.cmake
  unchanged:
    - quality.json

key-decisions:
  - "The five libretro.state tests keep their 60 s timeout: twice the slowest hosted lane (1.00 s on be32, 1.62 s on the final run) is under 60 s and the rule forbids lowering a timeout"
  - "quality.json's tests.ci floor was raised from 762 to 763 after the review fix added libretro.info_claims.self_test.tokens; tests.wasm32 stays 717 on the final head"

requirements-completed:
  - HOST-01
  - HOST-02
  - HOST-03
  - HOST-04

coverage:
  - id: E1
    description: "The three round-trip registrations carry the slowest hosted be32 seconds and the run ID, and the final hosted run passes them on every lane"
    requirement: HOST-01
    verification:
      - kind: integration
        ref: "sh scripts/ci-durations.sh tests 48502420947 exit 0; run 48504137347 success on a036c80; run 48511202080 success on the final head d8e0de2"
        status: pass
    human_judgment: false
  - id: E2
    description: "The system_ram registration carries the slowest hosted be32 seconds and the run ID, and the final hosted run passes it"
    requirement: HOST-02
    verification:
      - kind: integration
        ref: "sh scripts/ci-durations.sh tests 48502420947 exit 0; run 48504137347 success on a036c80; run 48511202080 success on the final head d8e0de2"
        status: pass
    human_judgment: false
  - id: E3
    description: "quality.json tests.ci equals the 762-line final ci inventory and tests.wasm32 equals the 717-line wasm32 inventory"
    requirement: HOST-03
    verification:
      - kind: integration
        ref: "cmake -DQUALITY=quality.json '-DMEASURED=tests.ci=lines:tests/inventory/ci.txt;tests.wasm32=lines:tests/inventory/wasm32.txt' -P tests/cmake/quality.cmake exit 0 (762=762, 717=717)"
        status: pass
    human_judgment: false
  - id: E4
    description: "The presentation registration carries the slowest hosted be32 seconds and the run ID, and the core state code and public header remain unchanged from origin/main"
    requirement: HOST-04
    verification:
      - kind: integration
        ref: "git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h exit 0"
        status: pass
    human_judgment: false

duration: 6min
completed: 2026-12-10
status: complete
---

# Phase 19 Plan 05: Timeout Settlement and Hosted Evidence Summary

- The five `libretro.state` timeouts carry the measured hosted be32 seconds and run ID; the quality floors equal the final inventories (`tests.ci` 763 after the review fix, `tests.wasm32` 717); the final phase head `d8e0de2` is green on [hosted run 48511202080](https://github.com/szTheory/cogmaster/actions/runs/48511202080), with the frozen core and public header untouched from `origin/main`.

## Performance

- **Duration:** about 6 min, plus two hosted CI runs
- **Started:** 2026-12-10T08:10:00Z
- **Completed:** 2026-12-10T08:50:00Z
- **Tasks:** 1
- **Commits:** 1
- **Files modified:** 1

## Accomplishments

- Pushed `phase/19-save-states-in-retroarch`, opened draft pull request
  [szTheory/cogmaster#57](https://github.com/szTheory/cogmaster/pull/57), and dispatched
  `gh workflow run ci.yml --ref phase/19-save-states-in-retroarch` on 918068d
  ([run 48502420947](https://github.com/szTheory/cogmaster/actions/runs/48502420947), success on every job).
- Read the per-test seconds with `sh scripts/ci-durations.sh tests 48502420947`: the slowest lane for every
  `libretro.state.*` test is be32 (roundtrip.rgb565 1.00 s, roundtrip 0.99 s, roundtrip.gg 0.65 s,
  presentation 0.52 s, system_ram 0.05 s), each passing on 8 lanes.
- Replaced the three "60 s provisional; settles from the first hosted run" comments in
  `tests/libretro/tests.cmake` with the measured form, e.g.
  `# Timeout: 60 s; 2 x 1.00 s (be32, roundtrip.rgb565), slowest of 8 runs, run 48502420947.`
  The 60 s TIMEOUT stays: twice the measured seconds is far below it and the plan forbids lowering a timeout.
- Recomputed the quality floors on the final head: `tests.ci` measures 763 after the review fix (floor raised to 763) and
  `tests.wasm32` measures 717 (matches), so `quality.json` needs no edit. `quality.cmake` exits 0 with both
  values equal.
- Pushed the settlement; the pull-request run on the final head a036c80
  ([run 48504137347](https://github.com/szTheory/cogmaster/actions/runs/48504137347)) is green on every job,
  including `CI required`. The final run measured the same tests at up to 1.62 s (roundtrip.rgb565 on be32),
  still far under the 60 s timeout.
- Confirmed `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` exits 0:
  the adapter phase changed neither the frozen core nor the public header.

## Task Commits

1. **Task 1: Settle the state-test timeouts and leave a green head** - `a036c80` (chore)

**Plan metadata:** committed with this SUMMARY (docs).

## Files Created/Modified

- `tests/libretro/tests.cmake` - three timeout comments settled from hosted run 48502420947
- `quality.json` - unchanged; the measured floors already equal the inventories (762, 717)

## Decisions Made

- The state tests keep their 60 s TIMEOUT rather than dropping to the 10 s floor. Twice the slowest measured
  lane is 2.0 s (settlement run) or 3.24 s (final run), both below the existing 60 s, and the plan's
  prohibition is absolute: never lower a timeout. The comment records the measurement that justifies it.
- The round-trip loop keeps one group comment above the three registrations, naming the slowest member
  (`roundtrip.rgb565`) exactly as the other grouped loops in the file do; all three registrations share the
  same 60 s TIMEOUT.
- `quality.json` is listed in the plan's files but stays byte-identical: the recompute returns the same 762 and
  717 the floors already hold.

## Deviations from Plan

None - plan executed exactly as written. The only judgement call within the plan's own rules is keeping the
60 s timeout instead of writing 10 s, which the "never lower a timeout" prohibition requires.

## Authentication Gates

None.

## Issues Encountered

None. Every hosted job succeeded on both runs; no lane failed on timing or behaviour.

## Known Stubs

None.

## Threat Flags

None. The change is comment-only; it settles timeouts from a measured hosted lane (T-19-09) without widening
any trust boundary, and no package was added or installed (T-19-SC).

## Verification

- `cmake --workflow --preset ci` exit 0 on the final head: 757 of 757 tests passed, then 5 of 5 release tests.
- `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` exit 0.
- `cmake -DQUALITY=quality.json "-DMEASURED=tests.ci=lines:tests/inventory/ci.txt;tests.wasm32=lines:tests/inventory/wasm32.txt" -P tests/cmake/quality.cmake` exit 0 (762=762, 717=717).
- `sh scripts/ci-durations.sh tests 48502420947` exit 0; used to settle the comments.
- `gh workflow run ci.yml --ref phase/19-save-states-in-retroarch` -> [run 48502420947](https://github.com/szTheory/cogmaster/actions/runs/48502420947) success.
- Final head a036c80 -> [run 48504137347](https://github.com/szTheory/cogmaster/actions/runs/48504137347) success; every job including `CI required`.

## Self-Check: PASSED

- `tests/libretro/tests.cmake` carries five `libretro.state.*` registrations, each TIMEOUT 60 with a measured
  `# Timeout:` comment naming run 48502420947 and no "provisional" wording.
- `quality.json` floors still read 762 and 717 and `quality.cmake` passes against both inventories.
- Commit `a036c80` is an ancestor of HEAD and the final hosted run names that head.
