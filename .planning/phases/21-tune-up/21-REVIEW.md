---
phase: 21-tune-up
reviewed: 2026-12-10T21:20:00Z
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
  critical: 1
  warning: 4
  info: 4
  total: 9
  necessity: 0
status: issues_found
---

# Phase 21: Code Review Report

**Reviewed:** 2026-12-10T21:20:00Z
**Depth:** standard
**Files Reviewed:** 27
**Status:** issues_found

## Summary

The phase's mechanical work is largely sound. I ran the new and changed controls directly: `policy.classify.unknown`,
`policy.publish.names_literal`, `policy.digest.duration`, `policy.digest.timeouts`, `policy.digest.limit`,
`policy.dependabot.automerge`, `retroarch.compare.small_image`, the full `policy.quality.*` matrix,
`docs.budgets.hardware_over` and the three `needs.txt` merge-gate cases all pass (ci and hygiene presets). The
inventories match what the presets register and are sorted; the `quality.json` floors still hold (789 vs 764, 741 vs
717); `docs.budgets` reports 920 check lines against 9,939 `src` lines; `hygiene.timeout_comments`,
`policy.action_pins`, `policy.digest`, `claims_scoped`, `no_skip`, `lessons_unique` and `e2e_budget` pass. No `src/`
or `include/` file changed on the branch, the README Start/Pause and Select/Reset sentence matches
`libretro/libretro.c:459-463`, and the ledger split moved its text byte-for-byte with the moved anchors repointed.

The one serious defect is in the centre of the phase's own goal: the Dependabot auto-merge job dropped the App
token's `contents: write`, and the new policy check now *requires* that permission to stay absent. GitHub requires
contents write to enable auto-merge; the phase's live evidence used the operator's personal `gh` token, not the
workflow's App token, so the new configuration was never exercised. Beyond that, the new head-binding logic refuses
a transient `UNKNOWN` mergeability with no retry, and treats a request GitHub consumed immediately as a failure —
a state the phase's own SUMMARY recorded. The rest are test-fidelity and documentation-drift items.

I read the necessity reference (`~/.claude/gsd-core/references/necessity-review.md`). I found no necessity finding
that clears its evidence bar; the one dead-looking condition (`mergeStateStatus == CONFLICTING`) guards data crossing
the GitHub API trust boundary, which the rubric excludes.

## Critical Issues

### CR-01: Dependabot auto-merge drops the `contents: write` permission GitHub requires to enable auto-merge

**File:** `.github/workflows/dependabot-automerge.yml:30-35` (and `tests/cmake/repository.sh:34`)
**Issue:** The App token is now minted with `permission-pull-requests: write` only. `gh pr merge --auto` calls the
GraphQL `enablePullRequestAutoMerge` mutation, which needs **Contents: write** as well as **Pull requests: write**
(the GitHub Actions documentation's auto-merge example grants both; the mutation authorises a future merge, which
is a contents write). With only pull-requests write, the merge request fails with a permissions error as the App;
the step runs under `bash -e`, so the job goes red and no Dependabot pull request ever gets auto-merge enabled. The
new scan makes this worse: `tests/cmake/repository.sh:34` sets `contents=1` and fails the workflow when
`permission-contents: write` is present, so the correct configuration is now rejected by policy. Every successful
run of this job to date (`run 46329731407`, the only run cited in the timeout comment at
`.github/workflows/dependabot-automerge.yml:19`) used the old token with contents write, and the v2.0 decision in
`.planning/milestones/v2.0-phases/05-tune-up/05-CONTEXT.md:51` explicitly settled on "`pull-requests: write` and
`contents: write`". The 21-07 live check (`21-07-SUMMARY.md:112-145`) ran `gh pr merge 53` from the operator's
account, which has repository admin; it proves nothing about the App token. No fake-gh case inspects permissions,
so `policy.dependabot.automerge` cannot catch this.
**Fix:** Restore the permission and invert the policy assertion, then prove it with a real Dependabot run:

```yaml
      - id: app
        uses: actions/create-github-app-token@f418cff399f7aef4c2f0ad47e25ca7a6abbdd6fc # v3.4.0
        with:
          client-id: ${{ vars.COGMASTER_APP_CLIENT_ID }}
          private-key: ${{ secrets.COGMASTER_APP_PRIVATE_KEY }}
          permission-contents: write
          permission-pull-requests: write
```

In `tests/cmake/repository.sh:34`, require `permission-contents: write` (and keep failing any token that grants more
than those two). The evidence that closes the requirement must be a workflow run on a Dependabot pull request whose
`autoMergeRequest.expectedHeadOid` is non-null (or a merged pull request), produced by the App token.

## Warnings

### WR-01: A transient `UNKNOWN` mergeability silently skips auto-merge forever

**File:** `.github/workflows/dependabot-automerge.yml:56-61`
**Issue:** The inspection refuses when `mergeable != MERGEABLE`, and the comment promises the job "waits for the next
event". GitHub computes mergeability asynchronously and returns `UNKNOWN` on the `opened` event, which is exactly
when this job runs for a fresh Dependabot pull request. Dependabot does not push again, and check-run completion does
not re-trigger `pull_request`, so no next event may ever arrive: the job exits 0 and auto-merge is never enabled for
that pull request. The pre-phase job did not consult `mergeable`, so this is a regression in the feature's
availability, and the failure is invisible (green job, no merge request).
**Fix:** Poll the inspection until mergeability settles, then decide — for example, re-read `gh pr view --json
mergeable` a bounded number of times with a short sleep (the same pattern `gh pr merge` uses internally), or retry
the job once when `mergeable` is `UNKNOWN` rather than exiting 0. Keep the `--match-head-commit` binding for the
eventual request.

### WR-02: The re-read fails the job when GitHub consumes the request immediately

**File:** `.github/workflows/dependabot-automerge.yml:86-91`
**Issue:** After `gh pr merge --auto`, the re-read requires `autoMergeRequest.expectedHeadOid` to equal the inspected
head and exits 1 otherwise. When every required check is already green, GitHub merges at once and `autoMergeRequest`
reads `null`; the phase's own live evidence records exactly this (`21-07-SUMMARY.md:129-136`: `autoMergeRequest`
serialised as `null` immediately after a successful request, then `state: MERGED`). A re-run of the job on a green
pull request, or any eventual-consistency lag in the GraphQL read, therefore marks the job failed even though the
request succeeded and the merge happened. The comment says the re-read "is the evidence", but it treats a successful
outcome as a negative one.
**Fix:** Treat the reached state as success as well: accept the request when `autoMergeRequest.expectedHeadOid`
matches the head **or** the pull request now reads `MERGED`/`mergedAt != null` at that head, e.g.

```sh
merged=$(gh pr view "$PR" --repo "$GITHUB_REPOSITORY" --json state,headRefOid --jq 'select(.state == "MERGED") | .headRefOid // empty')
if [ "$expected" != "$head" ] && [ "$merged" != "$head" ]; then
```

Report which condition proved the outcome so the job log still names the evidence.

### WR-03: The extracted automerge step is run under plain `sh`, without the runner's `-e`

**File:** `tests/policy/tooling_cases.cmake:522`
**Issue:** The test extracts the merge step body and runs it with `sh "$work/step.sh"`. GitHub runs a `run:` block
with `bash -e` (and `--noprofile --norc -eo pipefail` when `shell: bash` is named; this workflow has no `defaults`,
so the Linux default is `bash -e {0}`). Without `-e`, a failing `gh`, `jq` or `grep` in the step is ignored by the
test, so the test can pass a step that fails in production. This is the same class of gap that let CR-01 through:
the fake harness proves the decision branches but not the shell's failure semantics.
**Fix:** Run the extracted script with the runner's shell, e.g. `bash -e "$work/step.sh"` (or `sh -e` if bash is
undesirable on Windows legs), keeping the fake `gh` first on `PATH`. If fidelity to `pipefail` matters, invoke
`bash --noprofile --norc -eo pipefail "$work/step.sh"` and add `shell: bash` to the workflow so the two match.

### WR-04: The maintaining guide's Dependabot paragraph no longer matches the workflow

**File:** `docs/maintaining.md:142-146`
**Issue:** The paragraph says the job enables auto-merge "for a single update whose old and new versions share a
major". The workflow now refuses any update whose major is 0 (`0.5` to `0.6` shares a major but must not merge), so
the sentence states the opposite of the code for every pre-1.0 action. It also omits the new refusals (open draft,
non-`MERGEABLE`, `DIRTY`/`CONFLICTING`, and the head binding), which are the behaviour a maintainer needs when a
Dependabot pull request does not merge.
**Fix:** Say "share a non-zero major", and add one sentence naming the refusal conditions and
`--match-head-commit`: "It refuses an open draft, a pull request that is not yet `MERGEABLE`, and a conflicting
one, and the request is bound to the inspected head; the re-read of `autoMergeRequest` is the evidence." Keep the
`policy.dependabot` sentence, whose list of scans is now incomplete but not wrong.

## Info

### IN-01: `docs/conformance.md` carries two introductions after the split

**File:** `docs/conformance.md:15-17`
**Issue:** The split added a new scope sentence at line 3 ("This page covers conformance against public test data:
the Z80 vectors, the assembled fixtures ... and fuzzing; the compatibility ledger ... is in ledger.md"). The
pre-split lead-in at lines 15-17 ("How the core is checked against public test data ... This page covers the Z80
vectors, the assembled fixtures and their mailbox, and fuzzing; testing in general is in testing.md.") survived,
now stranded after the save-continuation paragraph. It repeats the scope list and reads as a second introduction
before the label table. The moved ledger text itself is byte-identical to the old block, so this is leftover prose,
not lost content.
**Fix:** Drop the duplicate scope list from lines 15-17 and keep a one-line lead-in to the table (for example,
"These labels and presets select the checks below."), or move the line to directly precede the table and remove the
repeated list.

### IN-02: The testing guide's timeout-comment grammar omits the labelled floor form

**File:** `docs/testing.md:330-336`
**Issue:** The sentence says each comment must read `2 x S s, slowest of N runs, run <id>` with the timeout at least
twice S, "or `5-minute floor; no runs yet` at 5 minutes or more". After this phase most floor comments read
`5-minute floor (API); 2 x 27 s, ...` or `5-minute floor (download); 2 x 83 s, ...`, which the checker accepts
through the `2 x` branch but the doc never describes. A maintainer following the doc would write the wrong form.
**Fix:** Add the labelled variant: "a network-bound or roll-up job may open with `5-minute floor (<label>);` before
the `2 x` clause, provided the timeout is at least 5 minutes and twice the measured value."

### IN-03: The new compare control discovers `sh` instead of using the project's configured shell

**File:** `tests/libretro/compare_cases.cmake:6`
**Issue:** `find_program(compare_sh sh REQUIRED)` searches again for an interpreter the top-level build already
resolves (`COGMASTER_SH`, used by every other shell-driven test). On a host where CMake finds the configured shell
under a different name or location, this is a second, divergent lookup that can fail configuration (it is
`REQUIRED`) or pick a different shell.
**Fix:** Drop the local `find_program` and pass `${COGMASTER_SH}` where `${compare_sh}` is used in
`tests/libretro/tests.cmake:154`.

### IN-04: The extracted automerge step takes `jq` from `PATH`, unlike the configured `jq`

**File:** `tests/policy/tooling_cases.cmake:480-522` (the extracted step body)
**Issue:** `CMakeLists.txt:198` resolves `COGMASTER_JQ` (`find_program(... jq REQUIRED)`), and the CI-required control
passes it explicitly because a bare `jq` is not guaranteed to be the one CMake found. The new test instead runs the
real step body, which calls bare `jq`, under six build legs including the Windows ones. If the configured jq is not
on the shell's `PATH`, the test fails for a reason unrelated to the workflow.
**Fix:** Make the extracted step use the configured binary, for example by exporting a `jq` shim in the shim
directory that execs `${COGMASTER_JQ}` (alongside the fake `gh`), or prepend the directory containing
`${COGMASTER_JQ}` to `PATH` in `run_case`.

---

_Reviewed: 2026-12-10T21:20:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
