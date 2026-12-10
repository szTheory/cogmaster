---
phase: 19-save-states-in-retroarch
plan: "01"
subsystem: libretro-adapter
tags:
  - libretro
  - state
  - save-states
  - tests

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "01"
    provides: API 15 state size, save, load and the system-RAM accessor
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "09"
    provides: docs/states.md as the frozen state contract

provides:
  - libretro/libretro.c with a cached serialize_size and real serialize/unserialize
  - tests/libretro/state.h with the first in-process round-trip case
  - tests/libretro/host.c default branch asserting the real size and save/load
  - libretro.state.roundtrip registered and listed in the sorted inventory

affects:
  - 19-02 (widens the state tests to the remaining profiles and the SYSTEM_RAM export)
  - 19-03 (updates the default host branch's SYSTEM_RAM assertion)

plan_head_before: 86b738d9e96aa0e26873453cd95a9a51c2d65f38
plan_head_after: 38c36be050c1cea21c5eeea450a96d833976d225
commits: 2

actuals:
  tokens: 3400
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - the adapter caches the state size from cogmaster_state_size after a load and zeroes it at unload
    - a save writes exactly the cached size and zeroes the caller's tail; a load reads exactly the cached size and accepts a longer buffer
    - the round trip is proved through delivered frame and PCM hashes, never raw state bytes

key-files:
  created:
    - tests/libretro/state.h
  modified:
    - libretro/libretro.c
    - tests/libretro/host.c
    - tests/libretro/tests.cmake
    - tests/inventory/ci.txt

key-decisions:
  - "serialize_size is cached from cogmaster_state_size only after a successful load and refused when zero; it is never a literal"
  - "retro_serialize zeroes data[size..len) only after a successful save; a failed save leaves the buffer unchanged"
  - "retro_unserialize loads exactly serialize_size so a padded rewind buffer is accepted and its tail ignored"
  - "SET_SERIALIZATION_QUIRKS is not called; no quirk applies"
  - "The round trip compares delivered frame and PCM hashes between a straight continuation and a loaded continuation"

requirements-completed:
  - HOST-01

coverage:
  - id: C1
    description: "The adapter returns a nonzero cached size equal to a reference instance's cogmaster_state_size after a load and the same value through 60 frames, an unserialize and a reset"
    requirement: HOST-01
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro.state.roundtrip$' exit 0"
        status: pass
    human_judgment: false
  - id: C2
    description: "retro_serialize refuses NULL, a zero size and a short buffer, zeroes the tail, and two saves compare equal; retro_unserialize refuses the same three, accepts a longer buffer and loads exactly the cached size"
    requirement: HOST-01
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro.host.(xrgb8888|rgb565|gg)$' exit 0"
        status: pass
    human_judgment: false
  - id: C3
    description: "A save at frame 30 loaded into a differently advanced session continues with the straight run's 30 delivered frame hashes and PCM hash"
    requirement: HOST-01
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro.state.roundtrip$' exit 0"
        status: pass
    human_judgment: false
  - id: C4
    description: "src/state.c, src/state.h and include/cogmaster.h are byte-identical to origin/main and the adapter holds no state-size literal or SET_SERIALIZATION_QUIRKS"
    requirement: HOST-01
    verification:
      - kind: other
        ref: "git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h exit 0; grep -n 'SET_SERIALIZATION_QUIRKS\\|293510\\|293,510' libretro/libretro.c printed nothing"
        status: pass
    human_judgment: false

duration: 15min
completed: 2026-12-10
status: complete
---

# Phase 19 Plan 01: Adapter serialize size, save and load Summary

**The libretro adapter caches the core's state size at load, saves exactly that many bytes with a zeroed tail and loads exactly that many from a padded buffer, and an in-process round trip shows a loaded continuation delivers the straight run's frame and PCM hashes.**

## Performance

- **Duration:** about 15 min
- **Tasks:** 2
- **Files modified:** 5 (1 created, 4 modified)

## Accomplishments

- `libretro/libretro.c` now declares an adapter-local `serialize_size`, zeroes it in `lr_unload`, and sets it from `cogmaster_state_size(inst)` after `cogmaster_load` and `cogmaster_get_info` succeed, refusing the load when it is zero. `retro_serialize_size` returns it, so the frontend allocates once and the size is stable through frames, an unserialize and a reset.
- `retro_serialize` refuses a NULL buffer, a zero cached size and `len < serialize_size`; on success it calls `cogmaster_state_save` with exactly the cached size and zeroes `data[size..len)`. `retro_unserialize` refuses the same three, accepts a longer buffer, and calls `cogmaster_state_load` with exactly `serialize_size`. No `SET_SERIALIZATION_QUIRKS`, no literal state size, and the core files are untouched.
- `tests/libretro/state.h` adds `state_test("roundtrip")`: it derives the module profile from the AV geometry (256x192 SMS2 or 160x144 GG), requires the adapter size to equal a reference instance's `cogmaster_state_size`, covers the NULL/zero/short refusal matrix, checks the zeroed tail, equal second save and a padded load, then compares a straight 60-frame continuation against a loaded continuation at frame 30 through per-frame delivered frame hashes and a PCM hash.
- `tests/libretro/host.c` dispatches the `state` case, and its default branch now asserts a nonzero size and a successful save and load after a load instead of a zero size. `libretro.state.roundtrip` is registered with `libretro,portable` labels and listed in sorted position in `tests/inventory/ci.txt`.

## Task Commits

Each task was committed atomically:

1. **Task 1: Adapter serialize size, save and load over the public API** - `f109266` (feat)
2. **Task 2: First in-process round trip through the adapter, registered and inventoried** - `38c36be` (test)

## Files Created/Modified

- `libretro/libretro.c` - cached `serialize_size`, real `retro_serialize_size`, `retro_serialize`, `retro_unserialize`
- `tests/libretro/state.h` - the in-process adapter state round trip
- `tests/libretro/host.c` - the `state` dispatch and the default branch's real size assertions
- `tests/libretro/tests.cmake` - the `libretro.state.roundtrip` registration with its fault comment
- `tests/inventory/ci.txt` - `libretro.state.roundtrip` in sorted order

## Decisions Made

- The size is cached per successful load from the public call and refused when zero; no state byte count is written into the adapter.
- A failed serialize leaves the caller buffer unchanged; the tail is zeroed only after a successful save.
- The round trip compares delivered frame and PCM hashes only, matching the phase decision that raw state bytes belong to the core proof.

## Deviations from Plan

None - plan executed exactly as written.

## Tracer Feedback Gate

Task 1 was the tracer. Its `<verify>` re-ran end-to-end in auto mode after the commit: `cmake --preset ci` and the three module targets exited 0, and the core-untouched diff exited 0. The slice was proven before Task 2 expanded it.

## Authentication Gates

None.

## Issues Encountered

None.

## Verification

- Task 1: `cmake --preset ci` exit 0; `cmake --build --preset ci --target cogmaster_libretro cogmaster_libretro_rgb565 cogmaster_libretro_gg` exit 0; `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` exit 0; the `SET_SERIALIZATION_QUIRKS`/literal grep printed nothing (exit 1).
- Task 2: `cmake --preset ci` exit 0 (exact-match inventory accepted); host and module targets built; `ctest --preset ci -R '^(libretro\.state\.roundtrip|libretro\.host\.(xrgb8888|rgb565|gg))$' --output-on-failure` exit 0, 4 of 4 passed (state.roundtrip, host.xrgb8888, host.rgb565, host.gg).
- `libretro.state.roundtrip` runs in 0.05 s locally; the 60 s timeout is provisional and settles from the first hosted run.

## Known Stubs

None. The `RETRO_MEMORY_SYSTEM_RAM` export stays zero in the default host branch by design; plan 19-03 wires it.

## Next Phase Readiness

- HOST-01 is complete: the adapter's size, save and load are proved end-to-end in process, the core and public header are untouched, and the first state test is registered and inventoried.
- Plan 19-02 can widen the round trip to the remaining profiles and the presentation caches; plan 19-03 can add the SYSTEM_RAM export and its host-write round trip.

## Self-Check: PASSED

- `tests/libretro/state.h` exists; the modified files are as listed.
- Commits `f109266` and `38c36be` are ancestors of HEAD.
- `src/state.c`, `src/state.h` and `include/cogmaster.h` are identical to `origin/main`.
