---
phase: 18-the-state-format-is-frozen-and-public
plan: "04"
subsystem: state-format
tags:
  - state
  - chained-crc
  - api-version
  - refusal-status
  - format-18
  - api-15

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "01"
    provides: API 15 state size/save/load, the three appended statuses and tests/api/v15.c
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "03"
    provides: layout G and the head state size before the exact-size pin

provides:
  - one chained CRC-32 over header bytes 0-31, four zero bytes at the checksum field and body bytes 36 to the end, read-only
  - an informational api_version range-checked 1..UINT32_MAX and never a refusal key
  - a header-only refusal pass before the CRC and the SIZE/VERSION/CORRUPT status mapping
  - COGMASTER_STATE_FORMAT_VERSION 18 with behaviour revision 19
  - tests/api/v15.c pinned at format 18 and abi.api_v15 registered on ci, wasm32 and nofp

affects:
  - 18-05 (pins the exact state size and adds the fault-pair validator with the fault-frame clause of STATE-04)
  - 18-09 (records the format-18 / behaviour-19 pair in docs/states.md)

plan_head_before: f7aac1bcdafb3b0d024d0c84d975c9165c22a6f6
plan_head_after: 093af3cb6729a3a45757a18f78d3b008daf6d863
commits: 2

actuals:
  tokens: 7738
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - state_crc chains cogmaster__crc32 across the header, four zero bytes and the body, reading only, so the load buffer stays const
    - the header-only pass runs before the checksum and returns SIZE, CORRUPT or VERSION; the checksum and VALIDATE both return CORRUPT
    - the refusal sweep derives the expected status from the field name, since the header's version keys are refused by the header pass

key-files:
  created: []
  modified:
    - include/cogmaster.h
    - src/state.c
    - tests/core/test_state.c
    - tests/api/v15.c
    - tests/abi/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt
    - tests/inventory/nofp.txt
    - tests/mapper/test_eeprom.c
    - tests/mapper/test_mapper_ext.c
    - tests/io/input_cases.h
    - tests/vdp/test_background.c
    - tests/vdp/test_gg.c
    - tests/vdp/test_timing.c
    - tests/vdp/test_geometry.c
    - tests/bios/test_bios.c
    - tests/ports/test_glasses.c
    - tests/ports/test_state.c
    - tests/fuzz/fuzz_pad.c

key-decisions:
  - "The chained CRC is one static state_crc helper replacing body_crc; state_seal writes its result into bytes 32-35 and state_load compares the stored little-endian value against the same helper"
  - "api_version is written as COGMASTER_API_VERSION and range-checked only (1..UINT32_MAX); the plan's literal 0u write value would have saved an out-of-range header and made every load report CORRUPT, so the real version is written"
  - "The header-only pass returns SIZE for a wrong caller size, CORRUPT for a bad magic, and VERSION for a header size, total size, format, behaviour, profile, ROM-CRC, BIOS-CRC or boot mismatch; frame and ticks stay out of it"
  - "The chained-CRC mismatch and every VALIDATE field or cross-field failure return CORRUPT; the two NULL-argument cases stay ERR_ARGUMENT"
  - "Tests outside the plan's files_modified list that asserted ERR_ARGUMENT on a refused blob were moved to their new status class, because the status change is the point of the plan"

requirements-completed:
  - STATE-04
  - STATE-07
  - STATE-09
  - STATE-15

coverage:
  - id: D1
    description: "One chained CRC-32 covers header bytes 0-31, four zero bytes at the checksum field and body bytes 36 to the end; the helper only reads, a changed frame or ticks byte without a reseal is refused as corruption, and the unmodified state loads"
    requirement: STATE-04
    verification:
      - kind: unit
        ref: "core.state.rejects_header (ctest --preset ci) exit 0; frame byte and ticks byte refused with ERR_STATE_CORRUPT, unmodified control loads"
        status: pass
      - kind: unit
        ref: "core.state.record_sweep and core.state.round_trip (ctest --preset ci) exit 0 over the chained checksum"
        status: pass
    human_judgment: false
  - id: D2
    description: "api_version is informational and never a refusal key, a state that differs only in api_version loads, and a wrong size, a wrong version/profile and corruption each report their own status while a refused load leaves the instance byte-identical"
    requirement: STATE-07
    verification:
      - kind: unit
        ref: "core.state.rejects_header (ctest --preset ci) exit 0; api_version 14 resealed loads, buffer length reports SIZE, format 17 / header size / boot / BIOS CRC / FM unit / profile report VERSION, magic / body CRC / body byte / out-of-range report CORRUPT"
        status: pass
      - kind: unit
        ref: "core.state.record_sweep, legacy_sprite_bounds and round_trip (ctest --preset ci) exit 0 with the expected status class per field"
        status: pass
    human_judgment: false
  - id: D3
    description: "Format 18 is declared once with behaviour revision 19 unchanged, and a same-size buffer whose format byte is patched to 17 reports VERSION because the header pass runs before the checksum"
    requirement: STATE-15
    verification:
      - kind: unit
        ref: "core.state.rejects_header (ctest --preset ci) exit 0; format 17 on a same-size buffer reports ERR_STATE_VERSION"
        status: pass
      - kind: unit
        ref: "abi.api_v15 (ctest --preset ci) exit 0; COGMASTER_STATE_FORMAT_VERSION is 18 and v.state is 18"
        status: pass
      - kind: integration
        ref: "cmake --workflow --preset ci exit 0; full ctest --preset ci 745/745 passed"
        status: pass
    human_judgment: false
  - id: D4
    description: "API 15 is pinned by tests/api/v15.c and abi.api_v15 on the ci, wasm32 and nofp lanes, with the state-format pin at 18 and every existing struct offset and size still exact"
    requirement: STATE-09
    verification:
      - kind: unit
        ref: "abi.api_v15 (ctest --preset ci) exit 0; registered sorted in tests/inventory/ci.txt, tests/inventory/wasm32.txt and tests/inventory/nofp.txt and in tests/abi/tests.cmake after v14"
        status: pass
      - kind: unit
        ref: "abi.api_v14 (ctest --preset ci) exit 0; its version asserts stay >= and every offset/size pin exact"
        status: pass
    human_judgment: false

duration: 25min
completed: 2026-12-09
status: complete
---

# Phase 18 Plan 04: Chained CRC, informational api_version and the three refusal statuses Summary

**The whole state is authenticated by one chained CRC, `api_version` no longer orphans a state, a refusal says whether the size, the version or the bytes are wrong, and format 18 is declared with API 15 pinned on all three lanes.**

## Performance

- **Duration:** 25 min
- **Tasks:** 2
- **Files modified:** 19

## Accomplishments

- `state_crc` in `src/state.c` chains `cogmaster__crc32` over header bytes 0-31, four zero bytes at the checksum field and body bytes 36 to the end. It reads only, `cogmaster__state_seal` writes its result into bytes 32-35, and `cogmaster__state_load` compares the stored little-endian value against the same helper.
- `api_version` is now an informational field: it is written as `COGMASTER_API_VERSION` and range-checked only (1..UINT32_MAX), so a state whose only difference is an older API version loads.
- A header-only pass runs before the checksum. It returns `ERR_STATE_SIZE` for a wrong caller size, `ERR_STATE_CORRUPT` for a bad magic, and `ERR_STATE_VERSION` for a header size, total size, format, behaviour, profile, ROM-CRC, BIOS-CRC or boot mismatch. The chained checksum and every VALIDATE field or cross-field failure return `ERR_STATE_CORRUPT`, and a refusal changes no byte.
- `COGMASTER_STATE_FORMAT_VERSION` moves to 18; `COGMASTER_BEHAVIOUR_REVISION` stays 19.
- `tests/api/v15.c` pins format 18 and `abi.api_v15` is registered in `tests/abi/tests.cmake` and the ci, wasm32 and nofp inventories.
- `core.state.rejects_header` now asserts the status class per case with an accepted control, including a changed frame and ticks byte with no reseal, a same-size format-17 buffer reporting VERSION, and an api_version-14 state loading.

## Task Commits

1. **Task 1: Chain the CRC over header and body and make api_version informational** - `78e8ff0` (feat)
2. **Task 2: Header-only refusal pass and the three distinct statuses** - `093af3c` (feat)

**Plan metadata:** committed separately after this summary.

## Files Created/Modified

- `include/cogmaster.h` - `COGMASTER_STATE_FORMAT_VERSION` 18
- `src/state.c` - `state_crc`, the informational `api_version` visit, `header_check` and the status mapping
- `tests/core/test_state.c` - status-aware refusal helper and sweep, frame/ticks tamper, format-17 and api_version cases
- `tests/api/v15.c` - format-18 pin
- `tests/abi/tests.cmake`, `tests/inventory/ci.txt, tests/inventory/wasm32.txt and tests/inventory/nofp.txt` - `abi.api_v15`
- Other state tests - refused-blob assertions moved to the new status classes (see deviations)

## Decisions Made

- The plan's literal `api_version` visit passed `0u` as the write value; because WRITE stores that argument, it would have saved an out-of-range header. The real version is written and only the load-time range is relaxed.
- The header pass owns the version keys; the checksum and VALIDATE own corruption. The sweep derives the expected status from the field name rather than assuming one class.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] The plan's `api_version` write value would have saved an invalid header**
- **Found during:** Task 1
- **Issue:** `(void)cogmaster__sio_field(io, "api_version", 0u, 4u, 1u, UINT32_MAX)` writes `0` in the WRITE pass, and the range floor of `1` would then refuse every saved state as CORRUPT on load.
- **Fix:** Write `COGMASTER_API_VERSION` and keep the permissive range 1..UINT32_MAX, so the field is informational and every save/load round trip passes.
- **Files modified:** `src/state.c`
- **Committed in:** `78e8ff0`

**2. [Rule 1 - Bug] Refused-blob assertions outside `files_modified` expected the old `ERR_ARGUMENT`**
- **Found during:** Task 2
- **Issue:** The new distinct statuses changed the return of every refused `cogmaster__state_load`; 11 test files still asserted `ERR_ARGUMENT` (or accepted only it) and would fail the suite.
- **Fix:** Mapped each by the rule: field/cross-field and body corruption to `ERR_STATE_CORRUPT`; a profile, video-mode, boot or BIOS difference to `ERR_STATE_VERSION`; and the fuzz-pad oracle to "any refusal leaves the instance byte-identical".
- **Files modified:** `tests/mapper/test_eeprom.c`, `tests/mapper/test_mapper_ext.c`, `tests/io/input_cases.h`, `tests/vdp/test_background.c`, `tests/vdp/test_gg.c`, `tests/vdp/test_timing.c`, `tests/vdp/test_geometry.c`, `tests/bios/test_bios.c`, `tests/ports/test_glasses.c`, `tests/ports/test_state.c`, `tests/fuzz/fuzz_pad.c`
- **Verification:** full `ctest --preset ci` 745/745 passed
- **Committed in:** `093af3c`

---

**Total deviations:** 2 auto-fixed (2 Rule 1)
**Impact on plan:** Both are required for correctness; the first prevents a broken save format, the second is the intended status contract reaching its callers. No functional scope creep.

## Issues Encountered

None beyond the two deviations above.

## Verification

- Task 1: `cmake --preset ci`, build `cogmaster-test-state cogmaster-test-api-v15`, then `ctest -R '^(core\.state\.rejects_header|abi\.api_v15)$'` - exit 0, 2 of 2 passed.
- Task 2: `cmake --preset ci`, build `cogmaster-test-state`, then `ctest -R '^core\.state\.rejects_header$'` - exit 0, 1 of 1 passed.
- Full suite: `cmake --build --preset ci` exit 0, `ctest --preset ci` 745/745 passed, and `cmake --workflow --preset ci` exit 0.

## Known Stubs

None.

## Next Phase Readiness

- Format 18 is in place; plan 18-05 pins the exact size and owns the fault-pair validator (including the fault-frame clause of STATE-04).
- The format-18 / behaviour-19 pair still needs its docs sentence in plan 18-09.

## Self-Check: PASSED

- `src/state.c`, `include/cogmaster.h`, `tests/api/v15.c` and `tests/core/test_state.c` exist.
- Commits `78e8ff0` and `093af3c` are ancestors of HEAD.
