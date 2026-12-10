---
phase: 19-save-states-in-retroarch
reviewed: 2026-12-10T08:46:15Z
depth: standard
files_reviewed: 18
files_reviewed_list:
  - .github/workflows/ci.yml
  - README.md
  - docs/conformance.md
  - docs/controllers.md
  - docs/embedding.md
  - docs/hosted.md
  - docs/saves.md
  - docs/states.md
  - libretro/CMakeLists.txt
  - libretro/cogmaster_libretro.info.in
  - libretro/libretro.c
  - quality.json
  - tests/cmake/repository.sh
  - tests/inventory/ci.txt
  - tests/libretro/battery.h
  - tests/libretro/host.c
  - tests/libretro/state.h
  - tests/libretro/tests.cmake
findings:
  critical: 0
  warning: 3
  info: 3
  total: 6
  necessity: 1
status: issues_found
---

# Phase 19: Code Review Report

**Reviewed:** 2026-12-10T08:46:15Z
**Depth:** standard
**Files Reviewed:** 18 (plus `tests/retroarch/checkpoint.c`, confirmed deleted)
**Status:** issues_found

## Summary

The adapter's save-state and system-RAM work is functionally sound. `serialize_size` is cached only after a
successful load, zeroed on unload, never hardcoded; `retro_serialize` refuses NULL/zero/short before any write and
zeroes only the tail after a successful save; `retro_unserialize` refuses the same three cases and loads exactly
the cached size from a longer buffer. Every early return refuses before a write, and the core save/load routines
(`src/state.c`) fail before writing on all refusal paths, so no partial writes are reachable. `RETRO_MEMORY_SYSTEM_RAM`
goes through one helper over `cogmaster_get_system_ram`, is NULL/0 before load and after unload, and the
SAVE_RAM path is unchanged. An unserialize does not touch `stereo`, `last_eye`, the hysteresis, `phaser_cursor`,
`phaser_aim` or `aim_rect`. The replay shim, its target, inventory rows and CI artifact are gone with no live
references, the `.info` claims are each mapped, `quality.json` floors match the measured 762/717 inventories, and
the core/header diff against `origin/main` is empty.

I built and ran the affected tests at this head. `libretro.state.roundtrip`, `.roundtrip.rgb565`, `.roundtrip.gg`,
`libretro.state.presentation`, `libretro.state.system_ram`, the three `libretro.info_claims` cases and the
docs/policy gates all passed (7/7 and 8/8 in two targeted `ctest --preset ci` runs). The findings below are about
a claim-gate blind spot, two test-efficacy defects, and comment/coverage claims that overstate what the tests do;
none is a production correctness or security defect.

## Critical Issues

None.

## Warnings

### WR-01: The `.info` claims gate silently skips any claim whose value is not one bare lowercase token

**File:** `tests/cmake/repository.sh:90`
**Issue:** The rewritten `info_claims` rule only inspects lines matching `^[a-z_0-9]+ = "[a-z_]+"$`. A claim line
whose value is a token list (`savestate_features = "serialized,deterministic"`), contains a space, a digit, a
hyphen or uppercase is skipped entirely, so an unbacked value can ship without failing the gate that
`background` claims to enforce. I verified it: with a fixture containing
`supports_no_game = "true"` plus `savestate_features = "serialized,deterministic"`, running
`cmake -DINFO=<fixture> -DINVENTORY=tests/inventory/ci.txt -DCHECK=info_claims -P tests/cmake/repository.cmake`
exits 0, though `savestate_features=deterministic` is mapped to no test. The self-test only exercises a
single-token value, so it cannot catch this.
**Fix:** Match any quoted value and validate every token, for example:
```awk
/^[a-z_0-9]+ = "[^"]*"$/ && $1!="is_experimental" {
  k=$1; v=$0; sub(/^[a-z_0-9]+ = "/,"",v); sub(/"$/,"",v)
  if (k=="savestate_features") { sub(/^firmware[0-9]+/,"firmware",k); n=split(v,t,/[ ,]+/)
    for(i=1;i<=n;i++){ pair=k "=" t[i]; if(!(pair in claims)||!(claims[pair] in inventory)){print $0 " maps to no test"; bad=1} } }
  else if (v=="true") { sub(/^firmware[0-9]+/,"firmware",k); ... }
}
```
and add a self-test fixture with the comma-separated value.

### WR-02: Bounds checks before the `st_ref` indexes do not stop execution, so a fixture regression reads out of bounds

**File:** `tests/libretro/state.h:323-348`
**Issue:** `CHECK` increments `check_failures` and continues (`tests/check.h:6-9`). `CHECK(f >= 2u)` and
`CHECK(f + 3u <= STATE_PRESENT_FRAMES)` do not return, yet the code then evaluates `st_ref[f - 1u]` (line 340)
and `st_ref[i - 1u]` (line 348). If the 3-D fixture ever stops producing a differing frame (`f` stays 0), the
test reads `st_ref[SIZE_MAX]`; if the first difference moves to frame 14 or later (`f >= 14`), the loop reads
`st_ref[16..18]` past the 16-entry array. The exact regression this test exists to catch therefore crashes with
undefined behaviour instead of failing cleanly.
**Fix:** Fail closed on the guard before any indexing:
```c
if (f < 2u || f + 3u > STATE_PRESENT_FRAMES) {
    fprintf(stderr, "presentation fixture: no usable differing frame (f=%u)\n", f);
    p_unload_game();
    p_deinit();
    return 1;
}
```

### WR-03: The 3-D case does not actually detect a `last_eye`-only reset, contrary to the plan's coverage claim

**File:** `tests/libretro/state.h:329-359` (delivered picture logic at `libretro/libretro.c:546-557`)
**Issue:** `19-02-SUMMARY.md` states "an unserialize that reset stereo or last_eye fails there" and the negative
control is said to prove it. The negative control (lines 353-359) zeroes a fresh session's caches, which proves
only the *both-caches-zero* case. In this alternating-eye fixture a reset of `last_eye` alone is unobservable:
after the reload, `stereo` is still greater than 0, so the held chosen-eye picture is still returned; only the
re-arm is deferred one frame, and the eye changes again on the next frame, restoring the same picture. The
delivered hashes therefore match and the test passes even though `last_eye` was reset. The production code is
correct (it never resets either cache); the deficiency is that the test does not provide the regression
protection the summary claims.
**Fix:** Either add a case whose eye sequence makes a lost `last_eye` change the delivered picture (e.g. a
repeated or skipped eye so `last_eye` participates in re-arming more than a single frame), or correct the
coverage claim in the summary to state that only a full cache reset is proved.

## Info

### IN-01: `state.h` says the tests never compare raw state bytes, but they do

**File:** `tests/libretro/state.h:1-20,157-167`
**Issue:** The header comment (and `19-02-SUMMARY.md` coverage D5: "no raw state byte; every comparison is a
delivered frame or PCM hash") is contradicted by the tail scan at lines 160-165 and
`CHECK(memcmp(buf, buf2, size) == 0)` at line 167. Those byte reads are legitimate (they prove the
tail-zeroing and two-saves-equal properties required by HOST-01), but the comment and the coverage entry
overstate the test and could lead a future maintainer to delete the checks or trust an unsupported claim.
**Fix:** Reword the header comment to say behavioural equivalence is proved through hashes only, while the
save-tail and equal-save properties are byte checks on endpoints, and correct coverage entry D5.

### IN-02: "no byte count is written here" is contradicted by the literal 8192 on the next lines

**File:** `tests/libretro/state.h:430-446`
**Issue:** The comment says "The length and address come from the library's accessor for the same card; no byte
count is written here," but line 446 asserts `ref_len == 8192u` (and `host.c:898` and `battery.h:55` assert the
same literal). Asserting the library's documented 8 KiB is reasonable; the comment is what is wrong.
**Fix:** Either drop the comment's "no byte count" clause or make the assertion derive from the accessor and keep
the literal only as a named constant with a hardware citation.

### IN-03: Already-defended-elsewhere — `lr_system_ram` repeats the accessor's guard and zeroing

**File:** `libretro/libretro.c:883-893`
**Category:** necessity
**Issue:** `cogmaster_get_system_ram` (`src/instance.c:405-418`) already sets `*data = NULL` and `*length = 0`
on entry, returns `COGMASTER_STATUS_ERR_ARGUMENT` for a NULL instance/outputs, and returns
`COGMASTER_STATUS_ERR_NO_CONTENT` when `m->loaded` is false — all with the outputs zeroed. The helper's
`!loaded` short-circuit and its second `*data = NULL; *length = 0` after a failed call therefore defend a state
the public accessor fully owns. It is harmless, and the deliberate double-zero was called out in the plan, so
this is an Info-level simplification rather than a warning: removing the post-call re-zero (keeping the
pre-call zero) preserves the "never a length with a NULL pointer" invariant while shortening the helper.
**Fix:** Drop the redundant reset inside the failure branch, or keep it and trim the comment to say it mirrors
the accessor contract.

---

_Reviewed: 2026-12-10T08:46:15Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
