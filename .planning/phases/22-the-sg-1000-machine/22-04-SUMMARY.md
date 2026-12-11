---
phase: 22-the-sg-1000-machine
plan: 04
subsystem: audio
tags:
  - psg
  - sn76489an
  - sg-1000
  - lfsr
  - noise
requires:
  - phase: 22-the-sg-1000-machine
    provides: COGMASTER_MACHINE_SG1000 and the profile tms discriminator from plan 22-01
provides:
  - per-profile PSG constants in the one psg.c (seed, taps, period-0 reload, noise clock)
  - SG-1000 discrete SN76489AN reset, level, step and register-write rules
  - closed-form SG tests in the existing psg cases, with the integrated path unchanged
affects:
  - 22-05
  - 22-06
  - 22-07
actuals:
  tokens: 5213
  tasks: 3
  commits: 1
tech-stack:
  added: []
  patterns:
    - per-profile constants chosen from cogmaster__profile().tms inside one chip implementation
key-files:
  created: []
  modified:
    - src/psg.c
    - tests/audio/test_psg.c
key-decisions:
  - "One psg.c chooses the discrete SN76489AN rules from the profile; the integrated SMS/GG path is untouched."
  - "The SG-1000 power-on state is fixed and silent (register $4000, attenuation $F, latch 3, counters 0), documented as a model."
  - "SG noise mode 3 follows MAME's sn76489 row: counter reload period[2] with 0 read as $400, shifted every second expiry."
  - "The closed-form tests live in the existing case names so the test inventory is unchanged."
patterns-established:
  - "A profile flag threads through the private psg_step and psg_register helpers rather than branching at call sites."
requirements-completed:
  - SGM-05
coverage:
  - id: D1
    description: "The SG-1000 powers on silent with the discrete register at $4000 and every level at attenuation $F."
    requirement: SGM-05
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^psg\\.reset_soft$'"
        status: pass
    human_judgment: false
  - id: D2
    description: "The discrete 15-bit shift register walks the $0003 tap sequence, period 0 reloads $400 and period 1 toggles every step."
    requirement: SGM-05
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^psg\\.(lfsr_period|periods)$'"
        status: pass
    human_judgment: false
  - id: D3
    description: "SG noise shifts every 32, 64 or 128 steps, mode 3 follows the tone-2 period, and a noise-control write resets the register to $4000."
    requirement: SGM-05
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^psg\\.(noise_controls|lfsr_period)$'"
        status: pass
    human_judgment: false
  - id: D4
    description: "A silent SG frame produces the same zero-level stream as a silent SMS frame, and the full suite keeps every shipped frame and audio pin."
    requirement: SGM-05
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^psg\\.' and the full ctest --preset ci suite (787 tests)"
        status: pass
    human_judgment: false
metrics:
  duration: 20min
completed: 2026-12-11
status: complete
---

# Phase 22 Plan 04: The SG-1000 discrete SN76489AN

**One profile-aware PSG now runs the SG-1000's 15-bit, $0003-tapped SN76489AN with a $400 period-0 reload and a silent $4000 power-on state, while the integrated SMS/GG path stays byte-identical.**

## Performance

- **Duration:** ~20 min
- **Tasks:** 3
- **Files modified:** 2

## Accomplishments

- `src/psg.c` gained per-profile constants and a `tms` flag through `psg_step` and `psg_register`: the SG-1000 resets to `$4000`, reloads `$400` for period 0, shifts a 15-bit register with bit 0 XOR bit 1 into bit 14, and clocks noise from 16/32/64 reloads or tone 2 (0 read as `$400`).
- `cogmaster__psg_level` skips the integrated period-below-2 high override on SG, so the level follows the flip-flop and low periods are never forced high.
- The existing `psg.reset_soft`, `psg.periods`, `psg.lfsr_period`, `psg.noise_controls` and `psg.frame_flush` cases now pin the SG behaviour with closed-form expectations and unchanged test names.
- The full `ctest --preset ci` suite passes (787 tests), so no shipped frame or audio pin moved.

## Task Commits

The three tasks share one implementation (`psg_step` and the same test file) and landed together:

1. **Tasks 1-3: SG reset, taps, periods, noise and silent frame** - `cbc89a1` (feat)

## Files Created/Modified

- `src/psg.c` - per-profile reset, level, step and register-write rules for the discrete chip.
- `tests/audio/test_psg.c` - `export_sg`, the SG power-on snapshot, closed-form LFSR helpers, period/noise assertions and the silent-frame compare.

## Decisions Made

- The SG noise mode 3 counter reloads `period[2]` (0 read as `$400`) and shifts every second expiry, matching MAME's `sn76489` row; the integrated chip keeps its tone-2 rising-edge rule.
- The SG power-on state is a documented fixed model (ASSUMPTIONS item 8), not a measured seed.

## Deviations from Plan

### Process deviation

**1. Tasks 1-3 committed as one commit**
- **Found during:** commit
- **Issue:** All three tasks edit the same `psg_step`/`psg_register` paths and the same test file; a per-task history split would have required intermediate file states that do not compile independently.
- **Fix:** One atomic commit covering the three verified tasks, with the plan's three `<verify>` commands run separately and all green.
- **Impact:** No code or behaviour impact; the commit records the whole plan.

## Issues Encountered

- A first build failed because `check_noise_sg` called `run_noise_sg` before its definition; the helper was moved above the integrated noise cases.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- The SG-1000 PSG behaviour is pinned; the state validation bounds for the SG 15-bit register and `$400` counters (ASSUMPTIONS items 8 to 11) remain for the state plan.
- The integrated path was proven unchanged by the full suite.

## Self-Check: PASSED

- `ctest --preset ci` exits 0 with 787/787 tests passing.
- `psg.reset_soft`, `psg.periods`, `psg.lfsr_period`, `psg.noise_controls` and `psg.frame_flush` pass.

---
*Phase: 22-the-sg-1000-machine*
*Completed: 2026-12-11*
