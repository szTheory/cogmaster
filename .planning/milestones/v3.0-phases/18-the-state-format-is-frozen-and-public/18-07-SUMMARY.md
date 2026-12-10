---
phase: 18-the-state-format-is-frozen-and-public
plan: "07"
subsystem: state-format
tags:
  - state
  - rewind
  - run-ahead
  - determinism
  - allocator

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "06"
    provides: the every-frame fork proof and the public state size, save and load
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "01"
    provides: API 15 cogmaster_state_size, cogmaster_state_save and cogmaster_state_load

provides:
  - core.state.rewind, a 16-slot preallocated ring proving 1 to 16 back-steps replay equal
  - core.state.runahead, single- and second-instance run-ahead equal to the straight run
  - a flat allocator count across both loops

affects:
  - 18-08 (both proofs run beside the state fuzz target)
  - 19 and 20 (host rewind and run-ahead rest on this in-process proof)

plan_head_before: 8b56f89
plan_head_after: 0fe5b4f9a3c5703c04cde1509b99a6b34da7b96e
commits: 2

actuals:
  tokens: 3400
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - the rewind ring is one caller-allocated buffer of 16 state sizes, filled at frame boundaries
    - a replay loads slot (frame + 1 - back) and runs `back` drained frames before comparing one crop and PCM hash
    - run-ahead compares each real frame with a straight instance in lockstep, in both host modes
    - the allocator count is captured after setup and asserted flat across each loop

key-files:
  created: []
  modified:
    - tests/core/test_state_proof.c
    - tests/core/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "The ring is allocated once through the caller's counting allocator before the measured loop, so the loop itself is allocation-free"
  - "Each checked frame saves its boundary state before running the straight frame, so the 16-slot window holds frames f down to f-15 while back 1 to 16 replays from (f + 1 - back)"
  - "Run-ahead uses four instances: straight, the single-instance host, the second-instance host and the speculative second instance, each advancing one frame per iteration"
  - "Every speculative frame is run through a stop-reporting drain helper and asserted COGMASTER_STOP_FRAME; its PCM is drained into a dedicated buffer"

requirements-completed:
  - STATE-13

coverage:
  - id: C1
    description: "A 16-state preallocated rewind ring steps back 1 to 16 times, replays to the same frame, and equals the straight run on crop and PCM hashes with a flat allocator count"
    requirement: STATE-13
    verification:
      - kind: unit
        ref: "core.state.rewind (ctest --preset ci) exit 0; 16 checked frames x 16 back-steps, allocator flat, 0.74 s local"
        status: pass
    human_judgment: false
  - id: C2
    description: "Run-ahead in single-instance and second-instance modes equals the straight run on picture and drained PCM, every speculative step stops at COGMASTER_STOP_FRAME, and the allocator count is flat"
    requirement: STATE-13
    verification:
      - kind: unit
        ref: "core.state.runahead (ctest --preset ci) exit 0; 32 frames in both modes, stop reason asserted every step, allocator flat, 0.16 s local"
        status: pass
    human_judgment: false
  - id: C3
    description: "Both proofs use only the public API; no rewind ring or run-ahead loop is added to the core"
    requirement: STATE-13
    verification:
      - kind: unit
        ref: "tests/core/test_state_proof.c calls only cogmaster_state_size/save/load, cogmaster_run_frame and cogmaster_get_audio/get_frame; src/ is untouched (git diff has no src path)"
        status: pass
    human_judgment: false

duration: 25min
completed: 2026-12-09
status: complete
---

# Phase 18 Plan 07: Rewind Ring and Run-Ahead Proof Summary

**A host can rewind 16 preallocated states and run ahead in single- or second-instance mode, and every shown picture and drained PCM equals the straight run with the allocator untouched.**

## Performance

- **Duration:** about 25 min
- **Tasks:** 2
- **Files modified:** 4

## Accomplishments

- `core.state.rewind` runs the test card to frame 32, fills a 16-slot ring from one caller-allocated buffer of `16 * cogmaster_state_size`, then at each of 16 checked frames saves the boundary state, runs the straight frame and replays back 1 to 16 steps from `(frame + 1 - back)`, comparing the crop and drained-PCM FNV-1a hashes with the straight run. The allocator count captured after the single ring allocation is asserted flat across the loop.
- `core.state.runahead` runs 32 frames in lockstep with a straight reference. In single-instance mode it saves, runs one speculative frame, loads back and runs the real frame; in second-instance mode it saves, loads into a second instance for the speculative frame, then runs the real frame on the host instance. Every speculative step reports `COGMASTER_STOP_FRAME` through a stop-reporting drain helper, and every real frame matches the straight crop and PCM.
- Both cases are registered in `tests/core/tests.cmake` with a `# Fault prevented:` comment and a provisional timeout, and sorted into both `ci.txt` and `wasm32.txt`.

## Task Commits

Each task was committed atomically:

1. **Task 1: The 16-state rewind ring** - `d7e868a` (feat)
2. **Task 2: Run-ahead in single- and second-instance modes** - `0fe5b4f` (feat)

**Plan metadata:** committed after this summary.

## Files Created/Modified

- `tests/core/test_state_proof.c` - `pcm_hash`, `run_frame_drained_stop`, `rewind_case`, `runahead_case`, the two `main` cases
- `tests/core/tests.cmake` - two registrations with fault comments and provisional timeouts
- `tests/inventory/ci.txt` - `core.state.rewind` and `core.state.runahead`, sorted
- `tests/inventory/wasm32.txt` - the same two names, sorted

## Decisions Made

- The ring is allocated once before the measured loop, so a per-step allocation would move the count and fail.
- The checked frame saves its own boundary state before running, keeping the 16-slot window at frames f down to f-15 while the back-steps read `(f + 1 - back)`.
- Run-ahead keeps four instances so the single- and second-instance paths never rewind each other; each advances exactly one real frame per iteration.
- Speculative PCM is drained into a dedicated `pcm_c` buffer so it cannot mask a real frame's comparison.

## Deviations from Plan

None - plan executed exactly as written. The two tasks share the four files, so the work was written once and committed in two stages: Task 1's files were committed, then Task 2's additions were restored and committed.

## Issues Encountered

None.

## Verification

- Task 1: `cmake --preset ci`, build `cogmaster-test-state-proof`, `ctest --preset ci -R '^core\.state\.rewind$'` - exit 0, 1 of 1 passed (0.74 s).
- Task 2: `cmake --preset ci`, build `cogmaster-test-state-proof`, `ctest --preset ci -R '^core\.state\.runahead$'` - exit 0, 1 of 1 passed (0.16 s).
- Broader: `ctest --preset ci -R '(state|api)'` - exit 0, 60 portable tests among others passed.
- Overall: `cmake --workflow --preset ci` - exit 0, 753 of 753 tests passed.

## Known Stubs

None.

## Next Phase Readiness

- STATE-13 is complete on the native lane; the wasm32 subset picks up both names through the inventory and is settled by the phase verification workflow.
- No core rewind or run-ahead code was added, so phase 19's libretro wiring and phase 20's hosted behaviour remain the only places a host loop is built.

## Self-Check: PASSED

- All four modified files and this summary exist.
- Commits `d7e868a` and `0fe5b4f` are ancestors of HEAD.
