---
phase: 22-the-sg-1000-machine
plan: "05"
subsystem: detection
tags: [sg-1000, sc-3000, cartdb, runner, libretro, probe]
requires:
  - phase: 22-the-sg-1000-machine
    provides: the SG-1000 machine kind, 1 KiB RAM and load path from plan 22-01
provides:
  - the cartdb machine-0/slot-0 hash row probing as SG on the ROM-only board
  - runner .sg/.sc routing and the sg1000 machine and probe names
  - libretro sg/sc extensions, the sg1000 option and .sg/.sc path routing
  - README support for SG-1000 and SC-3000 and their extension names
affects: [23, 24, runner, libretro, cartdb]
actuals:
  tokens: 6573
  tasks: 3
  commits: 4
tech-stack:
  added: []
  patterns:
    - the library hash path maps a machine-0/slot-0 fact to SG and ROM_ONLY; board slots keep refusing
    - extension routing is case-insensitive in the runner and the core
key-files:
  created: []
  modified:
    - src/cart.c
    - runner/probe.c
    - runner/main.c
    - runner/args.c
    - libretro/libretro.c
    - libretro/options.h
    - libretro/cogmaster_libretro.info.in
    - tests/cart/test_cartdb.c
    - tests/libretro/host.c
    - tests/runner/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt
    - README.md
    - docs/runner.md
    - docs/boards.md
key-decisions:
  - "Only a machine-0/slot-0 cartdb fact becomes SG and ROM_ONLY; every board-specific SG slot keeps its refusal."
  - "The runner and the core route .sg and .sc by extension, case-insensitively, after the probe guess and before option overrides."
requirements-completed:
  - SGM-01
coverage:
  - id: D1
    description: "The library hash path probes a machine-0/slot-0 cartdb fact as SG-1000 on the ROM-only board, while a board-specific SG slot still refuses."
    requirement: SGM-01
    verification:
      - kind: unit
        ref: "tests/cart/test_cartdb.c (cart.database)"
        status: pass
    human_judgment: false
  - id: D2
    description: "The runner runs .sg and .sc content as the SG-1000, names sg1000 in --probe, accepts --machine sg1000 and keeps the default Master System for an unknown extension."
    requirement: SGM-01
    verification:
      - kind: integration
        ref: "ctest -R '^runner\\.load\\.sg1000$' (runner.load.sg1000)"
        status: pass
    human_judgment: false
  - id: D3
    description: "The libretro core advertises sg and sc, offers the sg1000 option, routes a .sg content path to SG and names the SG-1000 database."
    requirement: SGM-01
    verification:
      - kind: integration
        ref: "ctest -R '^(libretro\\.|docs\\.readme_play)' (libretro.host.xrgb8888, libretro.host.rgb565)"
        status: pass
    human_judgment: false
  - id: D4
    description: "The README lists SG-1000 and SC-3000 as supported and names .sg and .sc, keeping its no-BIOS sentence and runnable play command."
    requirement: SGM-01
    verification:
      - kind: integration
        ref: "ctest -R '^(docs\\.readme_play|policy\\.)' (docs.readme_play, policy.claims_scoped)"
        status: pass
    human_judgment: false
duration: 24min
completed: 2026-12-11
status: complete
---

# Phase 22 Plan 05: SG-1000 content detection Summary

**A machine-0/slot-0 cartdb row probes as SG and ROM_ONLY, `.sg` and `.sc` run as the SG-1000 through the runner and the core, and the libretro core advertises `sg`/`sc` and the `sg1000` option.**

## Performance

- **Duration:** 24 min
- **Started:** 2026-12-11T00:00:00Z (approximate; the session did not record a start stamp)
- **Completed:** 2026-12-11
- **Tasks:** 3
- **Files modified:** 15

## Accomplishments

- The library hash path maps a machine-0/slot-0 cartdb fact to `COGMASTER_MACHINE_SG1000`, `COGMASTER_BOARD_ROM_ONLY` and SMS video; board-specific SG slots still refuse with their own reason.
- The runner routes `.sg` and `.sc`, case-insensitively, to SG, prints `machine_guess=sg1000` from `--probe`, and accepts `--machine sg1000`; an unknown extension still runs as the default Master System.
- The libretro core advertises `sms|gg|bin|rom|sg|sc`, offers the `sg1000` machine option in the v2 and v0 tables, and routes a `.sg`/`.sc` content path to SG.
- The README lists SG-1000 and SC-3000 as supported and names `.sg` and `.sc`, keeping its no-BIOS sentence and its runnable `game.sms` play command.

## Task Commits

Each task was committed atomically:

1. **Task 1: A .sg file runs as sg1000 and the probe says so** - `92fee86` (feat)
2. **Task 2: The library hash row, the machine name and the README** - `a446c0b` (feat)
3. **Task 3: The libretro extension, option and path routing** - `557326f` (feat)
4. **Follow-up: word the status so the claims check stays scoped** - `2958aa7` (fix)

## Files Created/Modified

- `src/cart.c` - the machine-0/slot-0 SG/ROM_ONLY branch in the fact mapping.
- `runner/probe.c` - `.sg`/`.sc` in the auto machine and `sg1000` in the probe output.
- `runner/main.c` - removed the SG refusal in `start`.
- `runner/args.c` - `sg1000` in `parse_machine` and the synopsis.
- `libretro/libretro.c` - the extension list, the case-insensitive path routing and the `sg1000` option.
- `libretro/options.h` - `sg1000` in the v2 values and the v0 variable string; v1 is derived.
- `libretro/cogmaster_libretro.info.in` - `sg`/`sc` extensions and the SG-1000 database.
- `tests/cart/test_cartdb.c` - the synthetic machine-0/slot-0 and board-slot assertions.
- `tests/libretro/host.c` - the extension string, the `.sg` path load and the option load.
- `tests/runner/tests.cmake` - the `load_sg1000` case, the widened probe form and the `.xyz` control.
- `tests/inventory/ci.txt`, `tests/inventory/wasm32.txt` - `runner.load.sg1000` replaces `runner.refuse.sg1000`.
- `README.md` - the supported status line and the `.sg`/`.sc` sentence.
- `docs/runner.md`, `docs/boards.md` - the machine names, the probe values and the SG board scope.

## Decisions Made

- Only machine 0 with slot 0 becomes SG; every board-specific SG slot keeps the existing refusal path, so the generated table is untouched (T-22-06).
- The core checks the content path's extension after the probe guess and before the machine option overrides, so an explicit option still wins.
- The README keeps its exact no-BIOS sentence and its `.sms` play command, adding a separate `.sg`/`.sc` sentence so `readme.cmake` still substitutes the built fixture.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Documented the new machine name and extension routing in docs**
- **Found during:** Task 1 (A .sg file runs as sg1000 and the probe says so)
- **Issue:** `docs/runner.md` still listed only `sms`, `sms1` and `gg`, described `.sg`/`.sc` as refused, and gave the probe's `machine_guess` as `sms` or `gg`; `docs/boards.md` said the SG-1000 was not emulated.
- **Fix:** Updated the runner option table, the refusal list, the probe row and the SG board bullet.
- **Files modified:** docs/runner.md, docs/boards.md
- **Verification:** the full `ctest --preset ci` suite passes, including the policy checks.
- **Committed in:** `92fee86` (Task 1 commit)

**2. [Rule 1 - Bug] Reworded the README status so the claims check stays scoped**
- **Found during:** full-suite run after Task 3
- **Issue:** `policy.claims_scoped` treats a number within two words of "cartridges" as an over-claim; "SC-3000 cartridges" tripped it.
- **Fix:** Reworded to "Runs cartridges for the Master System, Game Gear, SG-1000 and SC-3000 with sound".
- **Files modified:** README.md
- **Verification:** `ctest --preset ci -R '^(policy\\.|docs\\.readme_play)'` and the full suite pass.
- **Committed in:** `2958aa7` (follow-up fix)

---

**Total deviations:** 2 auto-fixed (2 bugs)
**Impact on plan:** Both fixes keep user-facing docs accurate and the policy gate green. No scope creep.

## Issues Encountered

None.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- The library, runner and core all identify SG-1000 content; Phase 23 can build the TMS text and multicolour modes on this detection path.
- Phase 24 still owns the 22 board-specific SG cartdb slots, the ledger rows and the MAME nightly lane.

---
*Phase: 22-the-sg-1000-machine*
*Completed: 2026-12-11*

## Self-Check: PASSED

- Summary file exists at `.planning/phases/22-the-sg-1000-machine/22-05-SUMMARY.md`.
- Commits `92fee86`, `a446c0b`, `557326f` and `2958aa7` are ancestors of HEAD.
