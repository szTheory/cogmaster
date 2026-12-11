# Phase 21: Tune-up - Context

**Gathered:** 2026-12-10
**Status:** Ready for planning

<domain>
## Phase Boundary

A patch release that clears the carried tooling and docs debt so the API-adding phases start from correct gates. It
touches CI workflow timeouts and comments, the docs budget and `docs/conformance.md`, the release-input classifier,
the `quality.json` gate, four tooling defects, the Dependabot auto-merge workflow, the maintaining guide's CI-speed
section, the planning docs' milestone state, and the README's Start/Pause sentence. It leaves `src/` and `include/`
untouched, so the state-format-18 freeze and every shipped frame and audio pin stay as they are. Release type `fix`.

</domain>

<decisions>
## Implementation Decisions

### CI timeouts and the measured critical path (TUNE-21, TUNE-27 CI half)
- Read every workflow with `sh scripts/ci-durations.sh <workflow-file> 40` (ci, nightly, digest, release, dependabot-automerge); successful jobs only; record the honest N when a conditional job has fewer than 40 runs. — **Reversibility:** reversible — comments and timeout values are local edits.
- Raise only the timeouts whose fresh 2x exceeds the current value; never lower one. From the 2026-12-10 read: ci build 12 to 19, asan 9 to 10, be32 21 to 22, nightly fuzz 5 to 6, release publish 13 to 14. The executor re-runs the read and uses the fresh numbers, recording the run ID beside each line. — **Reversibility:** reversible — a later read can revise the comment.
- Keep the current value where the fresh 2x is lower (ci rehearsal 14, ci perf 6, nightly bench 13, every floor), but re-cite the comment to the fresh N, seconds and run ID. — **Reversibility:** reversible — comment text only.
- Re-cite dependabot-automerge's stale `5-minute floor; no runs yet` to its one successful run (46329731407, 6 s). — **Reversibility:** reversible — comment text only.
- `release.yml`'s `release-ci` job is a `uses:` reusable-workflow call and keeps no job timeout; its called jobs carry their own. State this in the maintaining guide rather than inventing a timeout. — **Reversibility:** reversible — docs sentence.
- Define the critical path as the longest `needs:` chain from the fresh read, not the longest single job. Report the normal-PR chain (changes + build + wasm32 + hash-equality + CI required, 748 s) and the release-input chain (changes + build + rehearsal + cleanup + CI required, 985 s), plus be32 as the longest single job (632 s), and cite run 48511202080's 997 s wall clock as the observed check. — **Reversibility:** reversible — a docs paragraph.
- Write the measured critical path into `docs/maintaining.md`'s CI-speed section with the command and the numbers. No new freshness or no-lowering gate: the deterministic gate stays `hygiene.timeout_comments`, and the fresh read and raise-only diff are recorded as one-off commands with exit statuses in the phase SUMMARY (rules 6 and 11). — **Reversibility:** reversible — docs and a SUMMARY.

### Docs budget and the conformance split (TUNE-22)
- Split `docs/conformance.md` (37,963 B) into `docs/ledger.md` for the compatibility and ledger process (about 12.3 KB, including the whole-list ledger section) and a shorter `docs/conformance.md` for test-data conformance (about 25.6 KB). Move, do not copy. — **Reversibility:** reversible — one commit, plus link edits.
- Keep `docs.max_bytes` at 38,912. The split leaves conformance well under it; the tightest guide becomes `docs/runner.md` at 1,421 B headroom. Raising a ceiling would need a new `reasons` entry and is not warranted. — **Reversibility:** reversible — one JSON edit, but the ratchet makes a raise visible.
- Extend the docs budget in `tests/cmake/budgets.cmake` with a `docs/hardware/*.md` glob under the same cap; keep the glob, not a hard-coded list, so a future guide cannot escape. Add a negative control `docs.budgets.hardware_over` writing an over-cap `docs/hardware/a.md`, registered in both `tests/inventory/ci.txt` and `tests/inventory/hygiene.txt`. — **Reversibility:** reversible — one glob line and one control.
- Repoint `docs/maintaining.md` anchors that move with the ledger section (`#whole-list-ledger`); leave anchors that stay in conformance (`#regenerating-the-sample`, `#the-nightly-full-run`, `#assembled-fixtures`). Check every link with a one-off command and record its exit status. — **Reversibility:** reversible — link edits.
- Leave `docs.api_names`' DOC list unchanged, leave the README unchanged (it never listed conformance), and leave `policy.claims_scoped`'s file set alone. Fix the two pieces of drift the split exposes: `docs/testing.md`'s api_names list and the ledger sentence that says the data lives in `conformance.md`. — **Reversibility:** reversible — prose edits.

### Fail-closed classification and quality gate (TUNE-23, TUNE-24)
- `scripts/classify-changes.sh` matches the exact sentinel `(listing failed)` and emits `release_inputs=unknown`; unknown takes precedence over true or false. Zero paths and a missing or non-integer count keep forcing `heavy=true, release_inputs=true`, which is already fail-closed. — **Reversibility:** reversible — a new output value.
- The `changes` job passes `release_inputs=unknown` through. The rehearsal job runs when `release_inputs != 'false'`; `ci-required` allows a skipped rehearsal or cleanup only when `release_inputs == 'false'`, so an empty or unknown output fails closed. Keep the Dependabot exception because its read-only token cannot rehearse; its own workflow refuses an unreadable diff. — **Reversibility:** reversible — condition text.
- Test the classifier with the sentinel alone, the sentinel plus planning-only paths, the sentinel plus a release-input path, a fetch-ok planning-only listing (false control) and a fetch-ok release listing (true control). Test the merge gate with unknown plus skipped (must fail), unknown plus success (must pass), false plus skipped (must pass), a nested call (must pass) and the Dependabot case. — **Reversibility:** reversible — test cases.
- In `tests/cmake/quality.cmake`, require `^[0-9]+$` after every `string(JSON GET)` of a ceiling or floor; error text `quality: <kind> <key>: <value> is not a non-negative integer`. Negative controls for `null`, empty, `abc`, `1.5`, `true`, `[]` and `{}` as both a ceiling and a floor, plus valid-integer controls and the existing missing-key and malformed-file controls. — **Reversibility:** reversible — validation lines.

### Tooling defects and Dependabot auto-merge (TUNE-25, TUNE-26)
- `scripts/publish.sh`: compare the release asset name with `grep -Fqx -- "$n"` so a name containing a regex metacharacter cannot pass as canonical. Test an extra `cogmaster-library-linux-x64[.]zip` (old code exits 0, new exits 1 naming it unexpected) and a `-`-leading name proving `--`. — **Reversibility:** reversible — one flag.
- `scripts/digest.sh`: fix the run-count spacing (`),\(` to `), \(`), fix the job-key regex to allow a trailing comment, and put `--limit 200` on both `gh issue list` and `gh pr list` in `digest.yml`. Tests live in `tests/policy/tooling_cases.cmake` (the ci preset), assert `3 runs, 10.8 job minutes` and `1 run, 13 job minutes`, and a `repository.sh` scan fails a list line without `--limit`. — **Reversibility:** reversible — format and flags.
- `tests/retroarch/compare.c`: add `#include <stdint.h>` directly, and make `--flip` on an image with `w <= 7 || h <= 3` exit 2 with a message instead of silently flipping nothing. Test an 8x3 BMP with `--flip` (exit 2) and without (exit 0). — **Reversibility:** reversible — helper and fixture.
- Dependabot auto-merge: inspect `title, headRefOid, mergeable, mergeStateStatus, isDraft, state`; require OPEN, not draft, not DIRTY/CONFLICTING; request `gh pr merge --auto --squash --match-head-commit <head>`; then re-read `autoMergeRequest` and require `expectedHeadOid` to equal the inspected head, failing otherwise. Require a non-zero major in the single-update branch. Drop the contents write permission and guard the Dependabot App secret. Request the merge regardless of the current check state (the `pull_request` event fires before CI) and let GitHub wait for the required checks. — **Reversibility:** reversible — workflow and script text.
- Test the Dependabot logic with a fake `gh`: group plus MERGEABLE (merge called with `--match-head-commit`), `0.5` to `0.6` (no merge), a release-input diff (no merge), a null `autoMergeRequest` (exit 1) and a moved head (exit 1). Extend `policy.dependabot` to require `--match-head-commit` and `autoMergeRequest`. — **Reversibility:** reversible — test cases.
- Produce the live TUNE-26 evidence on the open Dependabot PR #53: update its branch, wait for green, run the bound command, and record the command, exit status and `autoMergeRequest` JSON. The workflow's own job status is never the evidence. If #53 cannot be made green inside the phase window, record it as a ship-time confirmation per rule 9 and say so in the SUMMARY. — **Reversibility:** costly — enabling auto-merge on a real PR is outward-facing; the plan runs it only after the phase's own commits are pushed and its PR is open.

### Planning state and the rider (TUNE-27 planning half, rider)
- README: add one sentence after the load-content line — on a Master System RetroPad Start is the console's Pause button, on the Game Gear it is Start, and RetroPad Select is Console Reset. This matches `libretro/libretro.c` and the input descriptor. — **Reversibility:** reversible — one sentence.
- SEED-021 (Game Genie and cheats) is already recorded in `.planning/seeds/` and in STATE and RETROSPECTIVE; verify it and do not duplicate it. Its `audit_acknowledged` frontmatter belongs to the milestone close, not this phase. — **Reversibility:** reversible — verify only.
- Fix the stale planning state: STATE.md's Pending Todos points at `.planning/todos/pending/post-merge-ci-follow-ups.md`, but the file is under `done/`; correct the path and status. Update the PRODUCT-ROADMAP debt line so it no longer carries the SEED-007 review leftovers this phase clears. — **Reversibility:** reversible — prose.
- Owner hand-off at the release, not a gate: ask for the one untested play step (save a state, play on, load it back) and a second session if wanted; rule 6 keeps it out of verification. — **Reversibility:** reversible — a release note.

### Decided autonomously
- [CI] Q: "Which workflows get the fresh 40-run read?" → Selected: "All five files with timeouts, plus the reusable release-ci note" — comments and values are local edits.
- [CI] Q: "How is no-lowering reconciled with twice-slowest?" → Selected: "Raise to ceil(2x) only when it exceeds the current value; never lower; re-cite every comment" — the hygiene test already allows >= and a later read can revise.
- [CI] Q: "Where does the critical-path evidence live?" → Selected: "docs/maintaining.md numbers plus one-off commands in the SUMMARY" — rule 11 forbids a committed log and rule 6 forbids a needless gate.
- [Docs] Q: "What is the split file called?" → Selected: "docs/ledger.md" — an internal filename, renamed in one edit.
- [Docs] Q: "Glob or list the hardware guides?" → Selected: "Glob docs/hardware/*.md under the same cap" — one line, and a glob cannot go stale.
- [Classifier] Q: "How does the classifier learn the listing failed?" → Selected: "Match the exact (listing failed) sentinel and emit unknown" — no interface change and the test pins it.
- [Classifier] Q: "Which value permits a skipped rehearsal?" → Selected: "Only release_inputs=false" — a condition edit that fails closed.
- [Quality] Q: "Integer check shape?" → Selected: "Regex ^[0-9]+$ after each GET" — string(JSON) normalises floats, so TYPE NUMBER is insufficient.
- [Tooling] Q: "Where do the new tooling tests run?" → Selected: "tests/policy/tooling_cases.cmake and tests/libretro/tests.cmake, registered in the ci inventory" — the hygiene file only registers under COGMASTER_HYGIENE.
- [Tooling] Q: "Literal name comparison?" → Selected: "grep -Fqx --" — one flag and a test proves it.
- [Dependabot] Q: "Bind the request to the inspected head?" → Selected: "--match-head-commit plus a re-read of autoMergeRequest.expectedHeadOid" — reversible workflow text, and the live run is gated behind the phase PR.
- [Rider] Q: "Where does the Start/Pause sentence go?" → Selected: "README after the load-content line" — one sentence, matching the descriptor and code.

### Claude's Discretion
None — every choice above is recorded; the planner may pick module and test names within the stated placement.

</decisions>

<code_context>
## Existing Code Insights

### Reusable Assets
- `scripts/ci-durations.sh` already does the 40-run read, groups matrix lanes by display name, counts distinct runs, and prints the exact comment text; use it, do not rewrite it.
- `tests/cmake/repository.sh` already validates the timeout comment grammar and the digest list scan; extend those checks rather than adding a new script.
- `tests/compat/exit.cmake` already shows the `^[0-9]+$` floor pattern and a `floor_missing` control; copy that shape into `quality.cmake`.
- `tests/cmake/budgets.cmake` already globs `docs/*.md` under `quality.json`'s cap; one more glob covers the hardware guides.
- `tests/policy/tooling_cases.cmake` is the ci-preset home for tooling behavior tests; `tests/policy/repository-checks.txt` classifies every applicable script.

### Established Patterns
- Workflow timeout comments are exactly `2 x N s, slowest of M runs, run <id>` or `5-minute floor; ...`, never `provisional`.
- Fail-closed shell: `set -u`, `LC_ALL=C`, exact sentinel matching, and unknown precedence.
- Rule 7 keeps counted check code under a tenth of `src/`: today 894 / 9,939 lines, about 99 lines of headroom; `tests/policy` and `tests/hygiene` behavior tests are outside the counted globs.
- Rule 11 evidence is a command, an exit status and a run URL in the SUMMARY, never a committed log.

### Integration Points
- `.github/workflows/ci.yml`: the `changes` job (classifier), the `rehearsal` `if:`, and the `ci-required` jq predicate.
- `.github/workflows/dependabot-automerge.yml`: the only Dependabot merge path; PR #53 is the live subject.
- `tests/cmake/ci_required.cmake` hard-codes the jq `--arg` list; change the condition, not the argument list.
- `tests/inventory/ci.txt` and `wasm32.txt` must list every new test name, sorted; `hygiene.txt` too for the hardware budget control.
- `docs/maintaining.md` (CI speed, anchors), `docs/testing.md` (api_names list and conformance links), `docs/conformance.md` (the split).

</code_context>

<specifics>
## Specific Ideas

- The fresh read on 2026-12-10 produced these raises: ci build 12 to 19, asan 9 to 10, be32 21 to 22, nightly fuzz 5 to 6, release publish 13 to 14; ci rehearsal 14, ci perf 6 and nightly bench 13 stay but get fresh comments. The executor re-runs the read and uses its own numbers.
- Critical path: normal PR 748 s, release-input 985 s, longest single job be32 632 s; run 48511202080 took 997 s wall clock.
- PR #53 is open, green on its last run, but BEHIND main and with no auto-merge request despite an "Enable auto-merge" job that concluded SUCCESS — the exact defect TUNE-26 names.

</specifics>

<deferred>
## Deferred Ideas

- A merge-queue-safe classifier (`merge_group` events carry no pull request) is out of scope; note it in the guide if the queue is ever added.
- Extending `policy.claims_scoped` to `docs/hardware/*.md` is optional hardening, not TUNE-22; leave it.
- Per-test CTest `TIMEOUT` values are out of TUNE-21's scope; this phase touches job `timeout-minutes` only.
- SEED-021 (Game Genie and cheats) stays a dormant seed; the phase only verifies its record.

</deferred>
