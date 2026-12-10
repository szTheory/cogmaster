---
phase: 20-run-ahead-and-the-deterministic-claim
fixed_at: 2026-12-10T12:00:00Z
review_path: .planning/phases/20-run-ahead-and-the-deterministic-claim/20-REVIEW.md
iteration: 1
findings_in_scope: 4
fixed: 4
skipped: 0
status: all_fixed
---

# Phase 20: Code Review Fix Report

**Fixed at:** 2026-12-10
**Source review:** `.planning/phases/20-run-ahead-and-the-deterministic-claim/20-REVIEW.md`
**Iteration:** 1

**Summary:**
- Findings in scope: 4
- Fixed: 4
- Skipped: 0

## Findings

| ID | Severity | Outcome | What changed |
|----|----------|---------|--------------|
| WR-01 | warning | fixed | `libretro.state.runahead` now runs on an owned program that rewrites all 32 CRAM entries and reprograms PSG tone 0 every frame, so the frame and PCM equality assertions can fail; the test also rejects a repeated picture, repeated PCM or silence before comparing. |
| WR-02 | warning | fixed | `docs/hosted.md` now says the single-instance PCM advances by 1,602 stereo frames (two emulated frames, 6,408 bytes), not "two stereo frames". |
| IN-01 | info | fixed | A failed second-module open now returns before `second_callbacks`/`q_init`, so a bad copy fails cleanly instead of dereferencing NULL. |
| IN-02 | info | fixed | `docs/hosted.md` now records the observed per-frame unserialize traffic (60 lines for the 60-frame single-instance run) and states the second-instance count honestly. |

**Verification:** `ctest --preset ci -R '^libretro\.state\.runahead$'` exit 0; `cmake --workflow --preset ci` exit 0; `cmake --workflow --preset hygiene` exit 0.
