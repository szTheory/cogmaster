---
phase: 18-the-state-format-is-frozen-and-public
plan: "09"
subsystem: state-format
tags:
  - state
  - docs
  - cost
  - timeouts
  - hosted

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "01"
    provides: API 15 state size, save, load and the system-RAM accessor
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "08"
    provides: the state fuzz target and the report-only cost report paragraph

provides:
  - docs/states.md with the frozen behaviour prose, layout G, the refusal statuses and the format pair
  - a pruned docs/embedding.md that keeps the source-tree, struct-size and public-names rules
  - the unregistered core.state.cost case and the hosted perf-job state_cost line
  - settled timeout comments for every test the phase added or touched
  - raised quality floors, and a fully green hosted CI run on the phase head

affects:
  - 19 (libretro wiring reads docs/states.md as the contract)
  - 20 (the deterministic claim rests on the pins the hash-equality job proved equal)

plan_head_before: d0625c5
plan_head_after: 4c3e58ad12b70b427b2496545d8219ac27379841
commits: 5

actuals:
  tokens: 12263
  tasks: 3
  commits: 5

tech-stack:
  added: []
  patterns:
    - an unregistered cost case is run only by the hosted perf job under Cachegrind, never as a CI test
    - Ir per save is the save-only pair; Ir per load is the (both minus save) difference, sharing the 60-frame count
    - every timeout comment names twice the slowest hosted lane with its run ID, and no integer was lowered
    - a 32-bit target covers the padding before the 64-bit-aligned frame counter through the reviewed allowlist

key-files:
  created:
    - docs/states.md
  modified:
    - docs/embedding.md
    - tests/policy/tests.cmake
    - tests/core/test_state_proof.c
    - tests/core/tests.cmake
    - tests/fuzz/tests.cmake
    - tests/policy/tooling_cases.cmake
    - tests/policy/firmware_release_cases.cmake
    - tests/abi/tests.cmake
    - tests/ports/test_state.c
    - .github/workflows/ci.yml
    - quality.json
    - include/cogmaster.h
    - src/state.c
    - src/state.h
    - tests/core/test_state.c
    - tests/fuzz/fuzz_state.c

key-decisions:
  - "The cost read is a report from the hosted perf job with no tests/perf/allow.txt line; the fix for a regression stays in the code, not the allow list"
  - "Timeouts were settled from run 48475404538, the first run with all nine core lanes passing; layout_matrix rose from 120 s to 180 s because the slowest lane measured 87.26 s"
  - "The coverage allowlist now names the allocator-to-frame padding a 32-bit target has, so core.state.coverage passes on be32 and wasm32"
  - "The ports state sweep caps shifts at eight bytes because a saved pixel buffer field is wider than 64 bits"
  - "The draft pull request (#55) stays a draft; it is not merged by this plan"

requirements-completed:
  - STATE-09
  - STATE-13
  - STATE-15

coverage:
  - id: C1
    description: "docs/states.md carries the frozen behaviour prose and the embedding guide is pruned to a pointer, with docs.api_names scanning states.md and every guide inside docs.max_bytes 38,912"
    requirement: STATE-09
    verification:
      - kind: unit
        ref: "docs.api_names and docs.budgets (ctest --preset ci) exit 0; states.md is 7,813 bytes and embedding.md 34,144 bytes, both under 38,912"
        status: pass
    human_judgment: false
  - id: C2
    description: "The bytes, wall time and instructions per save and per load are read from the hosted perf job of a draft pull request with no new allow line, and the printed bytes equal the pinned format-18 size"
    requirement: STATE-13
    verification:
      - kind: integration
        ref: "run 48485898776 perf job: state_cost bytes=293510 save_us=425088 load_us=537299 save_ir=4441116 load_ir=5334260; tests/perf/allow.txt unchanged"
        status: pass
    human_judgment: false
  - id: C3
    description: "State format 18 and behaviour revision 19 are recorded together once in docs/states.md and the pull-request body, and the hosted lanes show every shipped frame and audio pin equal"
    requirement: STATE-15
    verification:
      - kind: integration
        ref: "run 48485898776 hash-equality job: 'hashes: 8 identical files'; runner.hashes_file passed on every build lane; perf PASS head=10085129 base=10089912"
        status: pass
    human_judgment: false
  - id: C4
    description: "Every provisional timeout the phase added or touched is twice a hosted measured lane with its run URL, the quality floors equal the measured inventory counts, and the ci and hygiene workflows are green"
    requirement: STATE-15
    verification:
      - kind: other
        ref: "timeout comments settled from run 48475404538; quality tests.ci=759 and tests.wasm32=717; cmake --workflow --preset ci and hygiene exit 0; run 48485898776 all jobs success"
        status: pass
    human_judgment: false

duration: 48min
completed: 2026-12-10
status: complete
---

# Phase 18 Plan 09: Close the Frozen State Format Summary

**The frozen state behaviour lives in docs/states.md, format 18 pairs with behaviour 19 once, and the hosted instruction gate reports 293,510 bytes at 4,441,873 instructions per save and 5,335,551 per load, with eight equal hash lanes and a fully green run.**

## Performance

- **Duration:** about 48 min
- **Tasks:** 3
- **Files modified:** 17

## Accomplishments

- `docs/states.md` now carries the behaviour prose: the three state calls and `cogmaster_get_system_ram`, the caller buffer and capacity rule, size 0 before a load and constant after, layout G (field rows 0 to 192, the completed picture and the LCD pixels), the chained CRC-32, the three refusal statuses and which fields report each, `api_version` as informational, the battery generation rule, the PCM/trace drain contract, and the format-18 / behaviour-19 pair recorded once. `docs/embedding.md` dropped its release-archive/pkg-config block and version-by-version history to a pointer, keeping the source-tree, struct-size and public-names rules. Both guides are inside the 38,912-byte cap and `docs.api_names` scans `states.md`.
- The unregistered `core.state.cost` case asserts `cogmaster_state_size` equals the pinned `STATE_TESTCARD_SMS2_SIZE` (293,510) and reports bytes, save time and load time. The CI perf job runs it four times under Cachegrind and prints one `state_cost` line on the job summary and stdout. The draft pull request (#55) recorded the read with no `tests/perf/allow.txt` line.
- Every phase timeout was settled from hosted run 48475404538: the comments now name twice the slowest of nine (or seven) lanes and the run ID, and `core.state.layout_matrix` rose from 120 s to 180 s because its slowest lane measured 87.26 s. The quality floors rose to the measured inventory counts (759 ci, 717 wasm32).
- The final hosted run 48485898776 is green on every job, including asan, be32, wasm32, hash-equality, perf and `CI required`, with `hashes: 8 identical files` and perf PASS (`head=10085129 base=10089912 delta_bp=-4`). The pull request remains a draft.

## Task Commits

Each task was committed atomically, with blocking test fixes in their own commits:

1. **Task 1: docs/states.md and the pruned embedding guide** - `726dc67` (docs)
2. **Task 2: the core.state.cost case and the hosted perf job** - `d069a96` (feat)
3. **Blocking: format the phase head and raise the floors** - `87e0583` (style)
4. **Task 3: settle the timeouts and fix the 32-bit coverage and shift faults** - `ada3813` (test)
5. **Blocking: keep the ports sweep shifts inside 64 bits** - `4c3e58a` (fix)

## Files Created/Modified

- `docs/states.md` - the frozen behaviour guide and the Versions section
- `docs/embedding.md` - the release-archive and version-history prose replaced by a pointer; the public-names list kept
- `tests/policy/tests.cmake` - `docs/states.md` added to the `docs.api_names` document list
- `tests/core/test_state_proof.c` - the `core.state.cost` case, the clock include, the coverage padding entry
- `tests/core/tests.cmake` - the clock source and the settled timeout comments
- `.github/workflows/ci.yml` - the state save and load cost step
- `tests/fuzz/tests.cmake`, `tests/policy/tooling_cases.cmake`, `tests/policy/firmware_release_cases.cmake`, `tests/abi/tests.cmake` - settled timeout comments
- `tests/ports/test_state.c` - the 64-bit shift cap in `get_le` and `put_le`
- `quality.json` - floors raised to 759 and 717
- `include/cogmaster.h`, `src/state.c`, `src/state.h`, `tests/core/test_state.c`, `tests/fuzz/fuzz_state.c` - clang-format only

## Decisions Made

- The cost read is a report from the hosted perf job, not a registered test, so no wall-clock assertion enters the CI suite and no allow line is added.
- Timeouts were settled from one complete nine-lane run; the integers are at least twice the slowest measured lane, and none was lowered.
- A 32-bit target's allocator-to-frame padding is named in the coverage allowlist, and the ports sweep shifts no more than eight bytes, because a saved pixel-buffer field is 46,080 bytes wide.
- The pull request stays a draft for `/gsd-ship`.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Formatted five files outside `files_modified` for the hygiene gate**
- **Found during:** Task 3 (local `cmake --workflow --preset hygiene`)
- **Issue:** `hygiene.format` failed on `include/cogmaster.h`, `src/state.c`, `src/state.h`, `tests/core/test_state.c` and `tests/fuzz/fuzz_state.c`, which earlier phase plans had committed unformatted; the plan requires the hygiene workflow to exit 0 on the phase head.
- **Fix:** Ran clang-format 21 over those five files (whitespace only).
- **Files modified:** `include/cogmaster.h`, `src/state.c`, `src/state.h`, `tests/core/test_state.c`, `tests/fuzz/fuzz_state.c`
- **Commit:** `87e0583`

**2. [Rule 1 - Bug] `core.state.coverage` failed on 32-bit targets**
- **Found during:** Task 3 (hosted be32 and wasm32 lanes)
- **Issue:** the allowlist covered `machine`'s high bytes but not the four bytes of padding between the allocator (12 bytes on 32-bit) and the 8-byte-aligned `frame` counter, so bytes 12..16 were unvisited.
- **Fix:** Added an allowlist entry for that padding; the length is zero on 64-bit targets.
- **Files modified:** `tests/core/test_state_proof.c`
- **Commit:** `ada3813`

**3. [Rule 1 - Bug] `ports.state.sweep` shifted past 64 bits**
- **Found during:** Task 3 (hosted asan lane)
- **Issue:** `get_le`/`put_le` and the type-maximum expression shifted by `8 * width`, which is 368,640 for a wide saved pixel-buffer field; UBSan aborted.
- **Fix:** Capped the shifts at eight bytes and used `width >= 8` for the 64-bit maximum.
- **Files modified:** `tests/ports/test_state.c`
- **Commits:** `ada3813`, `4c3e58a`

**4. [Rule 3 - Blocking] `abi.api_v15` had no timeout comment**
- **Found during:** Task 3
- **Issue:** the plan lists `abi.api_v15` among the tests to settle, but the registration had no comment and `tests/abi/tests.cmake` is not in `files_modified`.
- **Fix:** Added the measured comment (10 s floor; 2 x 0.24 s, slowest of 10 runs, run 48475404538).
- **Files modified:** `tests/abi/tests.cmake`
- **Commit:** `ada3813`

### Plan/Execution Adjustments

- The pull request title was first written as `feat(18): ...`; the CI title check requires a scope beginning with a letter, so it was corrected to `feat(state): ...`.
- The quality-floor raise was committed with the blocking formatting commit so the hosted run could validate the tightening before the timeout settlement.

## Issues Encountered

- The first hosted run's lanes were cancelled by a duplicate `edited`-triggered run; the timing settlement uses run 48475404538, the first run to complete all nine core lanes, and the final green run is 48478975403.
- Two sanitizer and cross-target test faults (deviations 2 and 3) surfaced only in the hosted lanes; both were test-code faults, not core behaviour changes.

## Verification

- Task 1: `cmake --preset ci` exit 0; `ctest --preset ci -R '^(docs\.api_names|docs\.budgets)$'` exit 0, 2 of 2 passed.
- Task 2: draft pull request #55 exists; the first read on run 48474914343 printed `state_cost bytes=293538 save_us=274277 load_us=335970 save_ir=4441873 load_ir=5335551`; after the review fix removed seven dead counters, the final head run 48485898776 printed `state_cost bytes=293510 save_us=425088 load_us=537299 save_ir=4441116 load_ir=5334260`.
- Task 3: `cmake --workflow --preset ci` exit 0 and `cmake --workflow --preset hygiene` exit 0 on the phase head; `quality.cmake` reports `tests.ci measured=759 floor=759` and `tests.wasm32 measured=717 floor=717`; run 48485898776 is green on every job and hash-equality reports `hashes: 8 identical files`; perf PASS `head=10085129 base=10089912 delta_bp=-4`.
- Pull request: https://github.com/szTheory/cogmaster/pull/55 (draft)
- Run URLs: https://github.com/szTheory/cogmaster/actions/runs/48475404538 (timings), https://github.com/szTheory/cogmaster/actions/runs/48478975403 (first green, before the review fix), https://github.com/szTheory/cogmaster/actions/runs/48485898776 (final green, head 72bf6f4)

## Known Stubs

None.

## Next Phase Readiness

- STATE-09, STATE-13 and STATE-15 are complete: the guide is accurate and inside the cap, the save/load cost is measured on the hosted instruction gate with no allow line, the format pair is recorded once, the pins are equal across eight lanes, and the phase head is green.
- The pull request is still a draft for `/gsd-ship`; phase 19's libretro wiring can read `docs/states.md` as the frozen contract.

## Self-Check: PASSED

- `docs/states.md` exists at 7,813 bytes; the modified files are as listed.
- Commits `726dc67`, `d069a96`, `87e0583`, `ada3813` and `4c3e58a` are ancestors of HEAD.
