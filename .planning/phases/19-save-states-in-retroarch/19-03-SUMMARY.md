---
phase: 19-save-states-in-retroarch
plan: "03"
subsystem: libretro-adapter
tags:
  - libretro
  - state
  - save-states
  - system-ram
  - tests

requires:
  - phase: 19-save-states-in-retroarch
    plan: "02"
    provides: the multi-module state harness and the presentation-cache proof
  - phase: 18
    provides: cogmaster_get_system_ram and the state calls (API 15)

provides:
  - libretro/libretro.c with one lr_system_ram helper used by both memory callbacks
  - tests/libretro/state.h with the system_ram case and the host-write round trip
  - tests/libretro/host.c and tests/libretro/battery.h asserting the real SYSTEM_RAM export
  - tests/libretro/tests.cmake registering libretro.state.system_ram
  - tests/inventory/ci.txt with the row in sorted order

affects:
  - 19-04 (the .info claim savestate_features=serialized maps to libretro.state.system_ram)
  - phase 20 (the real RetroArch run consumes the memory descriptor)

plan_head_before: 33d15e80c9e05cd901dd88ad9f50db51339b189a
plan_head_after: c99f45c6b72a5b8b0708003c4d0fc825affbc0c7
commits: 2

actuals:
  tokens: 2648
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - the adapter fetches the RAM pointer and length from the accessor on every call
    - a host write between frames round-trips through serialize and unserialize
    - the expected RAM length comes from the library accessor for the same card, never a literal

key-files:
  modified:
    - libretro/libretro.c
    - tests/libretro/state.h
    - tests/libretro/host.c
    - tests/libretro/battery.h
    - tests/libretro/tests.cmake
    - tests/inventory/ci.txt

key-decisions:
  - "One lr_system_ram helper zeroes its outputs and returns 0 unless loaded and the accessor returns COGMASTER_STATUS_OK; both memory callbacks test RETRO_MEMORY_SYSTEM_RAM first and fall through to lr_battery"
  - "The test derives the machine from the loaded module's av geometry and takes the expected 8192-byte length from the library accessor for the same card"
  - "Pointer equality is asserted across repeated adapter calls, because a separately created reference instance owns a different heap address; the adapter must never cache, so every call must agree"

requirements-completed:
  - HOST-02

coverage:
  - id: D1
    description: "RETRO_MEMORY_SYSTEM_RAM is NULL/0 before a load and after an unload, and non-NULL with length 8192 equal to the library accessor's for the same card after a load"
    requirement: HOST-02
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.state\\.system_ram$' exit 0"
        status: pass
    human_judgment: false
  - id: D2
    description: "The exported pointer and length are unchanged across a frame, a state load, and an unload/reload, and repeated calls agree because the pointer is never cached"
    requirement: HOST-02
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.state\\.system_ram$' exit 0"
        status: pass
    human_judgment: false
  - id: D3
    description: "A host write of 0xA5 at RAM offset 0x1F00 between frames survives serialize, a zeroing of the host view, and unserialize, with the pointer and length unchanged"
    requirement: HOST-02
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.state\\.system_ram$' exit 0"
        status: pass
    human_judgment: false
  - id: D4
    description: "RETRO_MEMORY_SAVE_RAM (known none on the test card) and RETRO_MEMORY_RTC still return NULL/0; the battery descriptor path is unchanged"
    requirement: HOST-02
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.span\\.' exit 0"
        status: pass
    human_judgment: false
  - id: D5
    description: "The default host branch and both battery tests require a non-NULL 8192-byte SYSTEM_RAM after a load; no registered test still asserts a zero SYSTEM_RAM after a load"
    requirement: HOST-02
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^(libretro\\.host\\.(xrgb8888|rgb565|gg)|libretro\\.battery\\.(sms2|gg))$' exit 0"
        status: pass
    human_judgment: false
  - id: D6
    description: "The full CI workflow still passes with the new export and the updated default and battery assertions"
    requirement: HOST-02
    verification:
      - kind: integration
        ref: "cmake --workflow --preset ci exit 0 (759 of 759 tests passed)"
        status: pass
    human_judgment: false

duration: 1min
completed: 2026-12-10
status: complete
---

# Phase 19 Plan 03: System-RAM export and host-write round trip Summary

**The adapter exports the inline 8 KiB work RAM through `cogmaster_get_system_ram` on every call: NULL/0 before a load and after an unload, 8192 bytes and a stable address after a load, and a host write at 0x1F00 comes back through serialize/unserialize.**

## Performance

- **Duration:** about 1 min
- **Started:** 2026-12-10T08:04:00Z
- **Completed:** 2026-12-10T08:05:50Z
- **Tasks:** 2
- **Files modified:** 6

## Accomplishments

- `libretro/libretro.c` gained one `lr_system_ram` helper over `cogmaster_get_system_ram`. It zeroes both outputs and returns 0 unless a game is loaded and the accessor returns `COGMASTER_STATUS_OK`; `retro_get_memory_data` and `retro_get_memory_size` test `RETRO_MEMORY_SYSTEM_RAM` first and fall through to the existing battery descriptor for everything else. No static or instance field stores the pointer.
- `tests/libretro/state.h` gained a `system_ram` case. It asserts NULL/0 before a load, derives the expected length from a reference `cogmaster` loaded with the same no-content media (8192), and checks the adapter pointer is non-NULL with that length. It runs a frame and re-checks the pair, writes `0xA5` at RAM offset `0x1F00`, serializes, zeroes the byte through the host view, unserializes and requires the sentinel, pointer and length back. An unload must clear the export; a reload must give a fresh non-NULL 8192-byte pair that survives a state load. `RETRO_MEMORY_SAVE_RAM` (known none) and `RETRO_MEMORY_RTC` stay NULL/0.
- `tests/libretro/host.c`'s default branch now requires a non-NULL 8192-byte `SYSTEM_RAM` after `p_load_game(NULL)` while keeping the save-RAM checks, and its comment says save states and the system-RAM export both work.
- `tests/libretro/battery.h` now requires a non-NULL 8192-byte `SYSTEM_RAM` after a load for both the Master System and Game Gear fixtures, keeping the RTC NULL/0 check.
- `libretro.state.system_ram` is registered on `cogmaster_libretro` with `libretro,portable` labels and a 60 s provisional timeout, and its row is in sorted inventory order.

## Task Commits

Each task was committed atomically:

1. **Task 1: One SYSTEM_RAM helper over cogmaster_get_system_ram** - `c564749` (feat)
2. **Task 2: Host-write round trip through SYSTEM_RAM and serialize** - `c99f45c` (test)

**Plan metadata:** committed with this SUMMARY (docs).

## Files Created/Modified

- `libretro/libretro.c` - `lr_system_ram`, the SYSTEM_RAM-first dispatch, unchanged battery path
- `tests/libretro/state.h` - the `system_ram` case and the host-write round trip
- `tests/libretro/host.c` - default branch asserts the real export
- `tests/libretro/battery.h` - battery tests assert the real export for both machines
- `tests/libretro/tests.cmake` - `libretro.state.system_ram` registration with fault and timeout comments
- `tests/inventory/ci.txt` - the new row in sorted order

## Decisions Made

- The helper zeroes its outputs itself even though the accessor already does, so a failure path can never hand a host a non-zero length with a NULL pointer.
- The test derives the expected length from a reference `cogmaster` loaded with the same no-content media, so no 8192 literal drives the adapter assertion.
- Pointer equality is asserted across repeated adapter calls rather than against the reference instance: two `cogmaster` instances own different heap addresses, and the invariant under test is that the adapter never caches and the inline array's address is stable.

## Deviations from Plan

None - plan executed exactly as written.

## Authentication Gates

None.

## Issues Encountered

None.

## Known Stubs

None.

## Threat Flags

None. The export is a read-only dispatch over an existing accessor; the battery path and every other id are unchanged.

## Next Phase Readiness

- HOST-02 is proved: the export is NULL/0 before a load and after unload, accessor-equal and stable after a load, and a host write survives a state round trip.
- Plan 19-04 can map `savestate_features = "serialized"` to `libretro.state.system_ram` and publish the capability claim.

## Verification

- Task 1: `cmake --preset ci` exit 0; `cmake --build --preset ci --target cogmaster_libretro` exit 0.
- Task 2: `cmake --preset ci && cmake --build --preset ci --target cogmaster-test-libretro-host cogmaster_libretro cogmaster_libretro_rgb565 cogmaster_libretro_gg && ctest --preset ci -R '^(libretro\.state\.system_ram|libretro\.host\.(xrgb8888|rgb565|gg)|libretro\.battery\.(sms2|gg))$' --output-on-failure` exit 0, 6 of 6 passed.
- `ctest --preset ci -R '^libretro\.span\.' --output-on-failure` exit 0, 4 of 4 passed.
- Plan head: `cmake --workflow --preset ci` exit 0; 759 of 759 tests passed, then 5 of 5 release tests passed.

## Self-Check: PASSED

- `libretro/libretro.c`, `tests/libretro/state.h`, `tests/libretro/host.c`, `tests/libretro/battery.h`, `tests/libretro/tests.cmake` and `tests/inventory/ci.txt` exist with the described changes.
- Commits `c564749` and `c99f45c` are ancestors of HEAD.
