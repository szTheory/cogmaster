---
phase: 18-the-state-format-is-frozen-and-public
plan: "03"
subsystem: state-format
tags:
  - state
  - pixel-layout
  - layout-g
  - crop
  - bus-vdp-at
  - layout-matrix

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "01"
    provides: public API 15 state size/save/load and the internal visitor the matrix drives
  - phase: 16-graphics-i-and-ii-draw
    provides: state format 17, whose full-field layout is candidate E

provides:
  - layout G saved in src/state.c (field rows 0 to 192, the full completed picture, the native LCD pixels)
  - one cogmaster__crop(machine, height) called from frame.c, vdp.c, vdp_render.c and state.c
  - struct cogmaster__bus without vdp_at at 32 bytes
  - tests/core/test_state_proof.c and core.state.layout_matrix with the B/S1/S4/D/G table
  - the measured format-17 size (candidate E, 317,618 bytes) and the new head size (293,546 bytes)

affects:
  - 18-05 (pins the exact state size after the always-saved battery_generation removal and owns STATE-05's fault-pair validator)
  - 18-06 and later state proof plans (the fork proof repeats the layout)

plan_head_before: c6c535bdf555d35cb0f59fda05fd4739338aa466
plan_head_after: b31eeeb2cead2f7df677f3bc7d10ed3966b8b09a
commits: 2

actuals:
  tokens: 10600
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - one crop helper derives x/y/w/h from machine and picture height, so no caller fixes the rectangle after the call
    - a public save at a frame boundary in a 224/240-line picture is saved mid-picture with the render cursor at 193; layout G relies on the renderer rewriting the rest
    - the controls zero the buffers a candidate drops in a copy of the G blob and reseal, so the same load path shows each candidate failing

key-files:
  created:
    - tests/core/test_state_proof.c
  modified:
    - src/internal.h
    - src/frame.c
    - src/vdp.c
    - src/vdp_render.c
    - src/state.c
    - src/bus.c
    - tests/bus/test_bus.c
    - tests/bus/tests.cmake
    - tests/core/test_state.c
    - tests/bios/test_bios.c
    - tests/core/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "Layout G is frozen: field rows 0 to 192 inclusive, the full 240-row completed picture and the full 144x160 LCD image; rows 193 and up of the field are dropped because the renderer rewrites them before the next finish_field"
  - "The format-17 test-card SMS2 state (candidate E) measures 317,618 bytes; the new head measures 293,546 bytes after the 47-row field drop and the 8-byte vdp_at removal. The exact-size pin is deferred to 18-05, which removes the always-saved uint64_t battery_generation (8 bytes)"
  - "E is recorded as exact by construction and strictly larger than G, so it cannot be the smallest; running it through the matrix is an accepted deviation because it adds only rows 193 and up that no required case reads"
  - "STATE-03 is complete here; STATE-05's vdp_at half is done, but its fault-pair validator half lands in 18-05, so STATE-05 is left pending"
  - "The frozen Game Gear picture is built by capturing a 192-line picture into the LCD, then switching the mode register to 240/224 with interrupts masked; the new height reaches the picture at the frame latch, so two frames are needed after each register change"

requirements-completed:
  - STATE-03

coverage:
  - id: D1
    description: "A state saved at every frame for 600 frames on SMS 192, SMS 224/240 mid-picture, native Game Gear 224/240 with the frozen LCD, and a moving Light Phaser aim, loaded into a fresh poisoned instance, gives the same picture both straight after the load and one frame later, with the PCM equal and the state size constant; the B/S1/S4/D controls are shown failing where they must and G passing"
    requirement: STATE-03
    verification:
      - kind: unit
        ref: "core.state.layout_matrix (ctest --preset ci) exit 0; demo output records the G controls equal (eq) and S1/B/S4/D failing at their required boundaries, with SMS2 224/240 at height 224/240 cursor 193"
        status: pass
      - kind: integration
        ref: "cmake --workflow --preset ci exit 0 on the plan head"
        status: pass
      - kind: unit
        ref: "the named subset (COGMASTER_STATE_PROOF_SUBSET) ran 5 scenarios, exit 0"
        status: pass
    human_judgment: false
  - id: D2
    description: "bus.vdp_at is removed from the struct, its stores, the visitor and the checks; sizeof(struct cogmaster__bus) is 32 bytes and every test that read or named it is updated"
    requirement: STATE-05
    verification:
      - kind: unit
        ref: "bus.stamps (ctest --preset ci) exit 0, keeping the T-state totals and port-write checks"
        status: pass
      - kind: unit
        ref: "core.state.round_trip, legacy_roundtrip, record_sweep, legacy_sprite_bounds and rejects_header exit 0"
        status: pass
      - kind: integration
        ref: "bios.equivalence exits 0 with EQ_EXCLUDED_NAMES at 72, and cmake --workflow --preset ci exits 0"
        status: pass
    human_judgment: false

duration: 30min
completed: 2026-12-10
status: complete
---

# Phase 18 Plan 03: Freeze layout G, share the crop and record the layout matrix Summary

**The saved pixel layout is frozen as G (field rows 0 to 192, the full completed picture and the native LCD pixels), one crop helper serves every caller, the unread bus.vdp_at is gone, and a 600-frame matrix shows G exact and the smaller candidates failing.**

## Performance

- **Duration:** 30 min
- **Started:** 2026-12-09T21:53:00Z (approx.)
- **Completed:** 2026-12-10T03:21:00Z
- **Tasks:** 2
- **Files modified:** 14 (1 created)

## Accomplishments

- Layout G in `src/state.c`: the field saves rows 0 to 192 inclusive; the completed picture (full 240 rows) and the LCD image (144x160) are saved whole. Rows 193 and up are dropped because the renderer rewrites them before the next `finish_field`.
- `cogmaster__crop(machine, height)` in `src/internal.h`/`src/frame.c` is the only place that derives x/y/w/h; `src/vdp.c`, `src/vdp_render.c` and `src/state.c` call it, and the duplicated `crop.h`/`crop.y` fixups are gone.
- `bus.vdp_at` is removed end to end (struct, the origin and both stores, the visitor field and check) and `sizeof(struct cogmaster__bus) == 32` is pinned. `bus.stamps` keeps its T-state and port-write checks; `tests/bios/test_bios.c` drops the name and `EQ_EXCLUDED_NAMES` is 72.
- `tests/core/test_state_proof.c` adds `core.state.layout_matrix`: a straight run, a save at every frame for 600 frames, a load into a fresh poisoned instance, and comparisons of the default crop, the full field and the PCM both straight after the load and one frame later.
- The B/S1/S4/D/G controls zero the buffers each shape drops in a copy of the G blob and reseal it. The recorded table shows S1 and B failing the tall SMS mid-picture run, S4 failing both frozen Game Gear cases, D failing only the pre-run picture on SMS 224/240 and the full-field pre-run picture on frozen GG, and G passing every comparison.
- Measured sizes: candidate E (format-17 test-card SMS2) 317,618 bytes; this head 293,546 bytes. The matrix prints the size, never a constant; the exact pin belongs to 18-05 after the `battery_generation` removal.

## Task Commits

Each task was committed atomically:

1. **Task 1: Implement layout G, the shared crop and the vdp_at removal** - `782f772` (feat)
2. **Task 2: Record the layout matrix and the B/S1/S4/D/G controls** - `b31eeeb` (test)

**Plan metadata:** committed separately after this summary.

## Files Created/Modified

- `src/internal.h` - `cogmaster__crop(machine, height)` and the bus struct without `vdp_at`
- `src/frame.c` - the shared crop helper
- `src/vdp.c`, `src/vdp_render.c`, `src/state.c` - callers use the helper and its height; the field loop saves rows 0 to 192
- `src/bus.c` - the `vdp_at` stores removed
- `tests/core/test_state_proof.c` - the layout matrix and the candidate controls
- `tests/core/tests.cmake`, `tests/inventory/ci.txt and tests/inventory/wasm32.txt` - `core.state.layout_matrix` registered, sorted, with the fault comment and a provisional timeout
- `tests/bus/test_bus.c`, `tests/bus/tests.cmake` - `stamps` keeps the T-state totals and port-write checks; the comment names the fault it still guards
- `tests/core/test_state.c`, `tests/bios/test_bios.c` - the `bus_vdp_at` name removed and `EQ_EXCLUDED_NAMES` lowered to 72

## Decisions Made

- The unit of the saved field is rows 0 to 192 inclusive (`y < 193u`), matching what a public save at a frame boundary can show and what the renderer rewrites.
- E is not run through the matrix: it is exact by construction and strictly larger than G, adding only rows 193 and up that no required case reads. This is the plan's accepted deviation, recorded with the measured E size.
- STATE-05 is only half delivered here (the `vdp_at` removal); its fault-pair validator is plan 18-05's, so the requirement stays pending and only STATE-03 is marked complete.
- The frozen Game Gear scenarios capture a real 192-line picture into the LCD, then switch the mode register to 240 (and to 224) with `iff1` cleared. The new height takes effect at the frame latch, one line before the frame's end, so two frames are run after each register change before the frozen picture is used.

## Deviations from Plan

### Accepted deviation

**1. Candidate E is not run through the matrix**
- **Reason:** E (the format-17 full-field layout) is a strict superset of G: it saves every buffer G saves plus field rows 193 onward, which no required case reads. Synthesizing it would exercise nothing G does not already prove, and E's size (317,618 bytes) is measured and recorded from the head before the layout change, so G is shown to be the smaller layout.
- **Impact:** None on correctness; G is proved exact in every required case and E is recorded as the larger exact layout.

## Issues Encountered

- The first frozen-LCD setup ran one frame after switching the mode register and saw `lcd.frozen` still 0: the new height reaches the picture at the frame's latch (one line before the end), so the first run's `finish_field` still renders the old height. Running two frames after each register change fixed the setup; this is test-authoring, not a product change.

## Verification

- Task 1: `cmake --preset ci`, build `cogmaster-test-state cogmaster-test-bus`, then `ctest -R '^(core\.state\.(round_trip|legacy_roundtrip|record_sweep|legacy_sprite_bounds|rejects_header)|bus\.stamps)$'` - 6 of 6 passed, exit 0.
- Task 2: `cmake --preset ci`, build `cogmaster-test-state-proof`, then `ctest -R '^core\.state\.layout_matrix$'` - 1 of 1 passed, exit 0 (17.5 s locally).
- The subset build (`-DCOGMASTER_STATE_PROOF_SUBSET=1`) ran 5 scenarios, exit 0 (10.9 s locally).
- `cmake --workflow --preset ci` on the plan head - exit 0.
- Measured sizes: candidate E 317,618 bytes, this head 293,546 bytes.
- Provisional timeout for `core.state.layout_matrix`: 120 s (2 x 17 s locally), to be settled from the phase's hosted run.

## Known Stubs

None.

## Self-Check: PASSED

- `tests/core/test_state_proof.c` exists.
- Commits `782f772` and `b31eeeb` are ancestors of HEAD.
