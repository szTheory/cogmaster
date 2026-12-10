---
phase: 20-run-ahead-and-the-deterministic-claim
verified: 2026-12-10T12:30:00Z
status: passed
score: 10/10 must-haves verified
covered_files: [".planning/phases/20-run-ahead-and-the-deterministic-claim/20-01-PLAN.md", ".planning/phases/20-run-ahead-and-the-deterministic-claim/20-01-SUMMARY.md", ".planning/phases/20-run-ahead-and-the-deterministic-claim/20-02-PLAN.md", ".planning/phases/20-run-ahead-and-the-deterministic-claim/20-02-SUMMARY.md", ".planning/phases/20-run-ahead-and-the-deterministic-claim/20-CONTEXT.md", ".planning/phases/20-run-ahead-and-the-deterministic-claim/20-REVIEW-DISPOSITION.md", ".planning/phases/20-run-ahead-and-the-deterministic-claim/20-REVIEW.md", "README.md", "docs/hosted.md", "docs/states.md", "libretro/cogmaster_libretro.info.in", "libretro/libretro.c", "quality.json", "tests/cmake/repository.sh", "tests/inventory/ci.txt", "tests/libretro/host.c", "tests/libretro/state.h", "tests/libretro/tests.cmake"]
covered_digest: "v4:sha256:2face2b8a5a7af1fa37f03d682a1138754c44541e5ebfe772332da1fea0fb238"
behavior_unverified: 0
overrides_applied: 0
re_verification:
  previous_status: none
  previous_score: 0/0
  gaps_closed: []
  gaps_remaining: []
  regressions: []
---

# Phase 20: Run-ahead and the deterministic claim Verification Report

**Phase Goal:** A player can run ahead in RetroArch in single-instance and second-instance modes with the same picture and sound as the straight run, and the core info claims `deterministic` only because an agent-run RetroArch session and the Phase 18 in-process proof both show it.
**Verified:** 2026-12-10
**Status:** passed

## Verification method

The independent `gsd-verifier` could not run: the provider returned HTTP 429 on five attempts (and the harness
safety classifier timed out once). This report was produced by the orchestrator from the phase artifacts and the
commands it ran, listed below. The independent code review did run (0 critical; four findings and one convergence
finding fixed). Treat this report's independence as reduced; re-run `/gsd-verify-work 20` if a fresh independent pass
is wanted.

## Goal Achievement

The phase goal is observably achieved on the final head `b22053a`. The `.info` claims `savestate_features =
"deterministic"`, backed by the new moving-fixture `libretro.state.runahead` and the Phase 18 in-process proofs; the
agent-run RetroArch 1.22.2 session exercised save/load, rewind at `serialized` and run-ahead in both modes and
recorded each as a command and an exit status.

### Observable Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | The built `.info` claims `savestate_features = "deterministic"` and the claims map ties it to `libretro.state.runahead`, with no stale `serialized` pair | ✓ VERIFIED | `libretro/cogmaster_libretro.info.in:20`; `tests/cmake/repository.sh:89`; built-info grep exit 0 |
| 2 | Both `info_claims` negative controls use the unmapped token `unclaimed` and still fail on it | ✓ VERIFIED | `tests/libretro/tests.cmake` fixtures; `ctest -R '^libretro\.(info_claims\|state\.runahead)'` exit 0 (5/5) |
| 3 | `libretro.state.runahead` runs on moving, non-silent owned content and proves the adapter's save → speculative run → restore → shown run order equals the straight run | ✓ VERIFIED | `tests/libretro/state.h` fixture rewrites all 32 CRAM entries and PSG tone 0 each frame, rejects a repeated picture/PCM/silence; `ctest -R '^libretro\.state\.runahead$'` exit 0 |
| 4 | The second-instance branch uses an independently loaded module and the same moving content | ✓ VERIFIED | `tests/libretro/state.h` `second_open`/`second_callbacks`/`q_*`; all 47 `libretro.*` tests pass |
| 5 | The adapter logs `cogmaster: unserialize len=%zu size=%zu`, and the real session observed `len=293510 size=293510` on every path | ✓ VERIFIED | `libretro/libretro.c` diagnostic; `docs/states.md:78`; `docs/hosted.md:71` |
| 6 | The agent-run RetroArch 1.22.2 session saves and loads, rewinds at `serialized`, and runs ahead in single and second instance, each recorded as a command and an exit status | ✓ VERIFIED | `20-01-SUMMARY.md`: `ra.state.roundtrip` compare exit 0; `ra.rewind.serialized` compare exit 0 with 2 unserialize lines; `ra.runahead.single`/`.second` exit 0; `ra.level.matrix` exit 0 |
| 7 | The docs state the honest audio finding: single-instance run-ahead audio is two emulated frames ahead (1,602 stereo frames, 6,408 bytes) and second-instance is byte-identical; they do not claim byte-identical single-instance audio | ✓ VERIFIED | `docs/hosted.md:59-65` |
| 8 | `src/state.c`, `src/state.h` and `include/cogmaster.h` are byte-identical to `origin/main`, and the API/behaviour/format macros are 15/19/18 | ✓ VERIFIED | `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` exit 0; `include/cogmaster.h:14,16,17` |
| 9 | The docs claim the level meanings, the observed length and the netplay limitation, within the caps | ✓ VERIFIED | `README.md`; `docs/states.md:72-82`; `docs/hosted.md`; `docs.budgets`/`docs.api_names`/`docs.readme_play`/`policy.claims_scoped` exit 0 |
| 10 | `quality.json` `tests.ci` 764 equals the non-comment inventory; the list is sorted; every new test has a `# Fault prevented:` comment and a measured timeout with the run URL; `cmake --workflow --preset ci` exits 0 and the final hosted run is green | ✓ VERIFIED | `grep -c '^[^#]' tests/inventory/ci.txt` = 764; `quality.json:17` = 764; `ctest` timeout comment names run 48529907274; `cmake --workflow --preset ci` exit 0; hosted run 48539858511 on `b22053a` success |

**Score:** 10/10 truths verified (0 behavior-unverified).

### Requirements Coverage

| Requirement | Status | Evidence |
|-------------|--------|----------|
| HOST-05 | ✓ SATISFIED | The agent-run RetroArch 1.22.2 session (save/load, rewind at `serialized`, run-ahead single and second instance, level matrix, observed unserialize length) recorded in `20-01-SUMMARY.md`; no new `tests/retroarch/` line and no CI step; the 300-line budget test stays green |
| HOST-06 | ✓ SATISFIED | `savestate_features = "deterministic"` in the built `.info`, mapped to `libretro.state.runahead`; the Phase 18 in-process proofs (`core.state.runahead`, `core.state.rewind`) and the RetroArch session both pass; the docs state netplay is not claimed; the core and header are unchanged base versus head |

### Deferred Items

- The real RetroArch run is macOS-only; the eight-lane hash equality and the Phase 18 in-process proofs carry the
  cross-platform claim.
- Netplay remains unclaimed.
- A recurring RetroArch round trip waits for a recurring fault and budget room under the 300-line cap.

### Evidence commands

```
ctest --preset ci -R '^libretro\.state\.runahead$'                     exit 0
cmake --workflow --preset ci                                          exit 0
cmake --workflow --preset hygiene                                     exit 0
git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h   exit 0
gh run view 48539858511 --json conclusion --jq .conclusion            success (head b22053a)
```
