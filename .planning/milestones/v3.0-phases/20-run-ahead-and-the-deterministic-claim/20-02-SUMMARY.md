---
phase: 20-run-ahead-and-the-deterministic-claim
plan: "02"
subsystem: libretro-adapter
tags:
  - libretro
  - state
  - run-ahead
  - rewind
  - deterministic-claim
  - documentation
  - evidence

requires:
  - phase: 20-run-ahead-and-the-deterministic-claim
    plan: "01"
    provides: the in-process run-ahead proof, the registered libretro.state.runahead test and the recorded RetroArch 1.22.2 session
  - phase: 19-save-states-in-retroarch
    plan: "04"
    provides: the key=value claims table and the serialized claim

provides:
  - savestate_features = "deterministic" in the shipped core info
  - the info_claims map from that pair to libretro.state.runahead, with serialized dropped
  - both info_claims negative controls retargeted to the unmapped token unclaimed
  - the README status line, the states guide level meanings and the hosted session paragraph
  - a settled run-ahead timeout and a green hosted phase head

affects:
  - the phase 20 release, which is the first to publish the deterministic claim

plan_head_before: e69cf82556b9da30a9ddacc2d29185cb38612275
plan_head_after: 55f2984a02668284bccb9129257875298c86d51a
commits: 4

actuals:
  tokens: 3241
  tasks: 3
  commits: 4

tech-stack:
  added: []
  patterns:
    - a published .info capability is one key=value pair mapped to exactly one registered test
    - a negative control points at a token the table still does not map, so a mapped claim cannot satisfy it
    - hosted job failures are fixed at their cause (here, clang-format) and rerun, never allowed or skipped

key-files:
  created: []
  modified:
    - libretro/cogmaster_libretro.info.in
    - tests/cmake/repository.sh
    - tests/libretro/tests.cmake
    - README.md
    - docs/states.md
    - docs/hosted.md
    - tests/libretro/host.c
    - tests/libretro/state.h

key-decisions:
  - "The deterministic pair maps to libretro.state.runahead and the serialized pair is removed, so a revert fails as unmapped rather than reusing the older system-RAM test"
  - "Both negative controls use the still-unmapped token unclaimed; the token control uses deterministic,unclaimed so the mapped first token and the unmapped second are distinguished"
  - "docs/states.md records the observed len=293510 size=293510 from 20-01 and states netplay is not claimed (little-endian core, no network run)"
  - "docs/hosted.md states the 20-01 finding honestly: second-instance run-ahead audio is byte-identical, single-instance is two frames ahead (run-ahead output latency), not byte-identical"
  - "The hosted hygiene.format failure on plan 20-01 files was fixed at its cause by running clang-format-21; no allow line and no test was weakened"

requirements-completed:
  - HOST-06

coverage:
  - id: C1
    description: "The shipped core info claims savestate_features = \"deterministic\" and the claims check maps that exact pair to the registered libretro.state.runahead test, with no serialized pair left in the table"
    requirement: HOST-06
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.(info_claims|state\\.runahead)' exit 0 (5 of 5); grep 'savestate_features = \"deterministic\"' build/ci/libretro/cogmaster_libretro.info exit 0"
        status: pass
    human_judgment: false
  - id: C2
    description: "Both info_claims negative controls still fail on the unmapped token unclaimed, so the check can still fail"
    requirement: HOST-06
    verification:
      - kind: integration
        ref: "libretro.info_claims.self_test and .self_test.tokens pass through expect_fail.cmake naming unclaimed"
        status: pass
    human_judgment: false
  - id: C3
    description: "README and the states and hosted guides state the claim, the three level meanings, the observed unserialize length and the netplay limitation inside their byte caps"
    requirement: HOST-06
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^(docs\\.api_names|docs\\.budgets|docs\\.readme_play|policy\\.claims_scoped)$' exit 0 (4 of 4); README 5076 bytes, states.md 9911, hosted.md 7183"
        status: pass
    human_judgment: false
  - id: C4
    description: "The frozen core and public header are byte-identical to origin/main and the three revision macros are equal at the base and head"
    requirement: HOST-06
    verification:
      - kind: other
        ref: "git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h exit 0; macro comparison exit 0 (API 15, behaviour 19, format 18)"
        status: pass
    human_judgment: false
  - id: C5
    description: "The local ci workflow exits 0 and the final hosted run on the phase head is success on every job, including perf and CI required"
    requirement: HOST-06
    verification:
      - kind: e2e
        ref: "cmake --workflow --preset ci exit 0 (759 CTest, 5 release); gh run view 48531963391 --json conclusion -> success"
        status: pass
    human_judgment: false

duration: about 35min
completed: 2026-12-10
status: complete
---

# Phase 20 Plan 02: The Deterministic Claim and the Frozen Core Summary

- The core info now claims `savestate_features = "deterministic"`, mapped by the repository check to the registered `libretro.state.runahead` test, with both negative controls retargeted to the still-unmapped token `unclaimed`; the README, `docs/states.md` and `docs/hosted.md` state the claim, the three level meanings, the observed `len=293510 size=293510` and the netplay limitation, the frozen core and header stay byte-identical to `origin/main`, and the final hosted phase head run 48531963391 is green on every job.

## Performance

- **Duration:** about 35 min, the first hosted run, the formatting fix and the green rerun included
- **Started:** 2026-12-10T10:51:52Z
- **Completed:** 2026-12-10
- **Tasks:** 3
- **Commits:** 4 (measured `rev-list --count e69cf82..HEAD`)
- **Files modified:** 8

## Accomplishments

- `libretro/cogmaster_libretro.info.in`: `savestate_features = "serialized"` became `"deterministic"`; `savestate = "true"` is unchanged.
- `tests/cmake/repository.sh`: the `info_claims` table maps `savestate_features=deterministic` to `libretro.state.runahead` and no longer holds a `serialized` entry.
- `tests/libretro/tests.cmake`: both negative controls hold `unclaimed` (single value) and `deterministic,unclaimed` (token form) and fail naming it; the `libretro.state.runahead` fault comment now also names the claim, and its timeout is settled at 60 s from hosted run 48529907274.
- `README.md`: the status line says save, load, rewind and run-ahead work in RetroArch.
- `docs/states.md`: the `savestate_features` level section (basic, serialized, deterministic meanings), the claim's evidence, the observed 293510/293510 length and the netplay limitation.
- `docs/hosted.md`: the agent-run RetroArch 1.22.2 session as commands and exit statuses, including the honest single- vs second-instance run-ahead audio finding.
- `tests/libretro/host.c`, `tests/libretro/state.h`: clang-format-21 output only (deviation from the first hosted run).

## Task Commits

1. **Task 1: Claim deterministic and map it to the run-ahead test** - `db87c04` (feat)
2. **Task 2: User-facing and guide prose** - `8024bbf` (docs)
3. **Deviation: clang-format the plan 20-01 helpers** - `103c429` (style)
4. **Task 3: Settle the run-ahead timeout** - `55f2984` (test)

## Verification

### Task 1

- `cmake --preset ci && ctest --preset ci -R '^libretro\.(info_claims|state\.runahead)' --output-on-failure` -> exit 0 (5 of 5 passed).
- `grep -n 'savestate_features = "deterministic"' build/ci/libretro/cogmaster_libretro.info` -> exit 0 (line 20, single token).

### Task 2

- `cmake --preset ci && ctest --preset ci -R '^(docs\.api_names|docs\.budgets|docs\.readme_play|policy\.claims_scoped)$' --output-on-failure` -> exit 0 (4 of 4 passed).
- `grep -q 'netplay' docs/states.md && grep -q 'unserialize' docs/states.md && grep -q 'ra\.runahead\.second' docs/hosted.md` -> exit 0.
- Byte caps: README 5076 (< 12288), docs/states.md 9911 and docs/hosted.md 7183 (< 38912).

### Task 3 (base-versus-head, local, hosted)

- `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` -> exit 0.
- `test "$(grep -E '^#define COGMASTER_(API_VERSION|BEHAVIOUR_REVISION|STATE_FORMAT_VERSION) ' build/p20-base-header.h)" = "$(same on build/p20-head-header.h)"` -> exit 0 (API 15, behaviour 19, state format 18 at both ends).
- `grep -vc '^\s*#' tests/inventory/ci.txt` -> 764, equal to `quality.json` `floors.tests.ci` 764.
- `cmake --workflow --preset ci` -> exit 0 (759 CTest tests, 5 release tests; `policy.quality*` all passed).
- Per-test seconds: `sh scripts/ci-durations.sh tests 48529907274` -> `libretro.state.runahead	8 lanes	1.49 s`.
- Final hosted run: `gh run view 48531963391 --json conclusion --jq .conclusion` -> `success` (head `55f2984`, equal to local HEAD). Every job success, including `perf` and `CI required`; `title`, `rehearsal` and `cleanup` skipped as designed. URL: https://github.com/szTheory/cogmaster/actions/runs/48531963391
- Pull request: https://github.com/szTheory/cogmaster/pull/59 (draft; not merged, as the plan requires).

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Hosted hygiene.format failed on plan 20-01 files**
- **Found during:** Task 3, first hosted run 48529907274
- **Issue:** The `hygiene` job failed (`hygiene.format`) on `tests/libretro/host.c:290` and `tests/libretro/state.h:628,670`, committed in plan 20-01, drifting from `.clang-format`. The local `hygiene.format` reproduced it.
- **Fix:** Ran `/opt/homebrew/opt/llvm@21/bin/clang-format -i` on the two files. The diff is whitespace and line wrapping only; no behaviour, no test and no allow line changed. `hygiene.format` and `hygiene.timeout_comments` pass locally, and the final hosted run is green.
- **Files modified:** `tests/libretro/host.c`, `tests/libretro/state.h` (outside this plan's `files_modified` list)
- **Commit:** `103c429`

**2. [Rule 1 - Measurement] Timeout comment settled from the first hosted run**
- **Found during:** Task 3
- **Issue:** The `libretro.state.runahead` comment was the provisional `settles from the first hosted run` text.
- **Fix:** Replaced with `2 x 1.49 s (be32), slowest of 8 runs, run 48529907274`; the 60 s timeout is unchanged (not lowered).
- **Files modified:** `tests/libretro/tests.cmake` (already in the plan's list)
- **Commit:** `55f2984`

## Authentication Gates

None.

## Issues Encountered

- The first dispatched run 48529907274 failed only on `hygiene.format`, from plan 20-01 formatting, not from any 20-02 change. Fixed at the cause and rerun; the second run 48531963391 is green on every job.

## Known Stubs

None.

## Threat Flags

None. The claim lands only after the plan 20-01 in-process test and the recorded RetroArch session pass (T-20-03 mitigation); `docs/states.md` states the netplay limitation beside the claim (T-20-04); no package was added or installed (T-20-SC).

## Self-Check: PASSED

- `libretro/cogmaster_libretro.info.in` contains `savestate_features = "deterministic"`.
- `tests/cmake/repository.sh` contains `claims["savestate_features=deterministic"]="libretro.state.runahead"` and no `serialized` claims entry.
- `tests/libretro/tests.cmake` holds `unclaimed` and `deterministic,unclaimed` fixtures.
- `docs/states.md` contains `netplay` and `unserialize`; `docs/hosted.md` contains `ra.runahead.second`.
- `quality.json` `floors.tests.ci` is 764, equal to the non-comment inventory count.
- Commits `db87c04`, `8024bbf`, `103c429` and `55f2984` are ancestors of HEAD.
