---
phase: 22-the-sg-1000-machine
plan: 03
subsystem: vdp
tags:
  - sg-1000
  - tms9918a
  - palette
  - graphics-i
  - graphics-ii
  - frame-interrupt
requires:
  - phase: 22-the-sg-1000-machine
    provides: the SG-1000 machine profile, per-instance RAM mask and TMS port decode from 22-01
provides:
  - the TMS9918A 16-colour RGB444 palette with its BSD-3 notice
  - SG power-on registers all zero and palette[R7 & 15] backdrop in both display states
  - TMS mode class, register masks, absent R8-R10 and the code-3 register write
  - SG frame origin and interrupt at line 192 tick 683 with no line interrupt or NMI
affects:
  - 22-05
  - 22-06
  - 22-07
actuals:
  tokens: 11000
  tasks: 3
  commits: 4
  plan_head_before: 8d8c7921f94c6bf1e94380d0be99476c5fec62ee
  plan_head_after: d3a2e341a977c7b33d3286917b07105cea197928
tech-stack:
  added: []
  patterns:
    - profile-gated palette, backdrop, reset, mode class and frame tick beside the shared legacy renderer
    - an independent oracle palette encoded from the pinned RGB triples, never read from src/
key-files:
  created: []
  modified:
    - src/internal.h
    - src/vdp.c
    - src/vdp_legacy.c
    - src/vdp_render.c
    - src/bus.c
    - PROVENANCE.md
    - THIRD-PARTY-NOTICES.md
    - tests/vdp/test_legacy.c
    - tests/bus/test_bus.c
key-decisions:
  - "The TMS9918A palette is a distinct 16-entry RGB444 table copied from MAME's BSD-3 tms9928a.cpp at pin 1d7a454ed79e; entries 0 and 1 are both 0x000."
  - "SG power-on leaves every register zero (no SMS R2 $0E / R10 $FF hand-off) and its backdrop is always palette[R7 & 15]."
  - "Only TMS nibbles 0 and 2 render; every other nibble, mode 4 included, is the unsupported-video-mode fault."
  - "SG raises the frame interrupt at line 192 tick 683 and uses that tick as the bus origin; SMS and Game Gear keep 607/608."
  - "Graphics II table masks reach SG through legacy_masks, so the bus pull-up and mode-4 masks in vdp_masks stay off."
  - "On SG a code-3 control write is a register write and every data write reaches VRAM, since there is no colour RAM."
patterns-established:
  - "A profile helper (tms) gates palette, backdrop, reset, mode class and frame tick rather than duplicating the renderer."
requirements-completed:
  - SGM-03
  - SGM-04
coverage:
  - id: D1
    description: "An SG-1000 picture uses the TMS9918A 16-colour RGB444 palette and the backdrop is palette[R7 & 15] in both display states, with entries 0 and 1 black and medium green, dark blue, light red and white pinned."
    requirement: SGM-03
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^vdp\\.legacy\\.oracle$'"
        status: pass
      - kind: unit
        ref: "ctest --preset ci -R '^vdp\\.legacy\\.palette$'"
        status: pass
      - kind: unit
        ref: "ctest --preset ci -R '^vdp\\.legacy\\.backdrop$'"
        status: pass
    human_judgment: false
  - id: D2
    description: "SG powers on with all eleven registers zero, display off and a black backdrop, and the TMS register masks, absent R8-R10 and code-3 register write reject out-of-range writes."
    requirement: SGM-03
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^vdp\\.legacy\\.oracle$'"
        status: pass
    human_judgment: false
  - id: D3
    description: "Graphics I and Graphics II draw on SG through the shared renderer, selecting Graphics II from R0 bit 1 and applying the R3/R4 masks through legacy_masks."
    requirement: SGM-03
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^vdp\\.legacy\\.g1$'"
        status: pass
      - kind: unit
        ref: "ctest --preset ci -R '^vdp\\.legacy\\.g2$'"
        status: pass
    human_judgment: false
  - id: D4
    description: "Text (R1 bit 4) and multicolour (R1 bit 3) fault on SG with the backdrop field, and the SG frame origin and interrupt are line 192 tick 683 with a whole 179,208-tick frame, no line interrupt and a stable one-frame hash."
    requirement: SGM-04
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^vdp\\.unsupported\\.(text|multicolour)$'"
        status: pass
      - kind: unit
        ref: "ctest --preset ci -R '^bus\\.frame_origin$'"
        status: pass
    human_judgment: false
  - id: D5
    description: "Every shipped SMS and Game Gear frame, audio and state pin is unchanged: the full suite passes at 787 tests."
    requirement: SGM-04
    verification:
      - kind: integration
        ref: "ctest --preset ci"
        status: pass
    human_judgment: false
duration: 8min
completed: 2026-12-11
status: complete
---

# Phase 22 Plan 03: SG-1000 TMS palette, mode decode and frame origin Summary

**The SG-1000 draws with the TMS9918A RGB444 palette, all-zero power-on registers and a line 192 tick 683 frame origin, while SMS and Game Gear pictures and timing are unchanged.**

## Performance

- **Duration:** 8 min
- **Started:** 2026-12-11T02:01:22-05:00
- **Completed:** 2026-12-11T02:07:46-05:00
- **Tasks:** 3
- **Files modified:** 9

## Accomplishments
- Copied the 16-entry TMS9918A RGB444 palette from MAME's BSD-3 `tms9928a.cpp` at pin `1d7a454ed79e`, with the known colours (0x4C2, 0xE55, 0x77F, 0xFFF) pinning the channel order.
- Gated SG power-on to all-zero registers, a palette[R7 & 15] backdrop in both display states, and the TMS mode class (only nibbles 0 and 2 render).
- Applied the TMS register masks, dropped R8-R10 and made code 3 a register write with every data write reaching VRAM.
- Set the SG frame interrupt and bus origin to line 192 tick 683 with no line interrupt, V/H counter or Pause NMI.
- Proved every known colour, the power-on state, Graphics I/II on SG and the unsupported text/multicolour faults in existing test names; the full suite stays green at 787 tests.

## Task Commits

Each task was committed atomically:

1. **Task 1: SG palette, power-on state and frame origin** - `b0c9374` (feat)
2. **Task 2: TMS register masks, absent R8-R10, code 3 and data writes** - `b26fec1` (feat)
3. **Task 3: known-colour, Graphics II and unsupported-mode expansion** - `3a78ec5` (test)
4. **Notices fix: name real files in the Applies-to line** - `d3a2e34` (fix)

## Files Created/Modified
- `src/vdp_legacy.c` - TMS palette table, SG colour path, Graphics II masks via `legacy_masks`
- `src/vdp_render.c` - SG backdrop `palette[R7 & 15]` in both display states
- `src/vdp.c` - SG reset gate, frame tick 683, no line interrupt or NMI, TMS register masks and code-3 rule
- `src/internal.h` - SG mode class: only nibbles 0 and 2 are LEGACY
- `src/bus.c` - SG bus origin tick 683
- `PROVENANCE.md`, `THIRD-PARTY-NOTICES.md` - the copied triples, their pin and BSD-3 notice
- `tests/vdp/test_legacy.c` - independent TMS palette, known-colour literals, SG power-on, register decode, scenes and unsupported modes
- `tests/bus/test_bus.c` - SG frame origin, interrupt tick and stable one-frame hash

## Decisions Made
- The TMS palette is a distinct table; the SMS legacy table is untouched and GG keeps its colour RAM path.
- The SG frame origin is the frame-interrupt tick itself, so the first frame is still exactly one frame long.
- SG's Graphics II masks reuse `legacy_masks` (SMS1 or SG) so `vdp_masks` stays off and the bus pull-up does not change.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Notices policy read a table name as a path**
- **Found during:** Full-suite verification after Task 3
- **Issue:** `policy.notices` parses every backticked token on an `**Applies to:**` line as a file path, so naming the `tms_palette` table there failed with "tms_palette does not exist".
- **Fix:** Reworded the Applies-to line to name only `src/vdp_legacy.c` and `tests/vdp/test_legacy.c`.
- **Files modified:** THIRD-PARTY-NOTICES.md
- **Verification:** `ctest --preset ci` now passes 787/787.
- **Committed in:** `d3a2e34`

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** The fix only corrects the notices prose; the copied triples and their licence are unchanged.

## Issues Encountered
None otherwise.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- SG palette, backdrop, power-on state, mode decode and timing are in place for the fixture, detection and runner work in later plans.
- Every shipped SMS and Game Gear frame, audio and state pin is unchanged.

---
*Phase: 22-the-sg-1000-machine*
*Completed: 2026-12-11*

## Self-Check: PASSED

All files created or modified by this plan exist, and all four task commits are ancestors of HEAD.
