---
phase: 18-the-state-format-is-frozen-and-public
plan: 01
subsystem: state-api
tags:
  - state
  - api-15
  - save-load
  - system-ram
  - legacy-sprites

requires:
  - phase: 16-graphics-i-and-ii-draw
    provides: state format 17 and behaviour revision 19, including the widened sprite slots and the legacy sprite scan that writes the saved fields
  - phase: 17-re-run-merge-and-clean-state
    provides: the branch the plan executes on and the live timeout and roster state it left behind

provides:
  - public API 15 with cogmaster_state_size, cogmaster_state_save, cogmaster_state_load and cogmaster_get_system_ram as thin forwarders over the internal visitor
  - the three appended refusal statuses 10, 11 and 12 and the tests/api/v15.c pin file that abi.api_version reads
  - core.state.public_roundtrip proving the caller-buffer path equal on picture and PCM and allocating nothing
  - core.state.system_ram_persist proving a host write survives save/load and the pointer is stable across loads and both resets
  - the true saved-offset account in src/internal.h and src/state.c and the tightened legacy fifth-match rule with an accepted neighbour

affects:
  - 18-04 (extends tests/api/v15.c to format 18 and registers abi.api_v15)
  - 18-06 and later state proof plans

plan_head_before: 7a299be20a156b12350be8351cfe202a36ca6564
plan_head_after: 1b688b2f3b85e96586ad59eabe9fff625a5c9594
commits: 2

actuals:
  tokens: 7019
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - the public state functions only reject a NULL instance themselves and otherwise forward to cogmaster__state_* in src/state.c
    - the system-RAM pointer discards const by copying the pointer through memcpy, as state.c walkable does, rather than a cast
    - a legacy fifth-match record loads only when sprite_overflow equals sprite_scanned

key-files:
  created:
    - tests/api/v15.c
  modified:
    - include/cogmaster.h
    - src/instance.c
    - src/state.h
    - src/internal.h
    - src/state.c
    - tests/api/v14.c
    - tests/core/test_state.c
    - tests/core/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt
    - docs/embedding.md

key-decisions:
  - "The public header declares API 15 and the three appended statuses; STATE_FORMAT_VERSION stays 17 and BEHAVIOUR_REVISION stays 19 for this plan, so tests/api/v15.c pins format 17 until plan 18-04 moves it to 18"
  - "tests/api/v15.c is created but not registered as an executable; abi.api_version only reads the file, and plan 18-04 adds the abi.api_v15 target once the format-18 assertion is in place"
  - "The existing accepted bounds case 'fifth match 32 after five SAT reads' (overflow 32, scanned 5) cannot load under the tightened rule, so it became 'fifth match 32 on the 32nd SAT read' (overflow 32, scanned 32) to keep the high-bound accepted neighbour"

requirements-completed:
  - STATE-09
  - STATE-10
  - TUNE-18

coverage:
  - id: D1
    description: "API 15 exposes size, save and load over a caller-owned buffer; the tracer sizes, saves into a poisoned buffer with a 16-byte tail, loads into a fresh instance, runs one frame and matches the straight run's picture and PCM, with the allocator count unchanged"
    requirement: STATE-09
    verification:
      - kind: unit
        ref: "core.state.public_roundtrip (ctest --preset ci) exit 0"
        status: pass
      - kind: unit
        ref: "abi.api_v14 exit 0 after loosening only the four version asserts"
        status: pass
      - kind: unit
        ref: "abi.api_version exit 0 with tests/api/v15.c present"
        status: pass
      - kind: other
        ref: "docs.api_names exit 0 with the four functions and three statuses named in docs/embedding.md"
        status: pass
    human_judgment: false
  - id: D2
    description: "cogmaster_get_system_ram returns ERR_NO_CONTENT with zeroed outputs before a load, then the writable 8 KiB pointer; a sentinel written through it survives a save and a load, and the pointer is unchanged across two loads and both resets"
    requirement: STATE-10
    verification:
      - kind: unit
        ref: "core.state.system_ram_persist (ctest --preset ci) exit 0"
        status: pass
    human_judgment: false
  - id: D3
    description: "the saved-offset comments agree with the struct order and a legacy fifth-match record loads only when overflow equals the SAT reads taken, with a refused early match and an accepted last-read neighbour"
    requirement: TUNE-18
    verification:
      - kind: unit
        ref: "core.state.legacy_sprite_bounds (ctest --preset ci) exit 0"
        status: pass
      - kind: unit
        ref: "core.state.legacy_roundtrip and core.state.round_trip (ctest --preset ci) exit 0"
        status: pass
    human_judgment: false
  - id: D4
    description: "the whole hosted ci workflow exits 0 on the plan head"
    verification:
      - kind: integration
        ref: "cmake --workflow --preset ci exit 0"
        status: pass
    human_judgment: false

duration: 8min
completed: 2026-12-10
status: complete
---

# Phase 18 Plan 01: Public API 15 state size/save/load and the system-RAM accessor Summary

**A host can size, save and load a state through API 15 over its own buffer and keep a stable, writable 8 KiB system-RAM pointer whose bytes survive save and load.**

## Performance

- **Duration:** 8 min
- **Started:** 2026-12-10T02:29:00Z
- **Completed:** 2026-12-10T02:37:00Z
- **Tasks:** 2
- **Files modified:** 12

## Accomplishments

- API 15 in `include/cogmaster.h`: four public functions, three appended refusal statuses, and no change to format 17 or behaviour 19 in this plan.
- `src/instance.c` implements the four functions as thin forwarders; only the NULL-instance cases are handled there, and save/load allocate nothing.
- `tests/api/v15.c` exists and pins API 15, the statuses, the NULL-instance calls and every v14 struct size and offset, so `abi.api_version` passes.
- `core.state.public_roundtrip` proves the caller-buffer path end to end: tail poison untouched, allocator count flat, picture and PCM equal one frame after the load.
- `core.state.system_ram_persist` proves the sentinel and marker survive save/load and the accessor pointer is identical across two loads, a soft reset and a power reset.
- TUNE-18: the offset comments now say `attr` before `cram` moved `cram`, `vram` and later offsets at format 17, and the legacy fifth match loads only when `overflow == scanned`.

## Task Commits

Each task was committed atomically:

1. **Task 1: Public API 15 state size/save/load and system-RAM accessor over a caller buffer** - `ef6f8c3` (feat)
2. **Task 2: TUNE-18 correct saved-offset comments and tighten the legacy sprite-overflow record** - `1b688b2` (fix)

**Plan metadata:** committed separately after this summary.

## Files Created/Modified

- `include/cogmaster.h` - API 15, three statuses, four function declarations
- `src/instance.c` - the four public forwarders, with the writable RAM view copied out of const
- `src/state.h` - the header comment now names the public forwarders
- `src/internal.h` - true account of the sprite slot offsets
- `src/state.c` - same account in the file header and the tightened legacy overflow rule
- `tests/api/v14.c` - four version asserts loosened to `>=`, every offset and size pin kept exact
- `tests/api/v15.c` - the API 15 pin file
- `tests/core/test_state.c` - the two new cases, counting allocator, picture/PCM comparison and the TUNE-18 bounds cases
- `tests/core/tests.cmake` - the two cases registered with a fault-prevention comment
- `tests/inventory/ci.txt`, `tests/inventory/wasm32.txt` - sorted rows for the two new tests
- `docs/embedding.md` - one paragraph naming the four functions and three statuses

## Decisions Made

- Format 17 and behaviour 19 stay unchanged; only API version moves to 15. Plan 18-04 rewrites `tests/api/v15.c` to format 18 and registers the executable.
- `cogmaster_get_system_ram` reports `ERR_NO_CONTENT` before a load (not `ERR_ARGUMENT`), matching the battery-accessor shape and the plan's locked contract.
- The existing high-bound accepted bounds case was retargeted to `overflow == scanned` rather than deleted, so a valid maximum fifth match still loads.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] A cast dropped const and failed `-Wcast-qual`**
- **Found during:** Task 1 build
- **Issue:** `*data = (uint8_t *)(void *)m->ram` on a const instance is a const-dropping cast, which the project's `-Werror -Wcast-qual` rejects.
- **Fix:** Copy the array pointer's value through `memcpy` into a `uint8_t *`, the same technique `src/state.c` uses in `walkable`.
- **Files modified:** `src/instance.c`
- **Verification:** `cmake --build --preset ci` exit 0
- **Committed in:** `ef6f8c3` (Task 1 commit)

**2. [Rule 1 - Bug] The tightened rule made one existing accepted bounds case unloadable**
- **Found during:** Task 2
- **Issue:** The plan's new rule accepts a legacy record only when `overflow == scanned`, but the existing accepted case "fifth match 32 after five SAT reads" sets `overflow` 32 and `scanned` 5, so the loader would now refuse it while the case expected acceptance.
- **Fix:** Retarget that case to `overflow` 32 and `scanned` 32, renamed "fifth match 32 on the 32nd SAT read", keeping a valid accepted neighbour at the 32 bound. The two cases the plan adds are present unchanged.
- **Files modified:** `tests/core/test_state.c`
- **Verification:** `core.state.legacy_sprite_bounds` exit 0
- **Committed in:** `1b688b2` (Task 2 commit)

---

**Total deviations:** 2 auto-fixed (2 Rule 1)
**Impact on plan:** Both are required for correctness (the build and the loader's new truth). No scope creep.

## Issues Encountered

None beyond the two deviations above.

## User Setup Required

None - no external service configuration required.

## Verification

- Task 1: `cmake --preset ci`, build `cogmaster-test-state cogmaster-test-api-v14`, then `ctest -R '^(core\.state\.(public_roundtrip|system_ram_persist)|abi\.(api_v14|api_version))$'` - exit 0, 4 of 4 passed.
- Tracer gate: the same verify re-run end to end after the Task 1 commit - exit 0, 4 of 4 passed.
- Task 2: build `cogmaster-test-state`, then `ctest -R '^core\.state\.legacy_sprite_bounds$'` - exit 0, 1 of 1 passed. Related `core.state.{round_trip,legacy_roundtrip}` - exit 0, 4 of 4 passed.
- `docs.api_names` and `abi.api_version` - exit 0.
- `cmake --workflow --preset ci` on the plan head - exit 0.

## Known Stubs

None.

## Next Phase Readiness

- The public API 15 surface and its pin file exist; plan 18-04 changes the `tests/api/v15.c` format assert to 18 and registers `abi.api_v15`.
- No saved offset or size changed in this plan, so the later format-18 work still owns the exact state size pin.

## Self-Check: PASSED

- `include/cogmaster.h`, `src/instance.c`, `tests/api/v15.c`, `tests/core/test_state.c` exist.
- Commits `ef6f8c3` and `1b688b2` are ancestors of HEAD.
