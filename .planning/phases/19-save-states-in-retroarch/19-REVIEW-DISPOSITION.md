# Phase 19 code review disposition

Review: 19-REVIEW.md (standard depth, 18 source files in round 1; 5 changed files re-reviewed in round 2).
Round 1: 0 critical, 3 warning, 3 info. Round 2: 0 critical, 1 warning, 1 info.
Two fix rounds ran (rule 7 cap): all findings fixed.

| ID | Severity | Disposition | Note |
|----|----------|-------------|------|
| WR-01 | warning | fixed | The `info_claims` awk skipped a token-list value, so `savestate_features = "serialized,deterministic"` passed unguarded. It now matches any quoted value, splits the value and validates every token; a `tokens` self-test proves the second token fails. |
| WR-02 | warning | fixed | The presentation case's `f >= 2` and `f + 3 <= N` guards were non-fatal, so a bad fixture indexed `st_ref` out of bounds. The case now fails closed before the index. |
| WR-03 | warning | fixed | The negative control only proved a reset of both 3-D caches; the `last_eye`-only claim was unobservable with the alternating-eye fixture. The claim is now scoped to what the test proves and the limitation is stated. |
| IN-01 | info | fixed | The header comment now says hash-only behavioural equivalence with endpoint byte checks, matching the tail scan and `memcmp`. |
| IN-02 | info | fixed | The false "no byte count is written here" clause is gone before the 8192 assertion. |
| IN-03 | info | fixed | The adapter `loaded` guard is kept, with the reason: `lr_unload` forgets the frontend game while the core instance still reports RAM, so the accessor alone is not enough. |
| WR-04 | warning | fixed | Convergence finding: the 19-02 plan still said a `last_eye`-only reset fails the test; scoped to `stereo` only. |
| IN-04 | info | fixed | Convergence finding: the 19-04 summary carried the pre-fix matcher description and stale counts; updated to the token validation, the new self-test and 763/4-of-4. |

Dispositions: `open` (recorded, not yet triaged), `fixed`, `skipped`, `deferred`.
