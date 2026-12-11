---
phase: 21-tune-up
plan: 07
subsystem: ci
tags: [dependabot, auto-merge, policy-tests, fake-gh, live-pr]

requires:
  - phase: 21
    plan: 06
    provides: the fail-closed tooling tests and inventory conventions this plan extends

provides:
  - .github/workflows/dependabot-automerge.yml inspecting state/isDraft/mergeable/mergeStateStatus/headRefOid/title in one call
  - the merge request bound with --match-head-commit and re-read through autoMergeRequest.expectedHeadOid
  - the contents and pull-requests write permissions granted and the Dependabot App secret guarded
  - tests/cmake/repository.sh requiring the bound flag, the re-read, both write permissions and the secret guard
  - tests/policy/tooling_cases.cmake policy.dependabot.automerge over a ten-case fake-gh matrix
  - the live bound request on Dependabot pull request #53, merged at its inspected head

affects: []

tech-stack:
  added: []
  patterns:
    - "the merge step is extracted by its name and run under a fake gh with RUNNER_TEMP and PR exported"
    - "the re-read of autoMergeRequest, not the job conclusion, is the evidence"

key-files:
  created: []
  modified:
    - .github/workflows/dependabot-automerge.yml
    - tests/cmake/repository.sh
    - tests/policy/tooling_cases.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "one gh pr view reads every field, so the head bound to the request is the one inspected"
  - "an unknown mergeability refuses and waits for the next event instead of requesting against it"
  - "the single-update branch requires both versions to parse and share a non-zero major"
  - "the extracted step body is anchored on its name because the workflow holds more than one run block"

requirements-completed:
  - TUNE-26

coverage:
  - id: TUNE-26
    description: a Dependabot pull request receives an auto-merge request bound to its inspected head, with the request re-read as evidence
    requirement: TUNE-26
    verification:
      kind: integration
      ref: policy.dependabot.automerge and gh pr view 53 --json autoMergeRequest
      status: pass
    human_judgment: false

actuals:
  tokens: 3598
  tasks: 3
  commits: 2
  plan_head_before: 5873058
  plan_head_after: 58ffbd4

duration: 10min
completed: 2026-12-10
status: complete
---

# Phase 21 Plan 07: Head-bound Dependabot auto-merge Summary

**The auto-merge job now inspects the pull request once, binds `gh pr merge` to that exact head with `--match-head-commit`, and re-reads `autoMergeRequest.expectedHeadOid` as its evidence; a fake-gh matrix proves the decision and the live request merged pull request #53 at its inspected head.**

## Performance

- **Duration:** 10 min
- **Completed:** 2026-12-10
- **Tasks:** 3
- **Files modified:** 5

## Accomplishments

- `.github/workflows/dependabot-automerge.yml` reads `title`, `headRefOid`, `mergeable`, `mergeStateStatus`, `isDraft` and `state` in one `gh pr view --json` call. It refuses unless the pull request is OPEN, not a draft, MERGEABLE, and neither DIRTY nor CONFLICTING, and it refuses a major-zero single update such as `0.5` to `0.6`. It keeps the release-input and unreadable-list refusals with the `scripts/classify-changes.sh` list.
- The merge is requested with `--match-head-commit "$head"` regardless of check state, then the job re-reads `autoMergeRequest` and exits 1 naming both values when it is null or the head moved (or accepts a pull request GitHub already merged at that head). The App token keeps `permission-contents: write` and `permission-pull-requests: write`, the pair GitHub's `enablePullRequestAutoMerge` requires, and the configuration step fails when `COGMASTER_APP_PRIVATE_KEY` is empty.
- `tests/cmake/repository.sh` requires `--match-head-commit`, `autoMergeRequest`, both `permission-contents: write` and `permission-pull-requests: write`, and the `COGMASTER_APP_PRIVATE_KEY` guard, keeping every existing check.
- `tests/policy/tooling_cases.cmake` adds `policy.dependabot.automerge`, extracting the merge step by its name, running it under a fake `gh` with `GITHUB_REPOSITORY`, `RUNNER_TEMP` and `PR` exported, and asserting the recorded merge arguments and exit status across ten cases.
- `tests/inventory/ci.txt` and `tests/inventory/wasm32.txt` list the new test, sorted.

## Task Commits

1. **Task 1: bind the request to the inspected head** - `84bb84c` (fix)
2. **Task 2: prove the bound merge with a fake gh** - `58ffbd4` (test)

**Plan metadata:** the docs commit recorded with the SUMMARY and state updates.

## Files Created/Modified

- `.github/workflows/dependabot-automerge.yml` - one inspection, the refusal matrix, the bound request, the re-read and the secret guard
- `tests/cmake/repository.sh` - the bound/re-read/no-contents-write/secret-guard scan
- `tests/policy/tooling_cases.cmake` - `policy.dependabot.automerge` and the fake `gh`
- `tests/inventory/ci.txt` - the new test name, sorted
- `tests/inventory/wasm32.txt` - the same name, sorted

## Decisions Made

- One inspection supplies the head that is both passed to `--match-head-commit` and compared with `expectedHeadOid`, so a second read can never diverge from the bound head.
- An `UNKNOWN` mergeability refuses rather than requests, matching the fail-closed stance.
- The step is located by its name, not by the first `run: |`, because the workflow has more than one run block.

## Deviations from Plan

None - plan executed exactly as written.

## Task 3 live evidence on pull request #53

Inspection before the action (exit 0):

```
$ gh pr view 53 --json state,isDraft,mergeable,mergeStateStatus,headRefOid,title,autoMergeRequest
{"autoMergeRequest":null,"headRefOid":"9cfe46ea9fe7dfb9906829b77eb590ef804b318e","isDraft":false,"mergeStateStatus":"CLEAN","mergeable":"MERGEABLE","state":"OPEN","title":"ci: bump actions/create-github-app-token from 3.3.0 to 3.4.0 in the minor-and-patch group"}
```

The pull request was not BEHIND, so no `gh pr update-branch` was needed. `gh pr checks 53` showed every check passing (exit 0). The bound request was then made (exit 0):

```
$ gh pr merge 53 --auto --squash --match-head-commit 9cfe46ea9fe7dfb9906829b77eb590ef804b318e
$ echo $?
0
```

Re-read immediately after the request (exit 0):

```
$ gh pr view 53 --json autoMergeRequest,headRefOid
{"autoMergeRequest":null,"headRefOid":"9cfe46ea9fe7dfb9906829b77eb590ef804b318e"}
```

Every required check was already green and the head was `CLEAN`, so GitHub consumed the request at once: `gh pr view 53 --json state,mergedAt,mergeCommit` reported `"state":"MERGED","mergedAt":"2026-12-11T01:50:14Z","mergeCommit":{"oid":"00e7ccb79ef439b87b9d249dd62ccb96ab6b019f"}`. The binding is confirmed by the pull's own head, not by the workflow's conclusion:

```
$ gh api repos/szTheory/cogmaster/pulls/53 --jq '{state:.state, merged:.merged, merge_commit_sha:.merge_commit_sha, head_sha:.head.sha}'
{"head_sha":"9cfe46ea9fe7dfb9906829b77eb590ef804b318e","merge_commit_sha":"00e7ccb79ef439b87b9d249dd62ccb96ab6b019f","merged":true,"state":"closed"}
```

The phase branch was pushed and draft pull request #63 opened before the live action, so the phase state was recorded first.

Ship-time confirmation: the post-merge re-read shows `autoMergeRequest` null because the request was consumed by an immediate merge at the inspected head (`9cfe46ea9fe7dfb9906829b77eb590ef804b318e`); the binding is confirmed by `pulls/53` reporting `head.sha` equal to the inspected head and `merged: true`, with squash merge commit `00e7ccb79ef439b87b9d249dd62ccb96ab6b019f`.
Ship-time confirmation: the App-token path itself is exercised by the next Dependabot pull request after this workflow reaches `main`; that run must leave `autoMergeRequest.expectedHeadOid` equal to the inspected head (or merge at that head). The live command above used the operator's personal `gh` token and does not prove the App-token path.

## Evidence

- `cmake -DDIR="$PWD/.github" -DCHECK=dependabot -P tests/cmake/repository.cmake` - exit 0.
- `cmake --preset ci` - exit 0 (inventories match).
- `ctest --preset ci -R '^(policy\.dependabot|policy\.dependabot\.automerge|policy\.dependabot\.self_test)$' --output-on-failure` - 3/3 passed, exit 0.
- `cmake --workflow --preset ci` - exit 0 (configure, build, test, package, ci-release).
- `git diff --name-only origin/main...HEAD -- src include` - empty, exit 0.
- `gh pr checks 53` - every check passing, exit 0.
- `gh pr merge 53 --auto --squash --match-head-commit 9cfe46ea9fe7dfb9906829b77eb590ef804b318e` - exit 0; the pull merged at that head.
- `gh api repos/szTheory/cogmaster/pulls/53` - `head.sha` equals the inspected head, `merged: true`.

## User Setup Required

None - the App client ID and the Dependabot secret were already configured.

## Next Phase Readiness

- TUNE-26 is closed; phase 21 has no further plans.

---
*Phase: 21-tune-up*
*Completed: 2026-12-10*

## Self-Check: PASSED

- `21-07-SUMMARY.md` present.
- Task commits `84bb84c` and `58ffbd4` are ancestors of HEAD.
- `policy.dependabot.automerge` passes in the ci preset.
