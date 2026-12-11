---
phase: 22-the-sg-1000-machine
reviewed: 2026-12-11T10:15:00Z
depth: standard
files_reviewed: 56
files_reviewed_list:
  - PROVENANCE.md
  - README.md
  - THIRD-PARTY-NOTICES.md
  - docs/boards.md
  - docs/embedding.md
  - docs/hardware/video.md
  - docs/runner.md
  - docs/states.md
  - include/cogmaster.h
  - libretro/cogmaster_libretro.info.in
  - libretro/libretro.c
  - libretro/options.h
  - runner/args.c
  - runner/main.c
  - runner/probe.c
  - src/boot.c
  - src/bus.c
  - src/cart.c
  - src/instance.c
  - src/internal.h
  - src/io.c
  - src/psg.c
  - src/state.c
  - src/state.h
  - src/vdp.c
  - src/vdp_legacy.c
  - src/vdp_render.c
  - tests/abi/tests.cmake
  - tests/api/v15.c
  - tests/api/v16.c
  - tests/audio/test_psg.c
  - tests/bios/test_bios.c
  - tests/built/expected.txt
  - tests/bus/test_bus.c
  - tests/bus/test_sg.c
  - tests/bus/tests.cmake
  - tests/cart/test_cartdb.c
  - tests/cmake/hashes.cmake
  - tests/cmake/pin_subset.cmake
  - tests/core/state_size.h
  - tests/core/test_core.c
  - tests/core/test_state.c
  - tests/core/test_state_proof.c
  - tests/fixtures/legacy.c
  - tests/fixtures/tests.cmake
  - tests/inventory/ci.txt
  - tests/inventory/wasm32.txt
  - tests/libretro/host.c
  - tests/policy/repository-checks.txt
  - tests/roms/manifest.txt
  - tests/roms/src/legacy_modes.sms
  - tests/roms/src/sg_modes.asm
  - tests/roms/src/sg_modes.link
  - tests/runner/tests.cmake
  - tests/vdp/test_background.c
  - tests/vdp/test_legacy.c
findings:
  critical: 0
  warning: 0
  info: 2
  total: 2
  necessity: 0
status: issues_found
---

# Phase 22: Code Review Report (re-review after fix pass)

**Reviewed:** 2026-12-11T10:15:00Z
**Depth:** standard
**Files Reviewed:** 56
**Status:** issues_found (one deferred Info, one minor doc-completeness Info; no Critical or Warning)

## Summary

This is the re-review of the fix pass covering commits `f05bed3..2734e2c` (CR-01 and
WR-01..05, IN-01..03, IN-05, IN-06). Every prior Critical and Warning finding was
re-checked against the current source, not the fix report:

- **CR-01** — `src/state.c:575` now bounds the discrete SN76489AN noise counter at `$400`.
  This matches the implementation in `src/psg.c:118-126`, where mode 3 reloads
  `period[2]` (0..1023) or `$400` when the period is 0. A fresh SG state with noise mode
  3, tone 2 = 0 and counter `$400` now round-trips, and one past `$400` is still refused
  (`tests/audio/test_psg.c:519-547`). The SMS/GG bound of 64 is unchanged.
- **WR-01** — `libretro/libretro.c:825-827` exempts the SG-1000 from forcing `FM_ON`;
  `src/instance.c:233-245` still refuses an explicit `FM_ON` and the SG never receives
  the YM2413. Help text (`libretro/options.h:51`) matches.
- **WR-02** — `lr_bios` (`libretro/libretro.c:746-748`) now early-returns for the SG-1000
  with a log line, so no Master System BIOS is attached.
- **WR-03** — `runner/main.c:638-648` resolves the machine once and refuses `--boot bios`
  for SG content before reading the BIOS, with an SG-specific message; the two new
  runner cases (`tests/runner/tests.cmake:1582-1584`) pass.
- **WR-04** — the SG fixed points are now enforced on load: `io_mem_ctrl == $AB`,
  `io_ctrl == $FF`, glasses latches zero, both field heights 192, and the TMS9918A
  register masks are re-applied (`src/state.c:463-492`, `:284-302`, `:867-871`). The
  `tms_keeps[8]` mask is byte-identical to the write path's `tms_masks[8]`
  (`src/vdp.c:370-371`), and `vdp_pending_height` returns 192 unconditionally for the
  TMS profile (`src/vdp.c:150-152`), so the strict load checks cannot reject a live SG
  state.
- **WR-05** — the `.sg`/`.sc` extension now selects the SG-1000 only when the probe named
  no machine (`libretro/libretro.c:791-793`), matching `cogmaster__auto_machine`
  (`runner/probe.c:82-97`): a positive guess wins in both hosts.

Info fixes IN-01 (`docs/states.md:20-24`, `include/cogmaster.h:292-295`,
`docs/runner.md:426`), IN-03 (`src/state.c:368-371`), IN-05 (`libretro/options.h:51`) and
IN-06 (`tests/audio/test_psg.c:519-547`) are correct and verified.

Targeted tests were rebuilt and run from `build/dev` (no source was modified): `psg|state`
(64/64 passed, including `psg.state_continue` and `libretro.state.*`) and
`runner.bios|runner.load.sg1000` (13/13 passed). No frame or audio pin moved.

What remains is one deferred Info (IN-04, the generated `src/cartdb.inc` slot reasons,
correctly postponed to the phase-24 regeneration) and one minor documentation gap left by
the IN-02 edit (below). None of these is a correctness or security defect.

## Critical Issues

None. CR-01 is resolved.

## Warnings

None. WR-01 through WR-05 are resolved.

## Info

### IN-04 (deferred): generated SG-1000 board reasons still say the machine is not emulated

**File:** `src/cartdb.inc:7-13` (surfaced by `src/cart.c:338`)

**Issue:** The slot reasons for Card Catcher, Castle, the Dahjee types, Level 3, Othello
and Terebi Oekaki still read "SG-1000 board; the SG-1000 is not emulated".
**Disposition:** Deferred. `src/cartdb.inc` is generated by `tools/cartdb.c`; the ledger
phase regenerates it, and a hand edit would be undone. Recorded, not actionable this phase.

### IN-02 residual: `ERR_STATE_VERSION` row still omits the profile-pair triggers

**File:** `docs/embedding.md:407`

**Issue:** The IN-02 fix correctly moved a same-format machine mismatch to `ERR_STATE_SIZE`
and removed the bare word "profile" from `ERR_STATE_VERSION`. But `header_check`
(`src/state.c:1026-1032`) also returns `ERR_STATE_VERSION` for a region, TV, video-mode,
FM-unit or boot-mode mismatch, and the embedding row now lists only "format revision,
behaviour revision, ROM or BIOS fingerprint". `docs/states.md:102` names all of them. A
host that reads only the embedding table will not understand why a region change surfaces
as a version error.

**Fix:** Extend the row to match `docs/states.md`, e.g. "the format, behaviour revision,
header size, total size, region, TV, video mode, ROM or BIOS fingerprint, or boot mode does
not match the instance".

---

_Reviewed: 2026-12-11T10:15:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
