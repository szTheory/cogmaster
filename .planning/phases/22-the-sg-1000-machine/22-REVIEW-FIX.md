---
phase: 22-the-sg-1000-machine
fixed_at: 2026-12-11T09:30:00Z
review_path: ./.planning/phases/22-the-sg-1000-machine/22-REVIEW.md
iteration: 1
findings_in_scope: 11
fixed: 11
skipped: 0
status: all_fixed
---

# Phase 22: Code Review Fix Report

**Fixed at:** 2026-12-11T09:30:00Z
**Source review:** `.planning/phases/22-the-sg-1000-machine/22-REVIEW.md`
**Iteration:** 1

**Summary:**
- Findings in scope: 11 (6 critical/warning plus the 5 Info items requested for this round)
- Fixed: 11
- Skipped: 0

IN-04 (the generated SG-1000 board refusal strings) was not in the requested set and remains open in REVIEW.md.

## Fixed Issues

### CR-01: SG-1000 noise counter is validated at 128; the chip reaches 1024

**Files modified:** `src/state.c`, `tests/audio/test_psg.c`
**Commit:** f05bed3
**Applied fix:** The discrete SN76489AN's noise rate counter bound is now `$400` (mode 3 reloads tone 2's period, and period 0 reloads `$400`); the integrated chip's 64 is unchanged. Added an SG state round trip with noise mode 3, tone 2 = 0 and a counter of `$400`, plus refusals of one past `$400` for the noise and tone counters.

### WR-01: libretro `FM = On` makes SG-1000 content fail to load

**Files modified:** `libretro/libretro.c`, `libretro/options.h`
**Commit:** e6995f9
**Applied fix:** FM on stays automatic for the SG-1000 (and Game Gear), so SG content loads; the option help now names both machines.

### WR-02: libretro `Boot = BIOS` attaches a Master System BIOS to SG-1000 content

**Files modified:** `libretro/libretro.c`
**Commit:** bc4e90f
**Applied fix:** `lr_bios` now degrades to fast boot for the SG-1000 as for the Game Gear, with a matching log line.

### WR-03: runner `--boot bios` with SG-1000 content reads a BIOS, then refuses with the wrong message

**Files modified:** `runner/main.c`, `tests/runner/tests.cmake`, `docs/runner.md`
**Commit:** 5cdee9a
**Applied fix:** `bios_load` resolves the machine once and refuses before reading for both Game Gear and SG-1000, with an SG-specific message. Added runner cases for `--machine sg1000` and a `.sg` name under `auto`, and listed the SG in the runner refusal docs.

### WR-04: state validation accepts SG-1000 values the hardware cannot produce

**Files modified:** `src/state.c`
**Commit:** 6b829cc
**Applied fix:** On the SG-1000, `io_mem_ctrl` must be `$AB`, `io_ctrl` `$FF`, the glasses latches zero, and both field heights 192. The TMS9918A register masks are re-applied on load, so R0 bit 4 cannot assert a permanent `/INT`.

### WR-05: libretro lets the filename extension override a positive probe/DB machine guess

**Files modified:** `libretro/libretro.c`
**Commit:** 1bc7e54
**Applied fix:** A `.sg`/`.sc` name selects the SG-1000 only when the probe and header named no machine, matching the runner's probe-first precedence.

### IN-01: `cogmaster_get_system_ram` is documented as 8 KiB on every machine

**Files modified:** `docs/states.md`, `include/cogmaster.h`, `docs/runner.md`
**Commit:** 7260ecf
**Applied fix:** The header, state guide and runner diagnose field now say 8 KiB on the Master System and Game Gear and 1 KiB on the SG-1000, mirrored through `$FFFF`, with the length taken from the accessor.

### IN-02: `docs/embedding.md` state-status table contradicts the new header order

**Files modified:** `docs/embedding.md`
**Commit:** 2734e2c
**Applied fix:** Added the SG-1000 info column and the machine constants, moved a same-format machine mismatch to `ERR_STATE_SIZE`, removed "profile" from `ERR_STATE_VERSION`, and named the SG-1000 refusals in the profile-rejected row.

### IN-03: stale comment says `ram_length` has no instance member

**Files modified:** `src/state.c`
**Commit:** eb8884c
**Applied fix:** The comment now says the length is fixed at load, stored in the body and compared against the instance.

### IN-05: libretro FM option help omits the SG-1000

**Files modified:** `libretro/options.h`
**Commit:** e6995f9
**Applied fix:** The help says "On is Automatic for Game Gear and SG-1000 content."

### IN-06: PSG state tests never round-trip an SG-1000 state

**Files modified:** `tests/audio/test_psg.c`
**Commit:** f05bed3
**Applied fix:** `test_state_continue` now runs the SG noise-mode-3 round trip added for CR-01, exercising the SG-specific state bounds.

## Verification

Ran in the main checkout (the project sets `workflow.use_worktrees` false).

- Targeted: `ctest -R "audio|psg|state|api_v16|runner.bios|libretro" --output-on-failure` in `build/dev` — 123 tests, 100% passed, exit 0.
- Full: `cmake --workflow --preset ci` — exit 0; 790/790 tests passed on the ci-release preset and 5/5 release tests passed. No shipped frame or audio pins moved.

---

_Fixed: 2026-12-11T09:30:00Z_
_Fixer: Claude (gsd-code-fixer)_
_Iteration: 1_
