---
phase: 21-tune-up
fixed_at: 2026-12-11T02:11:29Z
review_path: ./.planning/phases/21-tune-up/21-REVIEW.md
iteration: 1
findings_in_scope: 9
fixed: 9
skipped: 0
status: all_fixed
---

# Phase 21: Code Review Fix Report

**Fixed at:** 2026-12-11T02:11:29Z
**Source review:** ./.planning/phases/21-tune-up/21-REVIEW.md
**Iteration:** 1

**Summary:**
- Findings in scope: 9 (1 Critical, 4 Warning; the four Info items were taken by explicit
  fix guidance, though `fix_scope` was `critical_warning`)
- Fixed: 9
- Skipped: 0

## Fixed Issues

### CR-01: Dependabot auto-merge drops the `contents: write` permission

**Files modified:** `.github/workflows/dependabot-automerge.yml`, `tests/cmake/repository.sh`,
`tests/policy/tooling_cases.cmake`
**Commit:** 5a9d8d8
**Applied fix:** Restored `permission-contents: write` on the App token step alongside
`permission-pull-requests: write` (Contents write is part of `enablePullRequestAutoMerge`).
Inverted the `dependabot` scan in `repository.sh` to require Contents write, require Pull requests
write, and reject any other `permission-` key. The fake-gh test now extracts the `- id: app` step
and asserts both permissions are present.

**Ship-time confirmation:** The App-token path cannot be exercised until this workflow reaches
`main` and a new Dependabot pull request opens. The next Dependabot pull request is the live proof:
its job must leave `autoMergeRequest.expectedHeadOid` non-null at the inspected head (or merge at
that head). The prior `21-07` evidence used the operator's personal token and does not prove the
App-token path.

### WR-01: A transient `UNKNOWN` mergeability silently skipped auto-merge

**Files modified:** `.github/workflows/dependabot-automerge.yml`, `tests/policy/tooling_cases.cmake`
**Commit:** e98af25
**Applied fix:** The inspection now re-reads `gh pr view` up to three times, sleeping two seconds
between attempts, and breaks as soon as mergeability is no longer `UNKNOWN`. An `UNKNOWN` that
persists through all attempts still refuses. The fake gh serves a second view so a
`retry_unknown` case proves recovery from `UNKNOWN` to `MERGEABLE`.

### WR-02: The re-read failed the job when GitHub consumed the request immediately

**Files modified:** `.github/workflows/dependabot-automerge.yml`, `tests/policy/tooling_cases.cmake`
**Commit:** 4c1367b
**Applied fix:** The re-read now also fetches `state` and `headRefOid`. It accepts a bound
`autoMergeRequest.expectedHeadOid` at the inspected head **or** a `MERGED` pull request whose head
is the inspected head, and reports which condition proved the outcome. A null request at a
different head still exits 1. A `merged_immediately` case proves the merged-at-head success.

### WR-03: The extracted automerge step ran under plain `sh`, without `-e`

**Files modified:** `tests/policy/tooling_cases.cmake`
**Commit:** cce5f95
**Applied fix:** The extracted step now runs under `bash -e`, matching the Linux default runner
shell (`bash -e {0}`), so a failing `gh`, `jq` or `grep` the test previously ignored now fails the
test as it would fail CI.

### WR-04: The maintaining guide's Dependabot paragraph no longer matched the workflow

**Files modified:** `docs/maintaining.md`
**Commit:** a9f3f48
**Applied fix:** The guide now says a single update merges only when both versions parse and share
a non-zero major, and names the open-draft, not-yet-`MERGEABLE` and conflicting refusals plus the
`--match-head-commit` head binding and `autoMergeRequest` re-read.

### IN-01: `docs/conformance.md` carried two introductions after the split

**Files modified:** `docs/conformance.md`
**Commit:** 69707f5
**Applied fix:** Replaced the stranded pre-split lead-in with a one-line lead-in to the label
table (`These labels and presets select the checks below; testing in general is in testing.md.`),
removing the duplicated scope list.

### IN-02: The testing guide's timeout-comment grammar omitted the labelled floor form

**Files modified:** `docs/testing.md`
**Commit:** 89bbc40
**Applied fix:** Documented that a network-bound or roll-up job may open with
`5-minute floor (<label>);` before the `2 x` clause, provided the timeout is at least 5 minutes and
twice the measured value.

### IN-03: The compare control discovered `sh` instead of using `COGMASTER_SH`

**Files modified:** `tests/libretro/compare_cases.cmake`, `tests/libretro/tests.cmake`
**Commit:** 9c2f67b
**Applied fix:** Removed the local `find_program(compare_sh sh REQUIRED)` and passed the
top-level `${COGMASTER_SH}` to `retroarch.compare.small_image`.

### IN-04: The extracted automerge step took `jq` from `PATH`

**Files modified:** `tests/policy/tooling_cases.cmake`
**Commit:** 5ae04df
**Applied fix:** Added `find_program(tooling_jq jq REQUIRED)` and a `jq` shim in the fake-gh
`shim` directory that execs the configured binary. Because `COGMASTER_JQ` is only defined for the
hygiene configure, the shim localizes the lookup so the ci-lane test uses the jq CMake found.

## Verification

All checks ran in the main checkout (`workflow.use_worktrees` is `false`; no worktree was created),
from the repository root. Exit statuses:

| Command | Exit |
|---|---|
| `cmake --preset ci` | 0 |
| `ctest --test-dir build/ci -R "^(docs.budgets\|policy.dependabot\|policy.quality\|retroarch.compare.small_image)"` | 0 (40/40 passed) |
| `cmake --preset hygiene` | 0 |
| `ctest --test-dir build/hygiene -R "timeout_comments\|policy.dependabot\|docs.budgets\|policy.action_pins\|policy.pins"` | 0 (15/15 passed) |
| `sh tests/cmake/repository.sh dependabot` (positive; `DIR=.github`) | 0 |
| `repository.sh dependabot` with `permission-contents: write` removed | 1 (names the missing Contents write) |
| `repository.sh dependabot` with `permission-issues: write` substituted | 1 (names the unexpected permission and the missing Pull requests write) |
| `bash -n` on the extracted merge step | 0 |

The tests are registered by the `ci` and `hygiene` presets, so `cmake --workflow --preset ci`
exercises them.

---

_Fixed: 2026-12-11T02:11:29Z_
_Fixer: Claude (gsd-code-fixer)_
_Iteration: 1_
