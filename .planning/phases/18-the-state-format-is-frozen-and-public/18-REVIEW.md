---
phase: 18-the-state-format-is-frozen-and-public
reviewed: 2026-12-10T12:00:00Z
depth: standard
files_reviewed: 51
files_reviewed_list:
  - .github/workflows/ci.yml
  - cmake/WlaDx.cmake
  - docs/audio.md
  - docs/embedding.md
  - docs/perf-fuzz.md
  - docs/saves.md
  - docs/states.md
  - include/cogmaster.h
  - quality.json
  - scripts/fetch-pin.sh
  - src/bus.c
  - src/frame.c
  - src/instance.c
  - src/internal.h
  - src/state.c
  - src/state.h
  - src/vdp.c
  - src/vdp_render.c
  - tests/abi/tests.cmake
  - tests/api/v14.c
  - tests/api/v15.c
  - tests/bios/test_bios.c
  - tests/bus/test_bus.c
  - tests/bus/tests.cmake
  - tests/cmake/firmware_scan.cmake
  - tests/core/state_size.h
  - tests/core/test_state.c
  - tests/core/test_state_proof.c
  - tests/core/tests.cmake
  - tests/fixtures/tests.cmake
  - tests/fuzz/fuzz_pad.c
  - tests/fuzz/fuzz_state.c
  - tests/fuzz/seeds.c
  - tests/fuzz/tests.cmake
  - tests/inventory/ci.txt
  - tests/inventory/fuzz.txt
  - tests/inventory/nofp.txt
  - tests/inventory/wasm32.txt
  - tests/io/input_cases.h
  - tests/mapper/test_battery.c
  - tests/mapper/test_eeprom.c
  - tests/mapper/test_mapper_ext.c
  - tests/policy/firmware_release_cases.cmake
  - tests/policy/tests.cmake
  - tests/policy/tooling_cases.cmake
  - tests/ports/test_glasses.c
  - tests/ports/test_state.c
  - tests/vdp/test_background.c
  - tests/vdp/test_geometry.c
  - tests/vdp/test_gg.c
  - tests/vdp/test_timing.c
findings:
  critical: 0
  warning: 3
  info: 7
  total: 10
  necessity: 0
status: issues_found
---

# Phase 18: Code Review Report

**Reviewed:** 2026-12-10T12:00:00Z
**Depth:** standard
**Files Reviewed:** 51
**Status:** issues_found

## Summary

Phase 18 freezes the saved-state format at 18, exposes API 15 (`cogmaster_state_size/save/load`,
`cogmaster_get_system_ram`), adds the three refusal statuses, layout G, the fault-pair table, the
battery-generation rule, the fork/coverage/rewind/run-ahead proofs and `fuzz.state`, and adds the
TUNE-19/TUNE-20 tooling fixes. No structural findings or external-reviewer evidence were supplied.

The phase's own lenses were checked directly and hold up: every early return in `cogmaster__state_load`
and the whole header-only pass run before APPLY and read only (`src/state.c:964-1032`); VALIDATE mutates
nothing (`src/state.h:109-119`, and the only `memset`/per-field stores are APPLY-guarded); the fuzz
oracle compares the full `sizeof(struct cogmaster)` after a refusal. The battery generation advances in
`mapper_io` only when a byte inside `cogmaster__battery_length(m)` actually changes
(`src/state.c:425-450`), and the 600-load rewind test exercises the no-op path. `cogmaster__crop`
is called with the picture height at all three call sites (`src/vdp.c:111`, `src/vdp_render.c:286`,
`src/state.c:845`), and layout G saves rows 0-192 inclusive, `completed` whole and `lcd.pixels` whole.
The `u16_block` codec is byte-wise little-endian, never a native `memcpy`. `fuzz_state.c` reseals before
loading, passes an exact-length buffer in raw mode and handles the zero-length case. New tests are
registered with fault comments (except IN-04), no test self-skips, the three inventories are sorted and
match, and no planning ID, float, host clock or GPL source appears in `src/`.

The findings below are mostly defects of the freeze itself (dead saved fields that can never be removed
after this release) and stale documentation of the now-frozen contract. No critical (memory-safety,
crash or data-loss) defect was found in the state path.

## Warnings

### WR-01: Seven saved counters are never written or read, and format 18 freezes them forever

**File:** `src/state.c:161-169` (visitor), `src/internal.h:40-51` (struct)
**Issue:** `counters_io` saves all ten `struct cogmaster__counters` fields, but the core never increments
`frame_ints`, `line_ints`, `nmis`, `vdp_writes_active`, `vdp_fast_accesses`, `sprite_overflow_lines` or
`collision_frames` anywhere in `src/` (a whole-tree search finds only the declarations and the visitor;
the only `m->counters.*` writers are `src/io.c:163` for `open_bus_reads`, `src/frame.c:87` for
`lag_frames` and `src/synth.c:230-231` for `audio_dropped`). Nothing reads the seven either: the BIOS
equivalence table only lists them as `why_count` exclusions (`tests/bios/test_bios.c:1131-1141`). So every
saved state carries 28 bytes of guaranteed zeros, and this phase's context asserts the opposite:
`.planning/phases/18-the-state-format-is-frozen-and-public/18-CONTEXT.md:46` says "No other saved field is
reader-less." Once a host has written a format-18 state they can never be removed without a format bump.
**Fix:** This is the last commit before the format ships. Either delete the seven fields from
`struct cogmaster__counters` and `counters_io` (then re-measure the size, update
`tests/core/state_size.h` and drop the names from the `eq_excluded[]` table in `tests/bios/test_bios.c`),
or add the increments/consumers that justify keeping them and record that decision; do not freeze dead
bytes.

### WR-02: The API reference's "Every public name" list is stale after API 15

**File:** `docs/embedding.md:451-459`
**Issue:** The function run on lines 451-455 lists `cogmaster_get_versions` … `cogmaster_peek` but omits
the four names this phase adds (`cogmaster_state_size`, `cogmaster_state_save`, `cogmaster_state_load`,
`cogmaster_get_system_ram`; pre-existing `cogmaster_get_battery`, `cogmaster_import_battery` and
`cogmaster_set_input` are also absent). Line 459 still says "the nine `COGMASTER_STATUS_*` values above"
while the header now defines thirteen (OK plus the twelve error statuses at
`include/cogmaster.h:20-32`). `docs.api_names` passes only because it scans the union of embedding.md,
saves.md, boards.md and states.md, and states.md names the new calls — so the check does not catch the
list contradiction.
**Fix:** Add the four state calls to the function list, update "nine" to "thirteen" (or drop the count
and refer to the status block), and add the missing battery/input calls if the list is meant to be
complete.

### WR-03: `src/state.h` documents the old `ERR_ARGUMENT` contract for `cogmaster__state_load`

**File:** `src/state.h:43-47`
**Issue:** The comment says `cogmaster__state_load` returns "ERR_ARGUMENT for NULL or for any state that
is the wrong size, fails its checksum or holds a field out of range". The implementation returns
`ERR_STATE_SIZE` for a wrong size, `ERR_STATE_VERSION` for the header keys and `ERR_STATE_CORRUPT` for
bad magic/checksum/field (`src/state.c:995-1032`). This is exactly the contract this phase changed
(STATE-07); internal callers (the sweep, the fuzz oracle, `tests/ports/test_state.c`) now branch on the
new statuses, so the header comment is actively misleading.
**Fix:** Rewrite the comment to name the three appended statuses and their classes, for example:
"ERR_NO_CONTENT before a load; ERR_STATE_SIZE for a length other than the state size; ERR_STATE_VERSION
for a header key mismatch; ERR_STATE_CORRUPT for a bad magic, checksum or field; ERR_ARGUMENT for NULL."

## Info

### IN-01: The file header still says the checksum covers only the body

**File:** `src/state.c:29-30`
**Issue:** "The body CRC-32 covers every byte after the header." Since STATE-04 the field is a chained
CRC over header bytes 0-31, four zero bytes and body bytes 36 to the end (`src/state.c:877-886`), so the
header is covered too — the sentence describes the pre-format-18 behaviour. The field name
`body_crc32` is frozen, but the prose should not misstate what a tamperer can change undetected.
**Fix:** Say the checksum is chained over the header (minus the checksum field) and the body, and point
at `state_crc` for the exact ranges.

### IN-02: `test_state.c` still says the library has no public state API

**File:** `tests/core/test_state.c:1-4`
**Issue:** The file header ends "the library has no public state API yet", but this same file runs
`test_public_roundtrip` and `test_system_ram_persist` over the public API. `tests/core/tests.cmake:39-40`
was updated to say "called directly beside the public state path"; the source header was not.
**Fix:** Replace the final clause with "beside the public API-15 path."

### IN-03: `test_state_proof.c` has a stale size comment and three unused macros

**File:** `tests/core/test_state_proof.c:9-11`, `tests/core/test_state_proof.c:34-37`
**Issue:** The header says "The state size is measured and printed; it is never a compiled-in constant",
but the file now includes `state_size.h` and `cost_case` asserts `STATE_TESTCARD_SMS2_SIZE`. Macros
`FIELD_SAVED_ROWS`, `FIELD_PIXELS_SAVED`, `COMPLETED_PIXELS` and `LCD_PIXELS` (lines 34-37) are defined
and never used (the block widths are read from the record instead).
**Fix:** Drop the macros and adjust the header sentence to say the layout matrix prints the measured
size while the format-18 pin is asserted by `cost_case`.

### IN-04: `core.state.resave_equal` registration does not name the fault it prevents, and one timeout comment disagrees with its value

**File:** `tests/core/tests.cmake:131-136`, `tests/core/tests.cmake:111-115`
**Issue:** Rule 7 requires every gate to name the fault it prevents; every other phase registration has a
`# Fault prevented:` line, but `resave_equal` only describes what the test does. Separately,
`core.state.battery_flush` says "Timeout: 60 s floor" and then sets `TIMEOUT 120`, which the comment does
not explain.
**Fix:** Add a `# Fault prevented: a save/load/re-save that changes the blob, or an APPLY visit an
omission control would miss.` line, and either set the battery-flush timeout to 60 or state why it is 120.

### IN-05: The fuzz patch selector is one byte, so most of the body is never mutated

**File:** `tests/fuzz/fuzz_state.c:205`
**Issue:** `fields[body_start + next8(&s) % body_count]` (and `at = next8(&s) % f->width` on line 209)
draws its index from a single byte. The baseline record has roughly 25,000 body fields, so patch mode can
only ever reach body indices 0-255: counters, the fault record, the Z80, the bus and the first part of the
VDP registers/CRAM/VRAM. Work RAM, the mapper, the PSG, the synthesiser, the OPLL block and all three
pixel buffers are unreachable by the mutator, so the "checksum-valid hostile state" proof covers a small
fraction of the body.
**Fix:** Consume two bytes for the selector (e.g. `(next8(&s) << 8 | next8(&s))`) so the index spans the
whole record; resealing still keeps the load path the thing under test.

### IN-06: The acceptance oracle rejects a state the load is designed to accept

**File:** `tests/fuzz/fuzz_state.c:156-170`
**Issue:** The oracle requires an accepted state to re-save byte-equal. `api_version` is informational by
design (STATE-07): a raw-mode buffer of exactly the state size with `api_version` 1..UINT32_MAX-other-than-15
and a correct CRC loads successfully, but re-saving writes `COGMASTER_API_VERSION` (15) and the oracle
aborts, reporting a product bug for intended behaviour. The patch mode cannot trigger this (it edits only
offset >= 64), so it is latent, and libFuzzer is unlikely to synthesize a 293,538-byte CRC-valid header —
but the oracle is over-strict relative to the frozen contract.
**Fix:** Compare re-saves with the `api_version` field masked out (or require equality only for states the
target produced), or document why raw-mode acceptance implies canonical bytes.

### IN-07: The refusal table omits the header `api_version` zero case

**File:** `docs/states.md:67` (and `docs/states.md:74-76`)
**Issue:** The `ERR_STATE_CORRUPT` row says "the magic, the chained checksum or any body field is out of
range". `api_version` is a header field (offset 20) and a zero is refused as `ERR_STATE_CORRUPT` from
VALIDATE (`src/state.c:119`), not by the header pass — a fourth corruption source outside the row's
wording.
**Fix:** Add "the header `api_version` is zero" to the CORRUPT row (it is already mentioned in prose at
line 74, just not classified).

---

_Reviewed: 2026-12-10T12:00:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
