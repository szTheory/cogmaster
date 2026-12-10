# Phase 20 code review disposition

Review: 20-REVIEW.md (standard depth, 11 files in round 1; 2 changed files re-reviewed in round 2).
Round 1: 0 critical, 2 warning, 2 info. Round 2: 0 critical, 1 warning.
Two fix rounds ran (rule 7 cap): all findings fixed.

| ID | Severity | Disposition | Note |
|----|----------|-------------|------|
| WR-01 | warning | fixed | The run-ahead test ran on the static, silent test card, so its frame and PCM equality assertions were vacuous. It now runs an owned program that rewrites all 32 CRAM entries and reprograms PSG tone 0 every frame, and rejects a repeated picture, repeated PCM or silence before comparing. |
| WR-02 | warning | fixed | `docs/hosted.md` now says the single-instance PCM advances by 1,602 stereo frames (two emulated frames, 6,408 bytes), not "two stereo frames". |
| IN-01 | info | fixed | A failed second-module open now returns before `second_callbacks`/`q_init`, so a bad copy fails cleanly instead of dereferencing NULL. |
| IN-02 | info | fixed | The hosted docs record the observed 60 unserialize lines for the 60-frame single-instance run and the second-instance count honestly. |
| WR-03 | warning | fixed | Convergence finding: the fixture's CRAM loop `JR NZ` displacement was off by one, so only CRAM[0] changed; corrected to -6 so all 32 entries change, and the test still passes. |

Dispositions: `open` (recorded, not yet triaged), `fixed`, `skipped`, `deferred`.
