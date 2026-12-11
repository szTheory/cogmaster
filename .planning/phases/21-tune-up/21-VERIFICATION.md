---
phase: 21-tune-up
verified: 2026-12-11T02:30:24Z
status: passed
score: 28/28 must-haves verified
covered_files: [".github/workflows/ci.yml", ".github/workflows/dependabot-automerge.yml", ".github/workflows/digest.yml", ".github/workflows/nightly.yml", ".github/workflows/release.yml", ".planning/PRODUCT-ROADMAP.md", ".planning/STATE.md", ".planning/phases/21-tune-up/21-01-PLAN.md", ".planning/phases/21-tune-up/21-01-SUMMARY.md", ".planning/phases/21-tune-up/21-02-PLAN.md", ".planning/phases/21-tune-up/21-02-SUMMARY.md", ".planning/phases/21-tune-up/21-03-PLAN.md", ".planning/phases/21-tune-up/21-03-SUMMARY.md", ".planning/phases/21-tune-up/21-04-PLAN.md", ".planning/phases/21-tune-up/21-04-SUMMARY.md", ".planning/phases/21-tune-up/21-05-PLAN.md", ".planning/phases/21-tune-up/21-05-SUMMARY.md", ".planning/phases/21-tune-up/21-06-PLAN.md", ".planning/phases/21-tune-up/21-06-SUMMARY.md", ".planning/phases/21-tune-up/21-07-PLAN.md", ".planning/phases/21-tune-up/21-07-SUMMARY.md", "README.md", "docs/conformance.md", "docs/ledger.md", "docs/maintaining.md", "docs/testing.md", "scripts/classify-changes.sh", "scripts/digest.sh", "scripts/publish.sh", "tests/cmake/budgets.cmake", "tests/cmake/quality.cmake", "tests/cmake/repository.sh", "tests/hygiene/fixtures/needs.txt", "tests/hygiene/tests.cmake", "tests/inventory/ci.txt", "tests/inventory/hygiene.txt", "tests/inventory/wasm32.txt", "tests/libretro/compare_cases.cmake", "tests/libretro/tests.cmake", "tests/policy/budget_cases.cmake", "tests/policy/tests.cmake", "tests/policy/tooling_cases.cmake", "tests/retroarch/compare.c"]
covered_digest: "v4:sha256:a5ae0a7e98f5024c823838bb563aac981aba1602d88cb395efd8a93fb26b0cc4"
behavior_unverified: 0
overrides_applied: 0
---

# Phase 21: Tune-up Verification Report

**Phase Goal:** A patch release that clears the carried tooling and docs debt: every CI timeout re-derived from a fresh 40-run read, the docs budget covering every guide with `docs/conformance.md` split, the release-input classifier and the quality gate failing closed, the remaining tooling defects fixed with a test each, a Dependabot pull request auto-merged only against its inspected head, and the measured CI critical path and shipped milestone state written down. No `src/` change, so the state-format-18 freeze is untouched.
**Verified:** 2026-12-11T02:30:24Z
**Status:** passed
**Re-verification:** No — initial verification

## Goal Achievement

### Observable Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | Every `timeout-minutes` comment in the five workflows reads `2 x N s, slowest of M runs, run <id>` (or the floor form plus that clause) | ✓ VERIFIED | `cmake -DDIR=.github/workflows -DCHECK=timeouts -P tests/cmake/repository.cmake` exit 0; `hygiene.timeout_comments` and its self test pass in the hygiene lane |
| 2 | No timeout integer is below its `origin/main` value; raises occur only where twice the fresh slowest exceeds the committed integer | ✓ VERIFIED | Base→head extraction: only ci build 12→19, asan 9→10, be32 21→22, nightly fuzz 5→6, release publish 13→14; no pair lowers |
| 3 | The fresh read is reproducible from the recorded table and run ids | ✓ VERIFIED | Re-ran `sh scripts/ci-durations.sh ci.yml 40` and `digest.yml 40` (exit 0); every job, count, slowest seconds and run id matches `21-01-SUMMARY.md` and the committed comments |
| 4 | `release.yml`'s `release-ci` stays a `uses:` reusable-workflow call with no job timeout | ✓ VERIFIED | `release.yml:75-83` has `uses: ./.github/workflows/ci.yml` and no `timeout-minutes`; the 3 timeout lines are `release-please`, `publish`, `install-line-latest` |
| 5 | The fresh read is recorded as a command, exit status and per-job table, not a committed log | ✓ VERIFIED | `21-01-SUMMARY.md` holds the command, exit 0, five workflow tables and the 24-comment re-cite list; no log file committed |
| 6 | `docs/conformance.md` is split by moving: `docs/ledger.md` holds the compatibility/whole-list-ledger process; conformance keeps test-data content | ✓ VERIFIED | `docs/ledger.md` exists (11,691 B) with `## Whole-list ledger`; conformance (26,702 B) keeps Z80 vectors, fixtures, Pause NMI, save continuation, frontend play, fuzzing; the whole-list heading appears exactly once across both |
| 7 | Every guide, `docs/hardware/*.md` included, is strictly under the 38,912-byte cap with headroom | ✓ VERIFIED | `cmake -DROOT=$PWD -P tests/cmake/budgets.cmake` exit 0; largest guide `docs/runner.md` 37,491 B; hardware guides 2,816 B and 19,959 B; `quality.json` and `docs.max_bytes` byte-identical to `origin/main` |
| 8 | The budget globs `docs/hardware/*.md` and a negative control fails an over-cap hardware guide by name in ci, hygiene and wasm32 | ✓ VERIFIED | `tests/cmake/budgets.cmake` has the second glob; `docs.budgets.hardware_over` (with `budgets: docs/hardware/a\.md`) passes and is listed in all three inventories |
| 9 | Every moved anchor is repointed; `states.md` drift fixed; the staying conformance links and `saves.md` link unresolved | ✓ VERIFIED | No `conformance.md#whole-list-ledger` in `docs`/`README.md`; maintaining has 2 `ledger.md#whole-list-ledger`; `docs/testing.md` names `states.md` and links diagnose to `ledger.md`; `docs/saves.md:101` still points at `conformance.md` where the save-continuation paragraph lives |
| 10 | The classifier turns the exact sentinel `(listing failed)` into `heavy=true`, `release_inputs=unknown`, and `unknown` outranks both booleans | ✓ VERIFIED | `policy.classify.unknown` (5 cases) and `ci.classify` (sentinel case expects `unknown`) pass; code sets `release=unknown` after the loop when `listing_failed` |
| 11 | The rehearsal runs on `release_inputs != 'false'`; `ci-required` allows a skipped rehearsal/cleanup only on `release_inputs == "false"` or the stated exceptions | ✓ VERIFIED | `ci.yml:725` and the jq predicate at `ci.yml:854-860`; `policy.ci_required` and its self/actor tests pass |
| 12 | The merge-gate fixture gains unknown-plus-skipped (fail), unknown-plus-run (pass) and empty-plus-skipped (fail), keeping the false/nested-call/Dependabot controls | ✓ VERIFIED | `tests/hygiene/fixtures/needs.txt:23-25` holds the three cases beside the existing ones; `policy.ci_required` passes |
| 13 | Zero paths and a missing/non-integer count keep forcing `heavy=true, release_inputs=true` | ✓ VERIFIED | `ci.classify` cases for empty, blank, count 3001, blank count and `x` all expect `true/true`; pass |
| 14 | Every ceiling and floor `string(JSON GET)` is validated as `^[0-9]+$` in both the measured loop and the base-file ratchet loop | ✓ VERIFIED | `tests/cmake/quality.cmake` validates both GETs in the measured loop and both base and head values in the base loop with the stated message |
| 15 | A null, empty, `abc`, `1.5`, `true`, `[]` or `{}` ceiling or floor fails the gate; valid integers pass; old controls unchanged | ✓ VERIFIED | All 14 bad-value controls plus `valid_ceiling`/`valid_floor`, `base_null`, and the existing ceiling/floor/missing/malformed/ratchet controls pass (43/43 policy+libretro subset) |
| 16 | Release asset names compare with `grep -Fqx --`, so a metacharacter name and a leading-dash name are refused by name | ✓ VERIFIED | `scripts/publish.sh:45`; `policy.publish.names_literal` passes |
| 17 | The digest prints `3 runs, 10.8 job minutes` and `1 run, 13 job minutes`, and reads a job key with a trailing comment | ✓ VERIFIED | `scripts/digest.sh` `), \(` spacing and `^  [A-Za-z0-9_-]+:[ \t]*(#.*)?$` key regex; `policy.digest.duration` and `policy.digest.timeouts` pass |
| 18 | `--limit 200` is on all three `gh ... list` calls and the repository scan fails a list line without a limit | ✓ VERIFIED | `digest.yml:73,74,99`; `policy.digest.limit` and the existing digest scans pass |
| 19 | `compare.c` includes `<stdint.h>` directly and a small-image `--flip` exits 2 by name while the same pair without `--flip` is equal | ✓ VERIFIED | `tests/retroarch/compare.c:1,69-73`; rebuilt target; `retroarch.compare.small_image` passes (exit 2 with message, exit 0 with `8x3, every pixel equal`) |
| 20 | The auto-merge job inspects `title`, `headRefOid`, `mergeable`, `mergeStateStatus`, `isDraft`, `state` and refuses unless OPEN, not draft, MERGEABLE, not DIRTY/CONFLICTING | ✓ VERIFIED | `dependabot-automerge.yml:49-70`; `policy.dependabot.automerge` refuses the draft, unmergeable, DIRTY and CONFLICTING cases |
| 21 | It requests `gh pr merge --auto --squash --match-head-commit <inspected head>`, then re-reads `autoMergeRequest`/state and fails on a null request at a different head | ✓ VERIFIED | `dependabot-automerge.yml:92-116`; the re-read accepts `expectedHeadOid == head` or an immediate MERGED at that head (the WR-02 review fix), and `moved_head`/`null` cases exit 1 |
| 22 | A single update merges only for a non-zero shared major; a release-input diff and an empty/unreadable list refuse; group and `1.2→1.3` merge | ✓ VERIFIED | `dependabot-automerge.yml:71-90`; the fake-gh matrix proves the group merge, `1.2→1.3`, and refusal of `0.5→0.6` and release-input diffs |
| 23 | The App token grants exactly contents and pull-requests write, and an empty Dependabot secret fails the configuration step | ✓ VERIFIED | `dependabot-automerge.yml:27-42`; the CR-01 contents-write regression is restored, the policy test extracts the `- id: app` step and asserts both permissions, and `repository.sh dependabot` exit 0 |
| 24 | PR #53 was inspected and given a bound auto-merge request with the evidence being a command, exit status and the pull's merged head, not the job conclusion | ✓ VERIFIED | `gh pr merge 53 --auto --squash --match-head-commit 9cfe46e` exit 0; `gh api .../pulls/53` returns `head_sha 9cfe46ea…`, `merged: true`; the request was consumed by an immediate merge so `autoMergeRequest` is null, recorded as the plan's `Ship-time confirmation` branch |
| 25 | No privileged trigger and no checkout in the auto-merge workflow | ✓ VERIFIED | `on: pull_request`; no `pull_request_target`, `workflow_run` or `actions/checkout`; `repository.sh dependabot` scan exit 0 |
| 26 | `docs/maintaining.md` names the measured critical path as the longest `needs:` chain, both chains with seconds, the longest single job, and the producing command | ✓ VERIFIED | `docs/maintaining.md:171-185`: normal PR 751 s, release input 985 s, be32 632 s, run 48511202080, `sh scripts/ci-durations.sh <workflow file> 40`, and the `release-ci` reusable-call note |
| 27 | README states Master System Start=Pause and Select=Reset, and Game Gear Start=Start, matching the core | ✓ VERIFIED | `README.md:52-53`; `libretro/libretro.c:465-470` sets `in.pause`/`in.reset` only in the non-GG branch; descriptor labels `Pause / Start` and `Console Reset` |
| 28 | STATE names the real done todo path, PRODUCT-ROADMAP drops the cleared SEED-007 leftovers and keeps the still-open items, SEED-021 is recorded once, and `src/`/`include/` are untouched | ✓ VERIFIED | `STATE.md:391` names `.planning/todos/done/…` with a done status; `PRODUCT-ROADMAP.md:44` keeps WR-02 (check-title), WR-05, IN-03, IN-05 and drops the cleared ones; one SEED-021 file; `git diff --name-only origin/main...HEAD -- src include` empty |

**Score:** 28/28 truths verified (0 present, behavior-unverified)

### Deferred Items

None. The App-token auto-merge path is recorded as a ship-time confirmation (see Gaps Summary), not a deferred gap.

### Required Artifacts

| Artifact | Expected | Status | Details |
|----------|----------|--------|---------|
| `.github/workflows/ci.yml` | re-cited times, raised build/asan/be32, `!= 'false'` rehearsal, `== "false"` gate | ✓ VERIFIED | 14 timeout lines; lines 725, 854-860 |
| `.github/workflows/nightly.yml` | re-cited, fuzz raised off the floor | ✓ VERIFIED | 5 timeout lines; fuzz 6 min, 152 s |
| `.github/workflows/digest.yml` | re-cited timeout; `--limit 200` on three lists | ✓ VERIFIED | line 27; lines 73, 74, 99 |
| `.github/workflows/release.yml` | re-cited; publish raised; `release-ci` without a timeout | ✓ VERIFIED | 3 timeout lines; `release-ci` uses-call only |
| `.github/workflows/dependabot-automerge.yml` | inspection, bound request, re-read, two write permissions, secret guard | ✓ VERIFIED | whole step present; contents+pull-requests write at 39-40 |
| `scripts/classify-changes.sh` | sentinel → `unknown` | ✓ VERIFIED | `listing_failed` flag and precedence |
| `scripts/publish.sh` | `grep -Fqx --` | ✓ VERIFIED | line 45 |
| `scripts/digest.sh` | comma spacing; comment-tolerant key | ✓ VERIFIED | timeouts awk line 26; jq line 60 |
| `tests/retroarch/compare.c` | `<stdint.h>`; small-image guard | ✓ VERIFIED | lines 1, 69-73 |
| `tests/cmake/quality.cmake` | integer validation in both loops | ✓ VERIFIED | measured and base loops |
| `tests/cmake/budgets.cmake` | `docs/hardware/*.md` glob | ✓ VERIFIED | second glob appended to `checks` |
| `tests/cmake/repository.sh` | digest limit scan; dependabot bound/re-read/permission/secret checks | ✓ VERIFIED | lines 27-37, 43 |
| `tests/policy/tooling_cases.cmake` | `policy.classify.unknown`, `publish.names_literal`, `digest.*`, `dependabot.automerge` | ✓ VERIFIED | all registered and passing |
| `tests/policy/tests.cmake` | quality value matrix, base-null, valid controls | ✓ VERIFIED | 14 bad + 2 valid + `base_null` |
| `tests/policy/budget_cases.cmake` | `hardware_over` | ✓ VERIFIED | line 51, same fixture loop |
| `tests/libretro/compare_cases.cmake` | 8x3 BMP pair, two runs | ✓ VERIFIED | present; test passes |
| `tests/hygiene/fixtures/needs.txt` | 3 new cases | ✓ VERIFIED | lines 23-25 |
| `tests/inventory/{ci,hygiene,wasm32}.txt` | names registered, sorted | ✓ VERIFIED | all present; configure matches |
| `docs/ledger.md` | new moved guide | ✓ VERIFIED | 11,691 B, whole-list ledger section |
| `docs/conformance.md` | test-data guide | ✓ VERIFIED | 26,702 B |
| `docs/maintaining.md` | critical path + repointed links | ✓ VERIFIED | 171-185 and ledger links |
| `docs/testing.md` | three `release_inputs` values, hardware budget, states.md, diagnose link | ✓ VERIFIED | lines 18, 306, 324, 380, 386 |
| `README.md` | Start/Pause + Select/Reset sentence | ✓ VERIFIED | lines 52-53; 5,245 B |
| `.planning/STATE.md` | done todo path, Phase 21 rows | ✓ VERIFIED | line 391 |
| `.planning/PRODUCT-ROADMAP.md` | reconciled v2.1 debt line | ✓ VERIFIED | line 44 |

### Key Link Verification

| From | To | Via | Status | Details |
|------|----|-----|--------|---------|
| each timeout comment | the measured run | `scripts/ci-durations.sh` output | ✓ WIRED | re-run reproduces seconds, N and run id for ci.yml and digest.yml |
| `ci.yml` changes step | `scripts/classify-changes.sh` | `echo '(listing failed)'` piped in | ✓ WIRED | sentinel text byte-identical; test passes |
| `ci-required` jq | `needs.changes.outputs.release_inputs` | `--arg release_inputs` | ✓ WIRED | five `--arg` names intact; `policy.ci_required` passes |
| `dependabot-automerge.yml` | `scripts/classify-changes.sh` release list | `grep -Eqx` pattern | ✓ WIRED | same paths as the classifier |
| inspected `headRefOid` | `--match-head-commit` and `expectedHeadOid` | same `ref.json` read | ✓ WIRED | one inspection; fake-gh cases assert the exact head |
| `docs/maintaining.md` anchors | `docs/ledger.md#whole-list-ledger` | markdown link | ✓ WIRED | heading exists; no stale anchor |
| `docs/saves.md:101` | `docs/conformance.md` save continuation | markdown link | ✓ WIRED | paragraph still in conformance |
| `tests/cmake/budgets.cmake` | `quality.json` `docs.max_bytes` | `string(JSON GET)` | ✓ WIRED | reads the live cap; unchanged 38,912 |

### Data-Flow Trace (Level 4)

Not applicable: no rendered dynamic data. The doc/tooling values are read from live files (`quality.json`, the workflow files, the built compare target) rather than a static literal, which this verification exercised by re-running each gate and test.

### Behavioral Spot-Checks

| Behavior | Command | Result | Status |
|----------|---------|--------|--------|
| Timeout comments are valid and twice the measured run | `cmake -DDIR=$PWD/.github/workflows -DCHECK=timeouts -P tests/cmake/repository.cmake` | exit 0 | ✓ PASS |
| Fresh read reproduces the ci table | `sh scripts/ci-durations.sh ci.yml 40` | 13 jobs match the SUMMARY table and comments | ✓ PASS |
| Fresh read reproduces the digest row | `sh scripts/ci-durations.sh digest.yml 40` | `digest 4 55 42769805382` | ✓ PASS |
| Dependabot scan enforces the bound/re-read/permission/secret rules | `cmake -DDIR=$PWD/.github -DCHECK=dependabot -P tests/cmake/repository.cmake` | exit 0 | ✓ PASS |
| Docs budget and hardware glob | `cmake -DROOT=$PWD -P tests/cmake/budgets.cmake` | exit 0, `923 check lines / 9939 src lines` | ✓ PASS |
| Phase ci-preset tests | `ctest --test-dir build/ci -R '^(policy\.(classify\.unknown|publish\.names_literal|digest\.(duration|timeouts|limit)|dependabot\.automerge|quality)|docs\.budgets|retroarch\.compare\.small_image)'` | 43/43 passed | ✓ PASS |
| Hygiene-lane merge-gate and timeout tests | `ctest --test-dir build/hygiene -R '^(hygiene\.timeout_comments|policy\.ci_required|ci\.classify|docs\.budgets)'` | 15/15 passed | ✓ PASS |
| e2e review-source budget | `cmake -DDIR=$PWD/tests/retroarch -DCHECK=e2e_budget -P ...` | exit 0, 258 lines ≤ 300 | ✓ PASS |
| Live PR #53 merged at the inspected head | `gh api repos/szTheory/cogmaster/pulls/53` | `head_sha 9cfe46ea…`, `merged: true`, merge commit `00e7ccb…` | ✓ PASS |

### Probe Execution

Not applicable: the phase declares no probes and adds no `scripts/*/tests/probe-*.sh`.

### Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
|-------------|-------------|-------------|--------|----------|
| TUNE-21 | 21-01 | Every CI timeout twice its slowest live run from a fresh 40-run read, run ID beside it, nothing lowered | ✓ SATISFIED | Truths 1-5; timeout gate and raise-only comparison exit 0; re-read reproduces the table |
| TUNE-22 | 21-05 | Docs budget covers every guide incl. hardware; conformance split under one cap with headroom | ✓ SATISFIED | Truths 6-9; budget gate exit 0; `docs.budgets.hardware_over` |
| TUNE-23 | 21-03 | An unreadable listing classifies `unknown` so a release change cannot merge unrehearsed | ✓ SATISFIED | Truths 10-13; `policy.classify.unknown`, `policy.ci_required`, `ci.classify` |
| TUNE-24 | 21-04 | A null, empty or non-integer ceiling or floor fails the gate | ✓ SATISFIED | Truths 14-15; 27/27 quality controls |
| TUNE-25 | 21-06 | Remaining tooling defects fixed, each with a test | ✓ SATISFIED | Truths 16-19; five ci-preset controls |
| TUNE-26 | 21-07 | A green, mergeable Dependabot PR gets a bound auto-merge request; status is not the request | ✓ SATISFIED | Truths 20-25; fake-gh matrix plus live PR #53 merge at its inspected head |
| TUNE-27 | 21-02 | Maintaining guide names the measured critical path; planning docs name the shipped state without stale lines | ✓ SATISFIED | Truths 26-28 |

No orphaned requirements: REQUIREMENTS.md maps TUNE-21…27 to Phase 21 and each is claimed by exactly one plan.

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
|------|------|---------|----------|--------|
| — | — | None in the phase's changed files (no TBD/FIXME/XXX, no placeholder/empty implementations) | — | — |

Note: stale `conformance.md#whole-list-ledger` strings remain only in archived milestone review files and in this phase's own PLAN/SUMMARY prose. They are historical records, not user-facing or live links; the live `docs/` and `README.md` are clean.

### Human Verification Required

None. The one owner-facing step (save a state, play on, load it back) is a recorded release-time hand-off explicitly outside verification by rule 6, and the App-token auto-merge path is a ship-time confirmation, not a UAT item.

### Gaps Summary

No gaps. Every ROADMAP success criterion is observable in the codebase: the timeout gate and the reproduced 40-run table show the timeouts; the budget gate and split guides show the docs budget; the classifier/quality negative controls show fail-closed behaviour; the five ci-preset controls prove each tooling fix; the fake-gh matrix and the live PR #53 merge at its inspected head prove the bound auto-merge; and the maintaining guide, README, STATE and PRODUCT-ROADMAP carry the written critical path and shipped state. `git diff --name-only origin/main...HEAD -- src include` is empty, so the state-format-18 freeze is untouched.

Two honest notes, neither a gap:

1. For jobs whose committed integer already exceeds twice the fresh slowest (perf 6 vs 4 minutes, nightly bench 13 vs 11), the integer is held rather than lowered, per the plan's raise-only rule and its explicit prohibition on lowering. The comment still names the fresh slowest, and the gate requires the integer to be at least twice it.
2. The live PR #53 request was made with the operator's `gh` token and was consumed by an immediate merge; the summary records the App-token path as a ship-time confirmation on the next Dependabot pull request. The requirement's letter — a green, mergeable Dependabot PR received a request bound to its inspected head, with the merged head as evidence — is met, and the workflow path is proven by the fake-gh matrix.

---

_Verified: 2026-12-11T02:30:24Z_
_Verifier: Claude (gsd-verifier)_
