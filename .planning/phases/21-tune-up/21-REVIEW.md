---
phase: 21-tune-up
reviewed: 2026-12-10T22:05:00Z
depth: standard
files_reviewed: 27
files_reviewed_list:
  - .github/workflows/ci.yml
  - .github/workflows/dependabot-automerge.yml
  - .github/workflows/digest.yml
  - .github/workflows/nightly.yml
  - .github/workflows/release.yml
  - scripts/classify-changes.sh
  - scripts/digest.sh
  - scripts/publish.sh
  - tests/cmake/budgets.cmake
  - tests/cmake/quality.cmake
  - tests/cmake/repository.sh
  - tests/hygiene/fixtures/needs.txt
  - tests/hygiene/tests.cmake
  - tests/inventory/ci.txt
  - tests/inventory/hygiene.txt
  - tests/inventory/wasm32.txt
  - tests/libretro/compare_cases.cmake
  - tests/libretro/tests.cmake
  - tests/policy/budget_cases.cmake
  - tests/policy/tests.cmake
  - tests/policy/tooling_cases.cmake
  - tests/retroarch/compare.c
  - README.md
  - docs/conformance.md
  - docs/ledger.md
  - docs/maintaining.md
  - docs/testing.md
findings:
  critical: 0
  warning: 0
  info: 1
  total: 1
  necessity: 0
status: issues_found
---

# Phase 21: Code Review Report (re-review after fix pass)

**Reviewed:** 2026-12-10T22:05:00Z
**Depth:** standard
**Files Reviewed:** 27
**Status:** issues_found (all 9 prior findings resolved; one new trivial Info item)

## Summary

This is the re-review of the fix pass in `5a9d8d8..5ae04df`. I re-read the same 27 files at standard
depth, verified every prior finding against the current source, and ran the changed controls directly rather
than trusting the fix descriptions.

**Verification actually executed** (not read-only inference):

- I extracted the merge step from the live `.github/workflows/dependabot-automerge.yml` with the test's own
  `awk`, reconstructed the fake `gh` and `run_case` harness, and ran the full case set under `bash -e`
  against the real workflow. All cases pass, including the newly added `retry_unknown` and
  `merged_immediately`; wall time ~6.5 s (two 2 s sleeps in the bounded UNKNOWN retries), well inside the
  60 s floor.
- `DIR=.github sh tests/cmake/repository.sh dependabot` exits 0; the two negative mutations (drop
  `permission-contents: write`; change it to `read`) both exit 1 with the intended messages, so the
  permission gate is live and not inverted.
- `DIR=.github sh tests/cmake/repository.sh action_pins` and `... timeouts` exit 0 on the changed workflow.

**Prior finding resolution:**

| Prior | Verdict | Evidence |
|---|---|---|
| CR-01 contents write | Resolved | `permission-contents: write` restored (`dependabot-automerge.yml:37`); `repository.sh:30-31,37` now requires contents and pull-requests write and rejects any other `permission-` line; both negative mutations fail as intended. |
| WR-01 UNKNOWN retry | Resolved | Bounded re-read loop (`dependabot-automerge.yml:52-67`), breaks on non-UNKNOWN or after 3 attempts; `retry_unknown` case passes (UNKNOWN then MERGEABLE merges; persistent UNKNOWN still refuses exit 0). |
| WR-02 immediate MERGED | Resolved | Re-read accepts `expectedHeadOid == head` **or** `state == MERGED` at the same head (`:107-114`); `merged_immediately` case passes, `moved_head` still exits 1. |
| WR-03 step shell | Resolved | `bash -e "$work/step.sh"` (`tooling_cases.cmake:555`), matching the workflow's default `bash -e {0}` (it has no `defaults:` block). Full case set passes under it. |
| WR-04 docs wording | Resolved | `docs/maintaining.md:143-145` now says "non-zero major" and names the draft / not-yet-MERGEABLE / conflicting refusals plus `--match-head-commit`. |
| IN-01 duplicate intro | Resolved | `docs/conformance.md:15` is now a single lead-in; the stranded scope list is gone. |
| IN-02 floor grammar | Resolved | `docs/testing.md:332-334` documents `5-minute floor (<label>);` before the `2 x` clause. |
| IN-03 shell lookup | Resolved | `find_program(compare_sh …)` removed; `${COGMASTER_SH}` used at `tests/libretro/tests.cmake:154`. `COGMASTER_SH` is defined by `cmake/WlaDx.cmake:34`, which is included before the libretro block in every preset that builds the core (`tests/tests.cmake:57-63`). |
| IN-04 jq lookup | Resolved | The extracted step's `jq` resolves through a shim execing the CMake-found binary (`tooling_cases.cmake:600-607`), placed beside the fake `gh` first on `PATH`. |

The only new item is a harmless duplicate `find_program` call introduced by the IN-04 fix (IN-01 below).
No behavioral regression was found; no security issue remains in the diff.

I read `~/.claude/gsd-core/references/necessity-review.md`. No necessity finding clears its evidence bar: the
permission and mergeability guards defend data crossing the GitHub API trust boundary.

## Info

### IN-01: Duplicate `find_program(tooling_jq jq REQUIRED)` after the IN-04 fix

**File:** `tests/policy/tooling_cases.cmake:8` (duplicating the pre-existing `:409`)
**Issue:** The IN-04 fix added `find_program(tooling_jq jq REQUIRED)` at the top of the file, but the same
variable is already resolved at `tooling_cases.cmake:409` (pre-existing, used by `policy.digest.timeouts`).
Both are top-level in the same file and line 409 runs before the shim's `set(TOOLING_JQ ${tooling_jq})` at
line 604, so line 8 is dead weight: CMake short-circuits the second lookup because the cache variable is
already set. No behavioral effect, but it is a newly introduced duplicate of an existing resolution.
**Fix:** Delete the added line 8 and keep the existing `:409`, or move the single
`find_program(tooling_jq jq REQUIRED)` to the top and remove line 409 — one lookup, one place.

---

_Reviewed: 2026-12-10T22:05:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
