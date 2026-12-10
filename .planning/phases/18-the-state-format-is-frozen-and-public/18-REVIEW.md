---
phase: 18-the-state-format-is-frozen-and-public
reviewed: 2026-12-10T16:00:00Z
depth: standard
files_reviewed: 11
files_reviewed_list:
  - src/internal.h
  - src/state.c
  - src/state.h
  - docs/embedding.md
  - docs/states.md
  - tests/bios/test_bios.c
  - tests/core/state_size.h
  - tests/core/test_state.c
  - tests/core/test_state_proof.c
  - tests/core/tests.cmake
  - tests/fuzz/fuzz_state.c
findings:
  critical: 0
  warning: 2
  info: 1
  total: 3
  necessity: 0
status: issues_found
---

# Phase 18: Code Review Report (convergence re-review, round 1 fixes)

**Reviewed:** 2026-12-10T16:00:00Z
**Depth:** standard
**Files Reviewed:** 11
**Status:** issues_found

## Summary

This is the convergence re-review after fix round 1. The ten findings in `18-REVIEW.md` were checked
against the current text and against running binaries where the claim was mechanical:

- **WR-01** is resolved. The seven never-written fields are gone from `struct cogmaster__counters`
  (now 12 bytes, `src/internal.h:40-44`), `counters_io` visits only `lag_frames`, `open_bus_reads`
  and `audio_dropped` (`src/state.c:160-165`), the tripwire is `== 12u` (`src/state.c:62`), the BIOS
  exclusion list no longer names them and its pin is `EQ_EXCLUDED_NAMES 65u`
  (`tests/bios/test_bios.c:979,1119-1135`; the array holds exactly 65 entries). The size pin is
  re-measured: running `build/ci/tests/cogmaster-test-state-proof core.state.cost . save 10` printed
  `state_cost bytes=293510`, matching `STATE_TESTCARD_SMS2_SIZE 293510u`
  (`tests/core/state_size.h:8`). The coverage allowlist gained the four-byte gap between
  `fault_present` and `fault` (`tests/core/test_state_proof.c:845-847`); running the `coverage` case
  exited 0 on the `build/ci` fixtures, so the interval neither overlaps a visited field nor leaves a
  hole. The removed names appear nowhere under `src/`, `tests/`, `docs/`, `include/`, `runner/`,
  `host/` or `libretro/` (the `nmis` hits in `tests/libretro/gun.h` are an unrelated local variable).
- **WR-02** is only partly resolved (see WR-01 below). The four API-15 calls are added to the names
  paragraph and the count is corrected to "thirteen", and `docs/embedding.md` is 34,248 bytes, under
  the 38,912 cap. But the "thirteen ... values above" points at a status table that still lists ten.
- **WR-03** is resolved: `src/state.h:43-49` now names `ERR_STATE_SIZE`, `ERR_STATE_VERSION` and
  `ERR_STATE_CORRUPT` by class.
- **IN-01** is resolved (`src/state.c:29-32` describes the chained CRC over header 0-31, the four
  zero checksum bytes and the body).
- **IN-02** is resolved (`tests/core/test_state.c:1-4` now says "beside the public API-15 path").
- **IN-03** is resolved (the header now says the matrix prints the measured size and `cost_case`
  asserts the pin; the four unused macros are gone).
- **IN-04** partly regressed: the `resave_equal` fault line is correct, but the same two lines were
  also pasted onto `battery_flush` (see WR-02 below). The 120 s timeout comment is now explained.
- **IN-05** is resolved (`tests/fuzz/fuzz_state.c:213-215,219-221` take two bytes for both selectors;
  parentheses make the index `((hi << 8) | lo) % body_count`, spanning the whole record).
- **IN-06** is resolved (`tests/fuzz/fuzz_state.c:169-174` adopts the input `api_version` and reseals
  before the `memcmp`, so only that intended difference is tolerated).
- **IN-07** is resolved (`docs/states.md:67` adds the header `api_version` zero case to the CORRUPT
  row).

No new dead field, no new size mismatch and no new coverage hole was found. Two fix regressions and
one residual documentation gap remain.

## Warnings

### WR-01: "thirteen statuses above" points at a table that still lists ten, and the state calls are missing from the function table

**File:** `docs/embedding.md:460` (status table `docs/embedding.md:388-399`; function table `docs/embedding.md:401-415`)
**Issue:** The WR-02 fix changed "the nine `COGMASTER_STATUS_*` values above" to "the thirteen
`COGMASTER_STATUS_*` values above", but the status table immediately above it still has only ten rows:
`OK`, `ERR_ARGUMENT`, `ERR_STRUCT_SIZE`, `ERR_NO_MEMORY`, `ERR_BUFFER_TOO_SMALL`, `ERR_NO_CONTENT`,
`ERR_PROFILE_REJECTED`, `ERR_UNSUPPORTED_SIZE`, `ERR_SAVE_SIZE`, `ERR_UNSUPPORTED_BOARD`. The three
statuses this phase appends (`ERR_STATE_SIZE` 10, `ERR_STATE_VERSION` 11, `ERR_STATE_CORRUPT` 12,
defined at `include/cogmaster.h:30-32`) are not listed, so the stated count and its own table now
disagree. The "Functions and statuses" table (lines 401-415) also omits `cogmaster_state_size`,
`cogmaster_state_save`, `cogmaster_state_load` and `cogmaster_get_system_ram`, so the return-status
column carries none of the state calls; only the prose names paragraph (lines 451-454) mentions them.
`docs.api_names` passes because it scans the union of `embedding.md`, `saves.md`, `boards.md` and
`states.md` (and `states.md` carries the actual status table), which is why the contradiction is not
caught by a gate.
**Fix:** Add three rows to the status table at lines 390-399:
```markdown
| `COGMASTER_STATUS_ERR_STATE_SIZE` | 10 | a state buffer whose length is not the state size |
| `COGMASTER_STATUS_ERR_STATE_VERSION` | 11 | a state header whose format, behaviour, header, total size, profile, ROM CRC-32, boot or BIOS CRC-32 does not match |
| `COGMASTER_STATUS_ERR_STATE_CORRUPT` | 12 | a state with a bad magic, checksum, out-of-range field or failed cross-field rule |
```
and add the four state calls to the function table (lines 403-415) with their reachable statuses,
matching `docs/states.md:63-72`.

### WR-02: `core.state.battery_flush` carries `core.state.resave_equal`'s fault text, so it names a fault it does not prevent

**File:** `tests/core/tests.cmake:111-114`
**Issue:** The IN-04 fix was supposed to add a `# Fault prevented:` line to `core.state.resave_equal`
and explain the battery-flush timeout. Instead the resave fault text was pasted above
`core.state.battery_flush` as well, so the identical two lines
"a save/load/re-save that changes the blob, or an APPLY visit an omission control would miss." now
appear twice: once misattached to `battery_flush` (lines 111-112) and once correctly on
`resave_equal` (lines 134-135). `battery_flush` tests a save, a changed span, a real flush, and a
600-load no-op rewind (`tests/core/test_state_proof.c:730-815`); it does no re-save comparison and no
omission control, so the comment describes a different gate. This leaves `battery_flush` without a
statement of the fault it actually prevents, which AGENTS.md rule 7 ("Every gate names the fault it
prevents") requires, and a maintainer reading the comment would look for coverage the test does not
have.
**Fix:** Replace lines 111-112 with the battery-flush fault, e.g.:
```cmake
# Fault prevented: a restored battery span a host flush skips, so new save
# bytes are lost, or an identical rewind that rewrites the save file every frame.
```

## Info

### IN-01: The "Every public name" list still omits three public functions

**File:** `docs/embedding.md:451-454`
**Issue:** The paragraph is introduced as "Every public name, for reference", but it does not list
`cogmaster_get_battery`, `cogmaster_import_battery` or `cogmaster_set_input`; `cogmaster_set_input`
appears only in prose at line 9, and the other two do not appear in `embedding.md` at all. These are
pre-existing omissions (the prior review noted them parenthetically inside WR-02) rather than
regressions from this round, and the API-15 additions the fix targeted are present. The list is now
accurate for the names this phase adds but still not literally "every public name".
**Fix:** Add the three calls to the function list, or soften the lead-in to "The public names this
guide covers" so the claim matches the list.

---

_Reviewed: 2026-12-10T16:00:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
