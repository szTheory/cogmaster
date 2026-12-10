---
phase: 19-save-states-in-retroarch
fixed_at: 2026-12-10T08:52:01Z
review_path: .planning/phases/19-save-states-in-retroarch/19-REVIEW.md
iteration: 1
findings_in_scope: 6
fixed: 6
skipped: 0
status: all_fixed
---

# Phase 19: Code Review Fix Report

**Fixed at:** 2026-12-10T08:52:01Z
**Source review:** `.planning/phases/19-save-states-in-retroarch/19-REVIEW.md`
**Iteration:** 1

**Summary:**
- Findings in scope: 6
- Fixed: 6
- Skipped: 0

## Fixed Issues

### WR-01: The `.info` claims gate silently skips any claim whose value is not one bare lowercase token

**Files modified:** `tests/cmake/repository.sh`, `tests/libretro/tests.cmake`, `tests/inventory/ci.txt`
**Commit:** 0db0606
**Applied fix:** The `info_claims` awk now matches any quoted value, splits `savestate_features` on commas and whitespace and validates every token against the claim map. A new registered self-test (`libretro.info_claims.self_test.tokens`, with its sorted inventory row) uses `savestate_features = "serialized,deterministic"` and requires the second, unmapped token to fail the check.

### WR-02: Bounds checks before the `st_ref` indexes do not stop execution, so a fixture regression reads out of bounds

**Files modified:** `tests/libretro/state.h`
**Commit:** 29e1e32
**Applied fix:** Replaced the non-fatal `CHECK` guards with a fail-closed `if` that prints the offending `f`, unloads, deinitializes and returns 1 before any `st_ref[f - 1u]` or `st_ref[i - 1u]` index.
**Status:** fixed: requires human verification (control-flow guard change; tests pass).

### WR-03: The 3-D case does not actually detect a `last_eye`-only reset, contrary to the plan's coverage claim

**Files modified:** `tests/libretro/state.h`, `.planning/phases/19-save-states-in-retroarch/19-02-SUMMARY.md`
**Commit:** e623eb8
**Applied fix:** Corrected the coverage claim rather than adding an unproved case. The negative-control comment, the summary's key decisions, D3, D5, decisions and next-phase notes now state that only a full reset of both 3-D caches is proved, and that a `last_eye`-only reset is not observable in this alternating-eye fixture. No production code was changed.

### IN-01: `state.h` says the tests never compare raw state bytes, but they do

**Files modified:** `tests/libretro/state.h`, `.planning/phases/19-save-states-in-retroarch/19-02-SUMMARY.md`
**Commit:** dab66f3
**Applied fix:** Reworded the header comment and corrected coverage entry D5: behavioural equivalence is proved through delivered frame and PCM hashes only, while the zeroed-tail and two-saves-equal properties are byte checks on the saved endpoints.

### IN-02: "no byte count is written here" is contradicted by the literal 8192 on the next lines

**Files modified:** `tests/libretro/state.h`
**Commit:** dab66f3
**Applied fix:** Dropped the false "no byte count is written here" clause; the comment now says the assertion pins the documented 8 KiB of work RAM.

### IN-03: Already-defended-elsewhere — `lr_system_ram` repeats the accessor's guard and zeroing

**Files modified:** `libretro/libretro.c`
**Commit:** feb39a5
**Applied fix:** Kept the guard and the zeroing, and made the comment say why: `lr_unload` forgets the frontend game without unloading the core instance, so the accessor's `loaded` stays true and the adapter's own `loaded` flag must gate the export. A trial removal of the guard failed `libretro.state.system_ram`, confirming the review's premise was wrong.
**Status:** fixed: requires human verification (necessity finding; behavior unchanged, comment only).

## Verification

Verification ran in the main checkout (`workflow.use_worktrees` is `false` for this project), so the results are reproducible from this tree.

- `cmake --workflow --preset ci` exit 0 (758 of 758 tests passed, including `libretro.state.*` and all four `libretro.info_claims*` tests).
- `cmake --workflow --preset hygiene` exit 0 (84 of 84 tests passed).
- The `info_claims` check was also run directly against the real `.info` (exit 0) and the two negative fixtures (both exit 1 with the expected message).

---

_Fixed: 2026-12-10T08:52:01Z_
_Fixer: Claude (gsd-code-fixer)_
_Iteration: 1_
