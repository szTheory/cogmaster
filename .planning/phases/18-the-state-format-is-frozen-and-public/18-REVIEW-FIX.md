---
phase: 18-the-state-format-is-frozen-and-public
fixed_at: 2026-12-10T00:00:00Z
review_path: ./.planning/phases/18-the-state-format-is-frozen-and-public/18-REVIEW.md
iteration: 1
findings_in_scope: 10
fixed: 10
skipped: 0
status: all_fixed
---

# Phase 18: Code Review Fix Report

**Fixed at:** 2026-12-10
**Source review:** `.planning/phases/18-the-state-format-is-frozen-and-public/18-REVIEW.md`
**Iteration:** 1

**Summary:**
- Findings in scope: 10
- Fixed: 10
- Skipped: 0

**Verification:** the worktree opt-out is in force (`workflow.use_worktrees: false`), so every edit and
commit was made in the main checkout on `phase/18-state-format-frozen-and-public`. The full gate,
`cmake --workflow --preset ci`, ran on the final head (`fc2688c`) and exited 0: 754 of 754 tests in the
ci preset and 5 of 5 in the release step passed.

## Fixed Issues

### WR-01: Seven saved counters are never written or read

**Files modified:** `src/internal.h`, `src/state.c`, `tests/bios/test_bios.c`, `tests/core/state_size.h`, `tests/core/test_state_proof.c`
**Commits:** `9452c1e`, `fc2688c`
**Applied fix:** Removed `frame_ints`, `line_ints`, `nmis`, `vdp_writes_active`, `vdp_fast_accesses`,
`sprite_overflow_lines` and `collision_frames` from `struct cogmaster__counters` (now 12 bytes) and from
`counters_io`, keeping the live `lag_frames`, `open_bus_reads` and `audio_dropped`. Dropped their names from
the BIOS equivalence exclusion list and lowered its pinned count from 72 to 65. Re-measured the state size
with `cogmaster-test-state-proof core.state.cost` (293,510 bytes) and re-pinned `STATE_TESTCARD_SMS2_SIZE`.
The smaller struct shifted `fault_present` and opened a four-byte alignment gap before the fault record, so
that reviewed padding was added to the coverage allowlist.

### WR-02: The API reference's "Every public name" list is stale after API 15

**Files modified:** `docs/embedding.md`
**Commit:** `67927da`
**Applied fix:** Added `cogmaster_state_size`, `cogmaster_state_save`, `cogmaster_state_load` and
`cogmaster_get_system_ram` to the function list, and corrected "nine" statuses to "thirteen".

### WR-03: `src/state.h` documents the old `ERR_ARGUMENT` contract

**Files modified:** `src/state.h`
**Commit:** `1ff0e75`
**Applied fix:** Rewrote the `cogmaster__state_load` comment to name `ERR_STATE_SIZE`, `ERR_STATE_VERSION`
and `ERR_STATE_CORRUPT` by class alongside `ERR_ARGUMENT` for NULL.

### IN-01: The file header still says the checksum covers only the body

**Files modified:** `src/state.c`
**Commit:** `f798d71`
**Applied fix:** The header now says the checksum is chained over header bytes 0 to 31, four zero checksum
bytes and the body, and points at `state_crc` for the exact ranges.

### IN-02: `test_state.c` still says the library has no public state API

**Files modified:** `tests/core/test_state.c`
**Commit:** `fd0b921`
**Applied fix:** Replaced the final clause with "beside the public API-15 path".

### IN-03: `test_state_proof.c` has a stale size comment and unused macros

**Files modified:** `tests/core/test_state_proof.c`
**Commit:** `3098add`
**Applied fix:** The header now says the layout matrix prints the measured size while `cost_case` asserts the
format-18 pin, and the four unused block-size macros were removed.

### IN-04: `core.state.resave_equal` lacks a fault line and a timeout comment disagrees with its value

**Files modified:** `tests/core/tests.cmake`
**Commit:** `11d66eb`
**Applied fix:** Added a `# Fault prevented:` line to `core.state.resave_equal` and rewrote the
`core.state.battery_flush` timeout comment to explain the 120 s value (room for the save file's filesystem
flush and removal).

### IN-05: The fuzz patch selector is one byte

**Files modified:** `tests/fuzz/fuzz_state.c`
**Commit:** `7112a43`
**Applied fix:** Both the field selector and the in-field byte offset now take two bytes into locals, so the
index spans the whole record instead of only body indices 0-255. The reseal keeps the load path under test.

### IN-06: The acceptance oracle rejects a state the load is designed to accept

**Files modified:** `tests/fuzz/fuzz_state.c`
**Commit:** `ca9bc6a`
**Applied fix:** On acceptance the oracle adopts the input's `api_version`, reseals, and then compares, so an
intended `api_version`-only difference (and the chained checksum that follows it) is tolerated while every
other byte stays compared.

### IN-07: The refusal table omits the header `api_version` zero case

**Files modified:** `docs/states.md`
**Commit:** `057cf43`
**Applied fix:** Added the header `api_version` zero case to the `ERR_STATE_CORRUPT` row.

---

_Fixed: 2026-12-10_
_Fixer: Claude (gsd-code-fixer)_
_Iteration: 1_
