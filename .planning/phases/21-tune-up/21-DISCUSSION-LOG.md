# Phase 21: Tune-up - Discussion Log

> **Audit trail only.** Do not use as input to planning, research, or execution agents.
> Decisions are captured in CONTEXT.md — this log preserves the alternatives considered.

**Date:** 2026-12-10
**Phase:** 21-tune-up
**Areas discussed:** CI timeouts and the measured critical path, docs budget and the conformance split, fail-closed classification and quality gate, tooling defects and Dependabot auto-merge, planning state and the rider

---

## CI timeouts and the measured critical path

| Option | Description | Selected |
|--------|-------------|----------|
| All five workflows, fresh 40-run read | ci, nightly, digest, release and dependabot-automerge; honest N where conditional | ✓ |
| Phase-15 scope (ci, nightly, digest) | Leaves release and dependabot comments stale | |
| Phase-17 scope (ci only) | Smallest diff, leaves four workflows unchecked | |

**User's choice:** decided autonomously — all five workflows.
**Notes:** The 2026-12-10 live read produced five raises (build, asan, be32, nightly fuzz, release publish) and several re-cites. `release.yml`'s `release-ci` is a reusable call and keeps no job timeout.

## Docs budget and the conformance split

| Option | Description | Selected |
|--------|-------------|----------|
| Two files: docs/ledger.md + conformance.md | Process about 12.3 KB, test data about 25.6 KB | ✓ |
| Three files (separate fixtures.md) | More files than the content needs | |
| Prune only | Keeps the two fused guides and the 949 B headroom | |

**User's choice:** decided autonomously — two files, keep the cap, add the hardware glob.
**Notes:** `docs/runner.md` becomes the tightest guide at 1,421 B headroom; raising the cap would need a new `reasons` entry.

## Fail-closed classification and quality gate

| Option | Description | Selected |
|--------|-------------|----------|
| `release_inputs=unknown`, only `false` permits a skip | New third value; unknown takes precedence | ✓ |
| Map unknown to `true` | Reuses the gate but contradicts the literal requirement | |
| Fail every unknown including Dependabot | Blocks every such PR; Dependabot cannot rehearse | |

**User's choice:** decided autonomously — unknown plus a fail-closed merge gate.
**Notes:** `string(JSON)` returns an empty string for `null`, so the quality gate needs an explicit integer regex, not a type check.

## Tooling defects and Dependabot auto-merge

| Option | Description | Selected |
|--------|-------------|----------|
| Fix four defects; bind the Dependabot request to the head | Literal names, digest spacing and limits, screenshot header and small-image control; `--match-head-commit` plus an `autoMergeRequest` re-read | ✓ |
| Fix the defects only | Leaves TUNE-26's binding and status-as-request defects | |
| Add `check_suite` re-evaluation | More trigger surface; the request can wait for required checks anyway | |

**User's choice:** decided autonomously — the four fixes and the bound request.
**Notes:** PR #53 is the live subject: its "Enable auto-merge" job succeeded while no request exists. Live evidence runs after the phase's own PR is open; otherwise it is a ship-time confirmation.

## Planning state and the rider

| Option | Description | Selected |
|--------|-------------|----------|
| One README sentence; correct the stale planning paths | Start=Pause on SMS, Start on GG, Select=Reset; fix the todo path and PRODUCT-ROADMAP debt line | ✓ |
| Put the controls only in docs/controllers.md | Leaves the README rider unmet | |
| Duplicate SEED-021 | It is already recorded | |

**User's choice:** decided autonomously — one README sentence and the state corrections.
**Notes:** SEED-021 is verified, not duplicated; its `audit_acknowledged` belongs to the milestone close.

---

## Claude's Discretion

None — every choice is recorded in CONTEXT.md.

## Deferred Ideas

- Merge-queue-safe classification (`merge_group` carries no pull request).
- Extending `policy.claims_scoped` to `docs/hardware/*.md`.
- Per-test CTest `TIMEOUT` values (out of TUNE-21 scope).
- SEED-021 remains dormant.
