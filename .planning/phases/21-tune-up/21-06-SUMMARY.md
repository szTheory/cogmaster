---
phase: 21-tune-up
plan: 06
subsystem: tooling
tags: [publish, digest, compare-helper, policy-tests, inventory]

requires:
  - phase: 21
    plan: 05
    provides: the inventory and fail-closed control conventions this plan extends

provides:
  - scripts/publish.sh comparing a release asset name literally with grep -Fqx --
  - scripts/digest.sh printing one space after the run-count comma and reading a commented job key
  - digest.yml putting --limit 200 on all three gh list calls, with a repository scan that fails a line without one
  - tests/retroarch/compare.c including <stdint.h> directly and exiting 2 on a small-image --flip
  - four policy tests and one libretro control, registered in the ci inventory (policy tests also in wasm32)

affects: [21-07]

tech-stack:
  added: []
  patterns:
    - "a hostile release-asset name is proven refused by name, not only by exit status"
    - "a repository scan is itself controlled by removing --limit from a copy of the real workflow"
    - "a shell-generated BMP fixture pins both the refusal and the equal-pair path of the compare helper"

key-files:
  created:
    - tests/libretro/compare_cases.cmake
  modified:
    - scripts/publish.sh
    - scripts/digest.sh
    - .github/workflows/digest.yml
    - tests/retroarch/compare.c
    - tests/libretro/tests.cmake
    - tests/policy/tooling_cases.cmake
    - tests/cmake/repository.sh
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "publish compares with grep -Fqx -- so a regex metacharacter is literal and a leading dash is a name, not a grep option"
  - "the digest job-key regex accepts a trailing comment while the display name still wins over the key"
  - "the digest --limit scan strips comments first, so the scan reads the same line the gh list call occupies"
  - "the small-image control writes two identical 8x3 BMPs with the shell and asserts exit 2 with --flip and exit 0 without"

requirements-completed:
  - TUNE-25

coverage:
  - id: TUNE-25
    description: literal release asset names, digest spacing and list limits, and the compare helper's header and small-image control, each with a test
    requirement: TUNE-25
    verification:
      kind: unit
      ref: policy.publish.names_literal, policy.digest.duration, policy.digest.timeouts, policy.digest.limit, retroarch.compare.small_image
      status: pass
    human_judgment: false

actuals:
  tokens: 4915
  tasks: 3
  commits: 1

duration: 15min
completed: 2026-12-10
status: complete
---

# Phase 21 Plan 06: Tooling defect fixes Summary

**Release asset names now compare literally, the digest prints `3 runs, 10.8 job minutes` and reads a commented job key with `--limit 200` on every list call, and the compare helper includes its own header and refuses a small-image `--flip`, each pinned by a ci-preset test.**

## Performance

- **Duration:** 15 min (resumed after an interrupted prior run)
- **Completed:** 2026-12-10
- **Tasks:** 3
- **Files modified:** 10 (one created)

## Accomplishments

- `scripts/publish.sh` compares an asset name with `grep -Fqx -- "$n"`; a name holding `[.]` and a leading-dash name are both refused by name, and the 18 canonical names still pass and write `SHA256SUMS`.
- `scripts/digest.sh` prints one space after the run-count comma and its timeouts awk reads a job key that carries a trailing comment, while the display name still wins over the key.
- `.github/workflows/digest.yml` puts `--limit 200` on all three `gh ... list` calls; `tests/cmake/repository.sh` fails a list line whose stripped text lacks a limit.
- `tests/retroarch/compare.c` includes `<stdint.h>` before the other headers and exits 2 with a message when `--flip` is given an image `w <= 7` or `h <= 3`; the no-`--flip` path is unchanged.
- `tests/libretro/compare_cases.cmake` writes two identical 8x3 BMPs and runs the helper twice; the tests are registered and sorted in the inventories (the libretro-only compare test stays out of wasm32).

## Task Commits

The interrupted run left the full change uncommitted; it was verified and committed atomically:

1. **Tasks 1-3: literal asset names, digest spacing and limits, compare helper** - `882b369` (fix)

**Plan metadata:** the docs commit recorded with the SUMMARY and state updates.

## Files Created/Modified

- `scripts/publish.sh` - the `grep -Fqx --` literal comparison
- `scripts/digest.sh` - the comma spacing and the comment-tolerant job-key regex
- `.github/workflows/digest.yml` - `--limit 200` on all three list calls
- `tests/retroarch/compare.c` - the direct `<stdint.h>` include and the small-image guard
- `tests/libretro/compare_cases.cmake` - the 8x3 fixture and the two runs
- `tests/libretro/tests.cmake` - the compare target and the `retroarch.compare.small_image` registration
- `tests/policy/tooling_cases.cmake` - `policy.publish.names_literal`, `policy.digest.duration`, `policy.digest.timeouts`, `policy.digest.limit`
- `tests/cmake/repository.sh` - the digest list-line scan
- `tests/inventory/ci.txt` - five new names, sorted
- `tests/inventory/wasm32.txt` - the four policy names, sorted

## Decisions Made

- Kept the resumed work as written after every verify passed; only its missing commit and SUMMARY were added.
- Compared names with `-Fqx --` so a metacharacter is literal and a leading dash is never read as an option.
- The limit scan strips comments first and reads the same line as the `gh list` call.

## Deviations from Plan

None - plan executed exactly as written. The prior executor was interrupted by a provider rate limit after making the edits; the work was inspected with `git diff`, verified, and committed.

## Issues Encountered

The prior executor left the change uncommitted with no SUMMARY; resumed, re-ran every verify, and committed atomically.

## Evidence

- `cmake --preset ci` - exit 0 (inventories match).
- `ctest --preset ci -R '^policy\.(publish\.names_literal|digest\.(duration|timeouts|limit))$'` - 4/4 passed, exit 0.
- `cmake --build --preset ci --target cogmaster-test-compare` - exit 0.
- `ctest --preset ci -R '^retroarch\.compare\.small_image$'` - 1/1 passed, exit 0.
- `cmake -DDIR="$PWD/tests/retroarch" -DCHECK=e2e_budget -P tests/cmake/repository.cmake` - exit 0, `258 lines under tests/retroarch, at most 300`.
- `cmake --workflow --preset hygiene` - 85/85 passed, exit 0.
- `cmake --workflow --preset ci` - exit 0 (configure, build, test, package, ci-release).
- `git diff --name-only origin/main...HEAD -- src include` - empty, exit 0.
- Before/after, publish metacharacter name (`cogmaster-library-linux-x64[.]zip`): `origin/main` accepts it (case reports `exited 0, want 1`); HEAD refuses it by name (test exit 0).
- Before/after, leading-dash name: `origin/main` reaches grep as an option (`grep: invalid option -- g`); HEAD refuses it by name with no usage text.
- Before/after, commented job key: `origin/main` prints `false` and the jq assertion fails (exit 1); HEAD prints `true` (exit 0).

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- TUNE-25 is closed; plan 21-07 remains in phase 21.

---
*Phase: 21-tune-up*
*Completed: 2026-12-10*

## Self-Check: PASSED

- `21-06-SUMMARY.md` present.
- Task commit `882b369` is an ancestor of HEAD; this metadata commit carries the SUMMARY and state files.

