---
phase: 19-save-states-in-retroarch
reviewed: 2026-12-10T09:10:00Z
depth: standard
files_reviewed: 8
files_reviewed_list:
  - tests/cmake/repository.sh
  - tests/libretro/state.h
  - tests/libretro/tests.cmake
  - tests/inventory/ci.txt
  - libretro/libretro.c
  - .planning/phases/19-save-states-in-retroarch/19-02-PLAN.md
  - .planning/phases/19-save-states-in-retroarch/19-02-SUMMARY.md
  - .planning/phases/19-save-states-in-retroarch/19-04-SUMMARY.md
findings:
  critical: 0
  warning: 1
  info: 1
  total: 2
  necessity: 0
status: issues_found
---

# Phase 19: Code Review Report (convergence re-review after fix round 1)

**Reviewed:** 2026-12-10T09:10:00Z
**Depth:** standard
**Files Reviewed:** 8 (the five source/inventory files in scope, plus the three phase documents whose claims the fix round touched or contradicted)
**Status:** issues_found

## Summary

All six findings from `19-REVIEW.md` are resolved in the shipped code, the adapter's behaviour is unchanged, and no regression was found in the code paths the fix round touched. I verified each fix against the source rather than the fix report:

- **WR-01 fixed.** `tests/cmake/repository.sh:90-92` now matches `^[a-z_0-9]+ = "[^"]*"$`, strips the value, and for `savestate_features` splits on `/[ ,]+/` and validates every token against the `key=value` map. I ran the real check directly: `serialized,deterministic`, `serialized, deterministic`, `serialized\tdeterministic`, `SERIALIZED` and `serialized,serialized` all behave correctly (the first four exit 1 naming the line; the duplicate-token value exits 0), and the real `libretro/cogmaster_libretro.info.in` exits 0. No token is skipped for any non-empty value. `libretro.info_claims.self_test.tokens` is registered (`tests/libretro/tests.cmake:383-395`) and its inventory row (`tests/inventory/ci.txt:379`) is in correct sorted order (`LC_ALL=C sort -c` passes; the row only needs to exist in `ci.txt`, the sole inventory that registers libretro tests).
- **WR-02 fixed.** `tests/libretro/state.h:327-332` returns 1 (after unload/deinit) before any `st_ref[f - 1u]` or `st_ref[i - 1u]` index. The guard `f < 2u || f + 3u > STATE_PRESENT_FRAMES` exactly covers the two indices used (max `f + 2`), so no fall-through remains.
- **WR-03 fixed in the summary and the test.** `tests/libretro/state.h:19-22,362-364` and `19-02-SUMMARY.md:55,80,125,147,172` now state that only a full reset of both 3-D caches is proved and that a `last_eye`-only reset is unobservable in this alternating-eye fixture. See WR-04 for the residual in the plan.
- **IN-01/IN-02 fixed.** The header (`state.h:9-15`) now distinguishes hash-based behavioural equivalence from the tail/two-saves endpoint byte checks, matching the tail scan (164-169) and `memcmp` (171). The system-RAM comment (`state.h:439-440`) now says the assertion pins the documented 8 KiB, matching `CHECK_EQ_U64(ref_len, 8192u)`.
- **IN-03 fixed.** `libretro/libretro.c:877-896` keeps the adapter gate and documents why it is not redundant; the fix commit `feb39a5` is comment-only, so no adapter behaviour changed.

I built/ran the affected tests at this head: `libretro.state.roundtrip`, `.roundtrip.rgb565`, `.roundtrip.gg`, `.state.presentation`, `.state.system_ram`, and all four `libretro.info_claims*` tests passed (9/9 in one targeted `ctest --preset ci` run). The remaining findings are documentation accuracy in the phase artifacts, not code defects.

## Critical Issues

None.

## Warnings

### WR-04: The plan still claims the presentation test catches a `last_eye`-only reset, which WR-03 established it does not

**File:** `.planning/phases/19-save-states-in-retroarch/19-02-PLAN.md:148` (also `:50`, `:182`)
**Issue:** WR-03's root defect was the claim that the 3-D case catches a reset of `last_eye`. The fix corrected `19-02-SUMMARY.md` and the `state.h` comments, but the plan — the document a future maintainer most often reads to understand the test's intent — still says: "an unserialize that reset `stereo` or `last_eye` delivers the raw opposite-eye frame and fails here" (line 148), and both threat-table mitigations say the hash proof covers leaving `last_eye` untouched (lines 50 and 182). `19-02-PLAN.md` was already revised once in a fix round (`aabde11`), so plans are treated as editable here. The delivered test and the corrected summary now contradict the plan on exactly the point at issue, so the phase artifacts are internally inconsistent about what the test proves. Production code is untouched and correct; this is a documentation-accuracy defect.
**Fix:** Revise line 148 and the T-19-03 mitigation (lines 50 and 182) to match the summary: an unserialize that zeroed the held-eye countdown (`stereo`) fails the frame check, while a reset of `last_eye` alone is not observable in this alternating-eye fixture. Alternatively, if full `last_eye` coverage is required, add an eye sequence where a lost `last_eye` changes the delivered picture before re-arming.

## Info

### IN-04: `19-04-SUMMARY.md` describes the pre-fix single-token matcher and predates the new tokens self-test

**File:** `.planning/phases/19-save-states-in-retroarch/19-04-SUMMARY.md:166-167` (also `:74`, `:86`)
**Issue:** The WR-01 rewrite changed the `info_claims` matcher from `^[a-z_0-9]+ = "[a-z_]+"$` to `[^"]*` with comma/space token splitting, and added `libretro.info_claims.self_test.tokens` (a fourth `info_claims*` test). The summary still says "Every line matching `^[a-z_0-9]+ = "[a-z_]+"$` … is looked up as `key=value`" and describes only the `deterministic` self-test; its key-decisions entry still says `tests.ci` is 762 (now 763 lines) and coverage D1 cites "3 of 3 passed" for a `-R '^libretro\.info_claims'` selection that now matches four tests. A reader would conclude multi-token values are silently skipped — the precise bug WR-01 fixed. This is stale documentation introduced by the fix round, not a behaviour defect; the shipped check and test are correct.
**Fix:** Amend the summary (or append a fix-round note) to describe the any-quoted-value matcher with per-token validation, name the `libretro.info_claims.self_test.tokens` control, and update the test count references to 763 and "4 of 4".

---

_Reviewed: 2026-12-10T09:10:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
