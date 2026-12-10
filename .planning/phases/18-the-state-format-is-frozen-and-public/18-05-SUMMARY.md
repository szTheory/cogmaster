---
phase: 18-the-state-format-is-frozen-and-public
plan: "05"
subsystem: state-format
tags:
  - state
  - fault-validation
  - trace
  - battery-generation
  - exact-size
  - format-18

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "04"
    provides: the chained CRC, the header-only refusal pass and the three refusal statuses
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "03"
    provides: layout G and the head state size before the exact-size pin

provides:
  - the static seven-pair (device, kind) fault table and the width-8 / saved-frame fault checks
  - trace_pending and trace_dropped cleared on APPLY beside the PCM counters
  - the battery generation out of the blob, advancing once only when the restored span differs
  - tests/core/state_size.h with the exact format-18 test-card SMS2 size (293538 bytes)
  - core.state.fault_table, core.state.trace_cleared and core.state.battery_flush

affects:
  - 18-06 (the draining-host fork test completes STATE-06)
  - 18-09 (records the format-18 size and the generation rule in the release notes)

plan_head_before: d83d7cfb9c0386a68b3649a0986bd60d9ed63271
plan_head_after: 9c77d41b676512dbbc2c7d17f218cdad3a2f46bc
commits: 2

actuals:
  tokens: 7928
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - the fault validator mirrors the call sites of cogmaster__bus_fault and cogmaster__bus_ed_undefined in one static table
    - the mapper visitor tracks a byte diff inside the battery span during APPLY and advances the generation once
    - the proof test links runner/save.c so a real host flush is exercised and read back from disk

key-files:
  created:
    - tests/core/state_size.h
  modified:
    - src/state.c
    - tests/core/test_state.c
    - tests/core/test_state_proof.c
    - tests/core/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt
    - tests/mapper/test_battery.c
    - tests/bios/test_bios.c
    - docs/audio.md
    - docs/saves.md

key-decisions:
  - "The seven recordable pairs are exactly the call sites: (CPU,ED_UNDEFINED), (CART/RAM,UNMAPPED_WRITE), (CART/RAM,UNMAPPED_READ), (MAPPER,MAPPER_RANGE), (VDP,UNSUPPORTED_VIDEO_MODE); ROM_WRITE has no call site and is absent"
  - "The generation is not serialised; APPLY advances it once only when a byte inside cogmaster__battery_length(m) changes, so battery.generation's post-load value is 4 (only grows)"
  - "The exact format-18 test-card SMS2 blob size is measured after the last blob change at 293538 bytes (8 smaller than the pre-removal head) and pinned by a test rather than derived"
  - "STATE-06's trace-clear and documentation half lands here; its draining-host fork test is plan 18-06, so STATE-06 stays pending until then"

requirements-completed:
  - STATE-05
  - STATE-08

coverage:
  - id: D1
    description: "A saved fault record loads only when present is 0, or when its (device, kind) pair is one of the seven the core records, its width is 8 and its frame is at or before the saved frame; every recordable pair passes and every other pair, width 7 or 9, or a later frame is refused, with an equal frame accepted"
    requirement: STATE-05
    verification:
      - kind: unit
        ref: "core.state.fault_table (ctest --preset ci) exit 0; seven pairs accepted, an outside pair and widths 7/9 and a later frame refused with the instance unchanged"
        status: pass
      - kind: unit
        ref: "core.fault.state_round_trip (ctest --preset ci) exit 0; a width-8 CPU ED fault round-trips and the old width-1 RAM record is refused byte-identically"
        status: pass
    human_judgment: false
  - id: D2
    description: "A load clears the pending and dropped trace records beside the PCM counters, and docs/audio.md states that a host drains cogmaster_get_audio and cogmaster_get_audio_trace before saving and after loading"
    requirement: STATE-06
    verification:
      - kind: unit
        ref: "core.state.trace_cleared (ctest --preset ci) exit 0; after records exist, a save, a run and a load report written == 0 and dropped == 0"
        status: pass
      - kind: integration
        ref: "cmake --workflow --preset ci exit 0; full suite green"
        status: pass
    human_judgment: false
  - id: D3
    description: "The battery generation leaves the blob and a load advances it once only when the restored span differs; a real save, play, load and flush writes the restored bytes to the file, and 600 no-op loads move neither the span, the counter nor the file"
    requirement: STATE-08
    verification:
      - kind: unit
        ref: "core.state.battery_flush (ctest --preset ci) exit 0; the flushed file holds the restored-plus-new bytes and the 600-load rewind leaves generation, span and file unchanged"
        status: pass
      - kind: unit
        ref: "battery.generation (ctest --preset ci) exit 0; the post-load generation is the only-grows value 4"
        status: pass
      - kind: unit
        ref: "bios.equivalence (ctest --preset ci) exit 0; eq_compared no longer names battery_generation and pins 87 compared names"
        status: pass
    human_judgment: false
  - id: D4
    description: "After the generation removal the exact format-18 test-card SMS2 blob size is measured and pinned in tests/core/state_size.h and asserted by a test that runs on the phase head and every lane"
    requirement: STATE-05
    verification:
      - kind: unit
        ref: "core.state.public_roundtrip (ctest --preset ci) exit 0; cogmaster_state_size equals STATE_TESTCARD_SMS2_SIZE (293538)"
        status: pass
    human_judgment: false

duration: 45min
completed: 2026-12-09
status: complete
---

# Phase 18 Plan 05: Fault Table, Trace Clear, Generation Rule and Exact Size Summary

**A re-sealed state can no longer forge a fault pair, a load empties the trace and discards pending PCM, the battery generation leaves the blob and only grows on changed bytes, and the exact format-18 size is pinned at 293538 bytes.**

## Performance

- **Duration:** about 45 min
- **Tasks:** 2
- **Files modified:** 11 (1 created)

## Accomplishments

- `src/state.c` gains the static seven-pair `state_fault_pairs` table mirroring every `cogmaster__bus_fault` and `cogmaster__bus_ed_undefined` call site. `fault_io` now takes the header time and, when a fault is present, requires width 8, a table pair and `fault_frame <= saved frame`. Every other pair, a narrower or wider access and a future frame are refused in VALIDATE, so APPLY never runs.
- `core.state.fault_table` proves all seven pairs load (equal frame accepted) and an outside pair, widths 7 and 9 and a later frame are refused with the instance byte-identical. `core.fault.state_round_trip` now records a width-8 CPU `$ED` fault at the saved frame and keeps the old width-1 RAM overflow record as a refused negative control.
- `synth_io`'s APPLY branch clears `trace_pending` and `trace_dropped` beside `pcm_frames`/`pcm_read`, so no record from the discarded timeline reaches a draining host. `docs/audio.md` states the drain-before-save / drain-after-load contract.
- `mapper_io` drops the `battery_generation` visit; during APPLY it tracks whether any byte inside `cogmaster__battery_length(m)` changed and advances `m->cart.generation` once only then. `battery.generation` now expects the only-grows post-load value 4, and `tests/bios/test_bios.c` drops the name from `eq_compared` and pins 87 compared names.
- `tests/core/state_size.h` pins the measured exact format-18 test-card SMS2 size, 293538 bytes (the pre-removal head was 293546; the generation's 8 bytes left the blob). `core.state.public_roundtrip` asserts it.
- `core.state.trace_cleared` and `core.state.battery_flush` run in `test_state_proof`, which now links `runner/save.c` for a real flush. `battery_flush` loads the owned `battery.sms` fixture, saves, changes a byte through the guest, saves and loads an internal state, flushes twice and reads the file back; 600 no-op loads leave the span, the generation and the file unchanged.

## Task Commits

Each task was committed atomically:

1. **Task 1: Validate the fault record against the seven recordable pairs** - `c0d6559` (feat)
2. **Task 2: Clear the trace on apply, move the battery generation out of the blob, and prove both** - `9c77d41` (feat)

**Plan metadata:** committed after this summary.

## Files Created/Modified

- `tests/core/state_size.h` - exact format-18 test-card SMS2 size, 293538
- `src/state.c` - fault table and checks, trace clear on APPLY, generation out of the blob
- `tests/core/test_state.c` - `core.state.fault_table`, recordable round-trip fault, exact-size pin
- `tests/core/test_state_proof.c` - `core.state.trace_cleared`, `core.state.battery_flush`
- `tests/core/tests.cmake` - the three registrations, runner save linkage, state-saves directory
- `tests/inventory/ci.txt and tests/inventory/wasm32.txt` - the three test names, sorted
- `tests/mapper/test_battery.c` - post-load generation 4 with its contract comment
- `tests/bios/test_bios.c` - `battery_generation` removed, 87 compared names
- `docs/audio.md` - drain PCM and trace before saving and after loading
- `docs/saves.md` - the generation is not in the blob; a load restores old bytes and advances only on a difference

## Decisions Made

- The generation bump uses the byte diff inside the battery span, not a restored counter; the span is empty on boards without known persistence, so it never advances there.
- The exact size is measured, not derived: 293538 bytes, pinned in `state_size.h` and asserted on every lane.
- STATE-06 is not marked complete here: its trace-clear and docs half lands now, but the draining-host fork test is plan 18-06.

## Deviations from Plan

None - plan executed exactly as written. The two tasks share `src/state.c`, `tests/core/test_state.c` and the two inventories; those overlapping files were staged hunk-by-hunk (and the inventory files via intermediate blobs) so each task's commit is buildable and carries only its own changes.

## Issues Encountered

None.

## Verification

- Task 1: `cmake --preset ci`; build `cogmaster-test-state`; `ctest --preset ci -R '^core\.(state\.fault_table|fault\.state_round_trip)$'` - exit 0, 2 of 2 passed.
- Task 2: build `cogmaster-test-state cogmaster-test-state-proof cogmaster-test-battery`; `ctest --preset ci -R '^(core\.state\.(trace_cleared|battery_flush|round_trip)|battery\.generation)$'` - exit 0, 4 of 4 passed.
- Broader: `ctest --preset ci -R '^(core\.(state|fault)|battery\.)'` - exit 0, 23 of 23; `bios.equivalence*` - exit 0, 3 of 3.
- Full workflow: `cmake --workflow --preset ci` completed all five steps and exited 0.

## Known Stubs

None.

## Next Phase Readiness

- The fault validator, trace clear, generation rule and exact size pin are in place; format 18 no longer changes in this phase.
- STATE-06 remains pending for the draining-host fork test in plan 18-06 (which will compare a draining host with the straight run).

## Self-Check: PASSED

- `src/state.c`, `tests/core/state_size.h`, `tests/core/test_state_proof.c`, `tests/core/tests.cmake`, `docs/audio.md` and `docs/saves.md` exist.
- Commits `c0d6559` and `9c77d41` are ancestors of HEAD.
