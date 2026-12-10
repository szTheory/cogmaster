# Phase 18 code review disposition

Review: 18-REVIEW.md (standard depth, 51 files in round 1; 11 changed files re-reviewed in round 2).
Round 1: 0 critical, 3 warning, 7 info. Round 2: 0 critical, 2 warning, 1 info.
Two fix rounds ran (rule 7 cap): all findings fixed.

| ID | Severity | Disposition | Note |
|----|----------|-------------|------|
| WR-01 | warning | fixed | Seven saved counters were never incremented or read; removed from the struct, the visitor and the BIOS name list. The exact format-18 size was re-measured and re-pinned at 293,510 bytes. |
| WR-02 | warning | fixed | `docs/embedding.md` now lists the API-15 calls and the three statuses, and its status table has the thirteen rows the prose names. |
| WR-03 | warning | fixed | `src/state.h` names the three refusal classes instead of one `ERR_ARGUMENT`. |
| IN-01 | info | fixed | The `src/state.c` file header now describes the chained checksum. |
| IN-02 | info | fixed | The stale "no public state API yet" note is gone from `tests/core/test_state.c`. |
| IN-03 | info | fixed | The proof header is corrected and the four unused macros are removed. |
| IN-04 | info | fixed | `core.state.resave_equal` names its fault; the timeout comments agree with their `TIMEOUT` values. |
| IN-05 | info | fixed | The fuzz patch selector draws from two bytes, so more than the first 256 body fields are reachable. |
| IN-06 | info | fixed | The acceptance oracle tolerates an `api_version`-only re-save difference. |
| IN-07 | info | fixed | `docs/states.md` classifies a zero `api_version` as corruption. |
| WR-04 | warning | fixed | Convergence finding: the embedding status table still had ten rows while the prose said thirteen; the three API-15 rows and the four function rows were added. |
| WR-05 | warning | fixed | Convergence finding: `core.state.battery_flush` had the resave fault text pasted over it; it now names its own fault (a skipped flush or an unchanged rewind rewriting the save). |
| IN-08 | info | fixed | Convergence finding: the public-name list now includes `cogmaster_get_battery`, `cogmaster_import_battery` and `cogmaster_set_input`. |

Dispositions: `open` (recorded, not yet triaged), `fixed`, `skipped`, `deferred`.
