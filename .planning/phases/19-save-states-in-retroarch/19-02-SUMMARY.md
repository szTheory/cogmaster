---
phase: 19-save-states-in-retroarch
plan: "02"
subsystem: libretro-adapter
tags:
  - libretro
  - state
  - save-states
  - presentation
  - tests

requires:
  - phase: 19-save-states-in-retroarch
    plan: "01"
    provides: cached serialize size and the first in-process round trip
  - phase: 19-save-states-in-retroarch
    provides: the presentation caches (stereo, last_eye, phaser cursor, aim rect) that a load must leave alone

provides:
  - tests/libretro/state.h with size stability on xrgb8888, rgb565 and the Game Gear module
  - tests/libretro/state.h with the 3-D and Light Phaser presentation-cache cases and the negative control
  - tests/libretro/tests.cmake registering libretro.state.roundtrip.rgb565, libretro.state.roundtrip.gg and libretro.state.presentation
  - tests/inventory/ci.txt with the three rows in sorted order

affects:
  - 19-03 (the SYSTEM_RAM host-write round trip reuses the same state test harness)
  - 19-04 (the .info claims map savestate to these tests)

plan_head_before: b08764fa21efb592d5432a209443e808b2942a66
plan_head_after: aa988f5c19e86b91750fb05cf6151553779eff9c
commits: 2

actuals:
  tokens: 2687
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - the cached size is asserted equal at load, after 60 frames, after an unserialize and after two frontend resets
    - the round trip is proved on every adapter module through delivered frame and PCM hashes, never raw bytes
    - an in-place unserialize is proved to leave the presentation caches alone by comparing delivered hashes to a straight run
    - a fresh-session negative control shows the 3-D assertion fails when the caches are zeroed at load

key-files:
  modified:
    - tests/libretro/state.h
    - tests/libretro/tests.cmake
    - tests/inventory/ci.txt

key-decisions:
  - "The size-stability checks live in one roundtrip case that every module runs, so the pixel format and machine come from the loaded module rather than a literal"
  - "The 3-D case saves at the chosen-eye frame f - 1 so the first compared frame is opposite the chosen view; an unserialize that zeroed the held-eye countdown (`stereo`) fails there"
  - "The negative control loads the saved state into a fresh session whose caches were both zeroed, proving the main assertion catches that full cache reset; a reset of `last_eye` alone is not observable in this alternating-eye fixture"
  - "Both presentation cases compare delivered frame and PCM hashes only; no presentation cache field is read"

requirements-completed:
  - HOST-01
  - HOST-04

coverage:
  - id: D1
    description: "The cached state size is equal at load, after 60 frames, after an unserialize and after two frontend resets on xrgb8888, rgb565 and the Game Gear module"
    requirement: HOST-01
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.state\\.roundtrip(\\.rgb565|\\.gg)?$' exit 0"
        status: pass
    human_judgment: false
  - id: D2
    description: "A frame-30 state loaded into a differently advanced session continues with the straight run's 30 delivered frame hashes and PCM hash on all three modules"
    requirement: HOST-01
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.state\\.roundtrip(\\.rgb565|\\.gg)?$' exit 0"
        status: pass
    human_judgment: false
  - id: D3
    description: "An in-place unserialize leaves the 3-D hysteresis alone: ref[f] through ref[f+3] are unchanged; a fresh-session negative control with both caches zeroed delivers a different picture at frame f (a reset of last_eye alone is not observable in this alternating-eye fixture)"
    requirement: HOST-04
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro.state.presentation$' exit 0"
        status: pass
    human_judgment: false
  - id: D4
    description: "An in-place unserialize leaves the Light Phaser cursor alone: the delivered frame and PCM hashes equal the straight continuation with the crosshair on"
    requirement: HOST-04
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro.state.presentation$' exit 0"
        status: pass
    human_judgment: false
  - id: D5
    description: "The adapter state tests read no presentation cache field; behavioural comparisons use delivered frame or PCM hashes, and the save tail and two-saves-equal checks compare the saved endpoint bytes only"
    requirement: HOST-04
    verification:
      - kind: other
        ref: "grep over tests/libretro/state.h for stereo, last_eye, phaser_cursor, phaser_aim and aim_rect (only names in prose comments)"
        status: pass
    human_judgment: false

duration: 2min
completed: 2026-12-10
status: complete
---

# Phase 19 Plan 02: Size stability and presentation caches Summary

**The cached state size holds through 60 frames, a load and both reset kinds on xrgb8888, rgb565 and the Game Gear module, and an in-place unserialize leaves the 3-D eye and the Light Phaser cursor exactly where they were, proved through delivered frame and PCM hashes.**

## Performance

- **Duration:** about 2 min
- **Started:** 2026-12-10T07:59:29Z
- **Completed:** 2026-12-10T08:01:45Z
- **Tasks:** 2
- **Files modified:** 3

## Accomplishments

- `tests/libretro/state.h` now asserts the cached size at load, after 60 frames, after an unserialize and after two `p_reset()` calls (SOFT on the SMS, POWER on the Game Gear module), and again while a padded `size + 64` buffer is loaded. The second-session round trip records 30 delivered frame hashes and a PCM hash and requires the straight and loaded continuations to match.
- The `roundtrip` case runs on three modules: `cogmaster_libretro` (xrgb8888), `cogmaster_libretro_rgb565` (rgb565) and `cogmaster_libretro_gg` (160x144). The GG module exercises the POWER reset path.
- A new `presentation` case builds the alternating shutter-eye image and finds the first frame `f` where the right-eye view differs from raw delivery. It saves at `f - 1`, delivers `f`, loads in place and requires `ref[f]` through `ref[f + 3]` unchanged; the fresh-session negative control proves the assertion fails when both caches are zeroed at load. A reset of `last_eye` alone is not observable here, so that case remains unproved.
- The Light Phaser case moves the cursor from the pad, releases the D-pad and every axis, saves, then loads in place; the next delivered frame and PCM hash equal the straight continuation, so the crosshair stays put.
- `libretro.state.roundtrip.rgb565`, `libretro.state.roundtrip.gg` and `libretro.state.presentation` are registered with `libretro,portable` labels and listed in sorted inventory order.

## Task Commits

Each task was committed atomically:

1. **Task 1: Size stability and the round trip on xrgb8888, rgb565 and Game Gear** - `650e36b` (test)
2. **Task 2: Presentation caches are unchanged by an unserialize** - `aa988f5` (test)

**Plan metadata:** committed with this SUMMARY (docs).

## Files Created/Modified

- `tests/libretro/state.h` - size-stability checks, the presentation-cache cases and the negative control
- `tests/libretro/tests.cmake` - the two extra roundtrip registrations and `libretro.state.presentation`, each with a fault comment and timeout comment
- `tests/inventory/ci.txt` - the three new rows in sorted order

## Decisions Made

- One roundtrip case covers every module; the pixel format and machine come from the loaded module, so no size or hash is hardcoded.
- The 3-D case saves at the chosen-eye frame so the first compared frame is the opposite view, making a reset of the held-eye countdown (`stereo`) visible as a different picture. A reset of `last_eye` alone is not visible in this alternating-eye fixture.
- The negative control is the proof that the main assertion is not vacuous: a fresh session with both caches zeroed restores the same state and fails the frame check.

## Deviations from Plan

The plan's Task 1 action mentioned editing `tests/libretro/host.c` to set `rgb565` from its argument before opening the module. That dispatch already does exactly that (`rgb565 = strcmp(argv[4], "rgb565") == 0;` precedes `module_open`), and `state.h` reads the global, so no host.c edit was needed. `host.c` is not in the plan's `files_modified` list. No other deviation.

## Authentication Gates

None.

## Issues Encountered

One compile error: the `state_frame_hash` parameter named `frame` shadowed the host's frame buffer under `-Wshadow -Werror`. Renamed to `pic`; no behavior change.

## Known Stubs

None.

## Threat Flags

None. The tests add no network, auth, file-access or schema surface.

## Next Phase Readiness

- HOST-01 size stability and the multi-module round trip are proved; HOST-04's presentation-cache rule is proved for a full reset of both 3-D caches (positive and negative control) and for the Light Phaser cursor, while a `last_eye`-only reset is not observable in this fixture.
- Plan 19-03 can add the `RETRO_MEMORY_SYSTEM_RAM` export and its host-write round trip on the same harness.

## Verification

- Task 1: `cmake --preset ci` exit 0; host and the three module targets built; `ctest --preset ci -R '^libretro\.state\.roundtrip(\.rgb565|\.gg)?$' --output-on-failure` exit 0, 3 of 3 passed.
- Task 2: `cmake --preset ci` exit 0; host target built; `ctest --preset ci -R '^libretro.state.presentation$' --output-on-failure` exit 0, 1 of 1 passed.
- Plan head: `cmake --workflow --preset ci` exit 0; 758 of 758 tests passed, including `libretro.state.roundtrip`, `.rgb565`, `.gg` and `libretro.state.presentation`.

## Self-Check: PASSED

- `tests/libretro/state.h`, `tests/libretro/tests.cmake` and `tests/inventory/ci.txt` exist with the described changes.
- Commits `650e36b` and `aa988f5` are ancestors of HEAD.
