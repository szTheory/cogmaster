---
phase: 18-the-state-format-is-frozen-and-public
verified: 2026-12-10T06:12:58Z
status: gaps_found
score: 20/22 must-haves verified
covered_files:
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-01-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-01-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-02-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-02-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-03-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-03-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-04-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-04-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-05-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-05-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-06-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-06-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-07-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-07-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-08-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-08-SUMMARY.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-09-PLAN.md
  - .planning/phases/18-the-state-format-is-frozen-and-public/18-09-SUMMARY.md
  - cmake/WlaDx.cmake
  - docs/audio.md
  - docs/embedding.md
  - docs/saves.md
  - docs/states.md
  - include/cogmaster.h
  - scripts/fetch-pin.sh
  - src/instance.c
  - src/state.c
  - tests/api/v15.c
  - tests/cmake/firmware_scan.cmake
  - tests/core/state_size.h
  - tests/core/test_state.c
  - tests/core/test_state_proof.c
  - tests/core/tests.cmake
  - tests/fuzz/fuzz_state.c
covered_digest: "v4:sha256:604d6f56a5d14a6d91b7f3b371dcac17022bb8fc4697fd4070e693fe8e12f31a"
behavior_unverified: 0
overrides_applied: 0
gaps:
  - truth: "The hosted CI run is green on the final phase head, so the phase can end in a release"
    status: failed
    reason: "The final head is not green. `cmake --workflow --preset hygiene` exits 8: hygiene.format fails on tests/fuzz/fuzz_state.c:215, a clang-format violation in the IN-05 fix (commit 7112a43). The hosted PR-head run 48484622447 (head 715216b) has a failed hygiene job and is still in progress; its last known green run 48478975403 ran on 4c3e58a, before every review-fix commit."
    artifacts:
      - path: "tests/fuzz/fuzz_state.c"
        issue: "Line 215 is not clang-formatted; hygiene.format reports -Wclang-format-violations."
      - path: ".planning/STATE.md"
        issue: "Records run 48478975403 as the final green run; that run predates the review fixes."
    missing:
      - "Wrap the `&fields[body_start + ...]` expression on tests/fuzz/fuzz_state.c:215 so clang-format is clean."
      - "Re-run `cmake --workflow --preset hygiene` to exit 0, push, and record a green hosted CI run URL on the final head."
  - truth: "The recorded hosted save/load cost read matches the exact format-18 size pin (293,510 bytes)"
    status: failed
    reason: "The recorded evidence is stale. 18-09-SUMMARY.md and STATE.md record run 48478975403 with `state_cost bytes=293538 save_ir=4441873 load_ir=5335551`, but the WR-01 review fix removed 28 saved bytes and re-pinned tests/core/state_size.h at 293,510. A fresh local read and the hosted perf job of run 48484622447 (head 715216b) both print `state_cost bytes=293510 save_us=531416 load_us=658191 save_ir=4441116 load_ir=5334260`, so the recorded numbers describe a superseded blob."
    artifacts:
      - path: ".planning/phases/18-the-state-format-is-frozen-and-public/18-09-SUMMARY.md"
        issue: "Coverage entry and narrative cite 293538 and run 48478975403, which no longer match the pin."
      - path: ".planning/STATE.md"
        issue: "Phase-18 18-09 note cites state_cost bytes=293538 on run 48478975403."
      - path: "tests/core/state_size.h"
        issue: "Authoritative pin is 293510; the recorded hosted evidence disagrees."
    missing:
      - "Record run 48484622447's perf line (`state_cost bytes=293510 save_ir=4441116 load_ir=5334260`) in the phase record, after that run is green."
      - "Update the 18-09-SUMMARY/STATE.md cost evidence so it matches the final pin."
---

# Phase 18: The state format is frozen and public — Verification Report

**Phase Goal:** A host can size, save and load a state through API 15 over its own buffer, and every state it makes plays on exactly as the straight run would: the pixel layout is the smallest one a recorded matrix shows exact, every blob-affecting fix lands in state format 18 together with its behaviour revision, a refused state leaves the instance untouched and says why, and the system RAM is reachable through a stable pointer. Forking, byte coverage, an in-process rewind ring and run-ahead loop and a `fuzz.state` target prove it before the release. The comment, download-timeout and firmware-scan debt rides in the first plan so the phase still ends in a release.
**Verified:** 2026-12-10T06:12:58Z
**Status:** gaps_found
**Re-verification:** No — initial verification

## Goal Achievement

### Observable Truths

| #   | Truth | Status | Evidence |
| --- | ----- | ------ | -------- |
| 1 | Layout G saves `field` rows 0-192, the full `completed` picture and native `lcd.pixels`; nothing above row 192; `bus.vdp_at` is gone and `sizeof(struct cogmaster__bus) == 32`. | ✓ VERIFIED | `src/state.c:64` bus tripwire; `grep -rn vdp_at src include` returns nothing; `docs/states.md:40-52`; `core.state.layout_matrix` passed. |
| 2 | A recorded 600-frame matrix loads each save into a fresh instance and matches the straight run on 192-line SMS/GG, 224/240 SMS mid-picture, frozen GG 224/240, a moving Light Phaser aim, and with the display cleared. S1/B/S4/D controls fail where required; E is recorded larger. | ✓ VERIFIED | `tests/core/test_state_proof.c:46-80,503-634`; `core.state.layout_matrix` passed (10.75 s). |
| 3 | `get_frame` is called immediately after load, before any `run_frame`, and the D control fails that pre-run case on the tall picture. | ✓ VERIFIED | `evaluate_controls` calls `grab` before `run_frame_drained`; `check_shape_assertions` requires `!pre_default[SHAPE_D]` for KIND_TALL_SMS; test passed. |
| 4 | One chained CRC covers header 0-31, four zero checksum bytes and body 36-end, read-only; a changed `frame`/`ticks` is refused with a control; a fault frame later than the saved frame is refused, equal accepted. | ✓ VERIFIED | `src/state.c:875-935,957-1018`; `core.state.round_trip`, `core.state.rejects_header`, `core.state.frame_counter` passed. |
| 5 | `api_version` is informational; refusals are SIZE (10), VERSION (11), CORRUPT (12); the header pass runs before the CRC; a same-size format-17 buffer reports VERSION; a refused load leaves the instance byte-identical. | ✓ VERIFIED | `src/state.c:955-1020`; `tests/core/test_state.c:280-312,1008-1012`; `expect_refused` byte-compares the re-save; tests passed. |
| 6 | A seven-pair fault table accepts every recordable fault and refuses every other pair, a non-8 width and a future frame; the legacy overflow record is tightened to `count==4 && overflow==scanned` with an accepted neighbour. | ✓ VERIFIED | `src/state.c:173-220,338-351`; table matches the `cogmaster__bus_fault`/`cogmaster__bus_ed_undefined` call sites; `core.state.fault_table`, `core.state.legacy_sprite_bounds` passed. |
| 7 | APPLY clears pending and dropped trace records; `docs/audio.md` states a host drains PCM and trace before saving and after loading; a draining host's fork equals the straight run. | ✓ VERIFIED | `src/state.c:520-527`; `docs/audio.md:153-161`; `core.state.trace_cleared` passed; fork drains PCM each frame. |
| 8 | The battery generation leaves the blob and advances once only when the restored span differs; a save/play/load/flush writes the restored bytes; 600 no-op loads leave RAM, generation and file unchanged; `docs/saves.md` says what a load does. | ✓ VERIFIED | `src/state.c:421-444`; `docs/saves.md:19-26`; `core.state.battery_flush` passed (0.46 s). |
| 9 | API 15 `cogmaster_state_size/save/load` work over a caller buffer with no allocation, write exactly the size and leave the tail untouched, are 0 before load and constant after; v15.c, the header and `docs/states.md` agree. | ✓ VERIFIED | `include/cogmaster.h:14,16-17,30-32,285-293`; `src/instance.c:384-425`; `tests/api/v15.c`; `tests/core/test_state.c:1939-1988`; `core.state.public_roundtrip`, `abi.api_v15` passed. |
| 10 | `cogmaster_get_system_ram` is NULL/0 with `ERR_NO_CONTENT` before load, `ERR_ARGUMENT`/zeroed for NULL, length 8192 after load, the same pointer across two loads and both resets, and a host write survives save/load. | ✓ VERIFIED | `src/instance.c:405-425`; `tests/core/test_state.c:2003-2060`; `core.state.system_ram_persist` passed. |
| 11 | A save/load at every frame for 600 frames equals the straight run on every profile, the EEPROM board, the FM unit and the 224/240 fixtures, full native and a named subset cross-lane; a loaded/re-saved state is byte-equal. | ✓ VERIFIED | `fork_scenarios` covers SMS1, SMS2, GG native/SMS, PAL, JP FM, EEPROM, 224, 240; `core.state.fork` (10.58 s) and `core.state.resave_equal` passed. |
| 12 | Every struct byte is a RECORD interval or a reviewed allowlist entry with a synthetic-hole self-test; six per-device omission controls exist. | ✓ VERIFIED | `core.state.coverage` passed; synthetic hole at `test_state_proof.c:974-976`; the six controls at `1172-1300` poison the fresh field, prove the saved value wins on load, and prove a mutated blob value loads and re-saves. |
| 13 | A 16-state preallocated rewind ring replays 1-16 back-steps equal to the straight run with a flat allocator count; run-ahead in single- and second-instance mode equals the straight run, drains audio and stops at `COGMASTER_STOP_FRAME`. | ✓ VERIFIED | `core.state.rewind` (0.42 s) and `core.state.runahead` (0.11 s) passed. |
| 14 | `fuzz.state` has a resealing patch mode and a raw mode for sizes 0/1-63/max; a refusal leaves the instance byte-identical; acceptance re-saves equal and runs one bounded frame; replay legs run in ci/wasm32 and libFuzzer is report-only. | ✓ VERIFIED | `tests/fuzz/fuzz_state.c`; `fuzz.regress.state` in ci/wasm32 inventory and passed; `fuzz.libfuzzer.state` in fuzz inventory; `docs/perf-fuzz.md`. |
| 15 | State format 18 and behaviour revision 19 are recorded together once; format-17 states are refused with the new status. | ✓ VERIFIED | `include/cogmaster.h:16-17`; `docs/states.md:99-104`; `tests/core/test_state.c:1008-1012`; `tests/api/v15.c:15,22`. |
| 16 | `docs/states.md` carries the behaviour prose, `docs/embedding.md` is pruned inside `docs.max_bytes` 38,912, and every public name is scanned. | ✓ VERIFIED | `wc -c docs/embedding.md` = 35,107; `docs/states.md` 7,860; `docs.budgets`, `docs.api_names` passed; embedding status table now has 13 rows and the four state calls. |
| 17 | The bytes, wall time and instructions per save/load are recorded from a hosted read of the instruction gate and the printed `state_cost bytes` equals the exact pin, with no new allow line. | ✗ FAILED | Recorded evidence is 293,538 on run 48478975403; authoritative pin is 293,510. A correct 293,510 read exists on run 48484622447 but is unrecorded and that run is not green. `tests/perf/allow.txt` unchanged. |
| 18 | The hosted CI (including the required hygiene check) is green on the final phase head, so the phase can end in a release. | ✗ FAILED | Local `cmake --workflow --preset hygiene` exits 8 (`hygiene.format`); hosted run 48484622447 hygiene job failed. |
| 19 | TUNE-18: the saved-offset comment is true and the legacy overflow record is refused with a control. | ✓ VERIFIED | `src/internal.h:115-125`; `src/state.c:341-351`; `core.state.legacy_sprite_bounds` passed. |
| 20 | TUNE-19: every download is bounded (20 s connect, 30 s stall, 120 s wall, 3 tries) with one retry constant; a stall fails inside the bound and a permanent failure still fails. | ✓ VERIFIED | `scripts/fetch-pin.sh:21-58`; `cmake/WlaDx.cmake:24-70`; `policy.wla_fetch.*`, `policy.pins.*` passed. |
| 21 | TUNE-20: the firmware scan skips the size+NUL rule only for an `!<arch>\n` member, digest tables still apply, and a same-size magic-less image is still refused. | ✓ VERIFIED | `tests/cmake/firmware_scan.cmake:34-42`; `policy.firmware_scan.ar_library/ar_absent/ar_digest` passed. |
| 22 | Every new test is in the exact-match inventory and names the fault it prevents. | ✓ VERIFIED (with a comment defect) | All new cases are in ci/wasm32 inventory and the ci workflow passed 754/754. `core.state.trace_cleared` carries an extra battery-flush fault sentence it does not test — see WARNING 2. |

**Score:** 20/22 truths verified (0 present, behavior-unverified)

### Deferred Items

None. No gap is addressed by phase 19 or 20; the paused-load RetroArch check (T3) was already moved to phase 20 in CONTEXT.md and is not a phase-18 deliverable.

### Required Artifacts

| Artifact | Expected | Status | Details |
| -------- | -------- | ------ | ------- |
| `include/cogmaster.h` | API 15, format 18, behaviour 19, statuses 10-12, four state functions | ✓ VERIFIED | `src`-level values match every lens. |
| `src/state.c` | Chained CRC, header pass, fault table, trace clear, generation rule, layout G | ✓ VERIFIED | All reviewed paths present; bus tripwire 32. |
| `src/instance.c` | Four thin public accessors | ✓ VERIFIED | `cogmaster_state_*` forward; `get_system_ram` zeroes outputs first. |
| `tests/api/v15.c` | API 15 pin and new names | ✓ VERIFIED | Passed `abi.api_v15`. |
| `tests/core/state_size.h` | Exact format-18 size | ✓ VERIFIED | 293,510; asserted by `test_state.c:1944` and `test_state_proof.c:1488`. |
| `tests/core/test_state_proof.c` | Matrix, fork, coverage, rewind, run-ahead, trace, battery | ✓ VERIFIED | All cases pass, including the six poison-before-load omission controls. |
| `tests/fuzz/fuzz_state.c` | Patch/raw fuzz target | ✗ FORMAT FAILURE | Functional and passing, but line 215 fails `hygiene.format`. |
| `docs/states.md` | Frozen behaviour prose | ✓ VERIFIED | Layout G, refusal table, format pair, drain/generation notes. |
| `docs/embedding.md` | Pruned, 13 statuses, state calls | ✓ VERIFIED | 35,107 B; 13 status rows; four function rows. |
| `scripts/fetch-pin.sh`, `cmake/WlaDx.cmake`, `tests/cmake/firmware_scan.cmake` | Debt riders | ✓ VERIFIED | Bounds and ar-magic skip present; policy tests pass. |

### Key Link Verification

| From | To | Via | Status | Details |
| ---- | -- | --- | ------ | ------- |
| `src/instance.c` | `src/state.c` | `cogmaster_state_*` forwarders | ✓ WIRED | `cogmaster__state_size/save/load` calls present. |
| `include/cogmaster.h` | docs guides | `docs.api_names` scans states.md/embedding.md | ✓ WIRED | Test passed. |
| `src/state.c` APPLY | `src/battery.c` generation | mapper visitor byte-diff | ✓ WIRED | Byte-diff loop advances generation once; battery_flush passed. |
| `src/state.c` | fault call sites | static pair table | ✓ WIRED | Seven table pairs match the bus/mapper/io/VDP/Z80 call sites. |
| `tests/core/test_state_proof.c` | public API | `cogmaster_state_save/load`, `get_frame` | ✓ WIRED | Matrix drives only public state calls. |
| `tests/fuzz/fuzz_state.c` | `cogmaster__state_seal` | patch-mode reseal | ✓ WIRED | Reseal precedes every patched load. |
| `cmake/WlaDx.cmake` | `scripts/fetch-pin.sh` | execute_process | ✓ WIRED | Single bounded path; policy tests pass. |

### Data-Flow Trace (Level 4)

| Artifact | Data Variable | Source | Produces Real Data | Status |
| -------- | ------------- | ------ | ------------------ | ------ |
| `cogmaster_state_size` | state size | visitor SIZE over fields | ✓ real (293,510 measured) | ✓ FLOWING |
| `cogmaster_get_system_ram` | `m->ram` | inline 8 KiB array | ✓ real | ✓ FLOWING |
| fork/matrix hashes | crop + PCM | public save/load + drains | ✓ real | ✓ FLOWING |
| `cost_case` | bytes/time/Ir | hosted Cachegrind job | ✓ real at 293,510 in run 48484622447 | ✓ FLOWING (record stale) |

### Behavioral Spot-Checks

| Behavior | Command | Result | Status |
| -------- | ------- | ------ | ------ |
| Core state cases (roundtrip, refuses, fault table, trace, battery, coverage, resave, rewind, run-ahead) | `ctest --test-dir build/ci -R '^(core\.state\.(...))$'` | 13/13 passed | ✓ PASS |
| Layout matrix + 600-frame fork | `ctest --test-dir build/ci -R '^(core\.state\.(layout_matrix\|fork))$'` | 2/2 passed (10.75 s, 10.58 s) | ✓ PASS |
| ABI/docs/policy/fuzz | `ctest ... -R '^(abi\.api_(version|version\.self_test|v15)\|docs\.api_names\|policy\.firmware_scan\.(ar_library\|ar_absent\|ar_digest)\|policy\.(wla_fetch\|pins)\..*\|fuzz\.regress\.state\|docs\.budgets)$'` | 14/14 passed | ✓ PASS |
| Full ci workflow | `cmake --workflow --preset ci` | exit 0 (754 ci + 5 release) | ✓ PASS |
| Hygiene workflow | `cmake --workflow --preset hygiene` | **exit 8**, `hygiene.format` failed at `tests/fuzz/fuzz_state.c:215` | ✗ FAIL |
| Exact size pin | `build/ci/tests/cogmaster-test-state-proof core.state.cost . save 10` | `state_cost bytes=293510` | ✓ PASS |
| Hosted cost read, final head | run 48484622447, job 148940372216 | `state_cost bytes=293510 save_us=531416 load_us=658191 save_ir=4441116 load_ir=5334260` | ✓ PASS (unrecorded) |
| Hosted PR head overall | run 48484622447 (head 715216b) | still in progress; hygiene job failed; perf/title/changes/asan/nofp/build/retroarch/wasm32 passed | ✗ FAIL |

### Probe Execution

N/A — no phase-declared `probe-*.sh` scripts and no migration/tooling probe requirement.

### Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
| ----------- | ----------- | ----------- | ------ | -------- |
| STATE-03 | 18-03 | Recorded layout matrix picks the smallest exact layout | ✓ SATISFIED | `core.state.layout_matrix` passed; S1/B/S4/D controls fail where required; G passes. |
| STATE-04 | 18-04, 18-05 | Chained checksum; tampered frame/ticks and bad fault frame refused | ✓ SATISFIED | `core.state.round_trip`, `rejects_header`, `fault_table` passed. |
| STATE-05 | 18-03, 18-05 | `bus.vdp_at` removed; fault record validated against the pair table | ✓ SATISFIED | No `vdp_at` in tree; `core.state.fault_table` passed. |
| STATE-06 | 18-05, 18-06 | Load clears trace; docs state drain contract; draining-host fork equal | ✓ SATISFIED (traceability stale) | `src/state.c:520-527`, `docs/audio.md:153-161`, `core.state.trace_cleared` passed. **REQUIREMENTS.md still marks STATE-06 unchecked/Pending** — see WARNING 1. |
| STATE-07 | 18-04 | `api_version` informational; distinct SIZE/VERSION/CORRUPT | ✓ SATISFIED | Header pass before CRC; format-17 refusal test passed. |
| STATE-08 | 18-05 | Generation out of blob, only grows on changed span; flush writes new bytes | ✓ SATISFIED | `core.state.battery_flush` passed; `docs/saves.md` updated. |
| STATE-09 | 18-01, 18-04, 18-09 | API 15 size/save/load, no allocation, tail untouched, refused byte-identical | ✓ SATISFIED | `core.state.public_roundtrip`, `abi.api_v15`, `docs.budgets`/`docs.api_names` passed. |
| STATE-10 | 18-01 | Stable writable system-RAM pointer | ✓ SATISFIED | `core.state.system_ram_persist` passed. |
| STATE-11 | 18-06 | Fork every frame, resave byte-equal | ✓ SATISFIED | `core.state.fork`, `core.state.resave_equal` passed. |
| STATE-12 | 18-06 | Byte coverage + allowlist + per-device omission controls | ✓ SATISFIED | `core.state.coverage` passed; each control poisons the fresh field and fails if APPLY does not overwrite it. |
| STATE-13 | 18-07, 18-09 | Rewind + run-ahead in process; hosted cost read recorded | ⚠️ PARTIAL | Rewind/runahead passed; recorded cost read is stale (293,538 vs 293,510) and the final run is not green (gap 2). |
| STATE-14 | 18-08 | `fuzz.state` patch/raw, replay in ci, report-only libFuzzer | ✓ SATISFIED | `fuzz.regress.state` passed; inventory rows present. |
| STATE-15 | 18-04, 18-09 | Format 18 + behaviour 19 recorded; shipped pins unchanged; format-17 refused | ✓ SATISFIED (hash job on final head pending) | Pair recorded once; format-17 refusal test passed. Base-vs-head hash equality is part of the missing green final-head run (gap 1). |
| TUNE-18 | 18-01 | True offset comment; legacy overflow refused with control | ✓ SATISFIED | Comment corrected; `core.state.legacy_sprite_bounds` passed. |
| TUNE-19 | 18-02 | Bounded downloads with stall and permanent-failure tests | ✓ SATISFIED | `policy.wla_fetch.*`, `policy.pins.*` passed. |
| TUNE-20 | 18-02 | ar-magic firmware-scan skip with both controls | ✓ SATISFIED | Three `policy.firmware_scan.ar_*` tests passed. |

### Test Quality Audit

| Test File | Linked Reqs | Active | Skipped | Circular | Assertion Level | Verdict |
| --------- | ----------- | ------ | ------- | -------- | --------------- | ------- |
| `tests/core/test_state_proof.c` | STATE-03, 05, 06, 08, 11, 12, 13 | all | 0 | none | behavioral (hash + byte compare) | PASS; omission-control strength gap |
| `tests/core/test_state.c` | STATE-04, 05, 07, 09, 10, 15, TUNE-18 | all | 0 | none | behavioral (status + byte-identical) | PASS |
| `tests/fuzz/fuzz_state.c` | STATE-14 | all | 0 | none | behavioral (oracles) | PASS functionally; formatting fails |
| `tests/api/v15.c` | STATE-09 | all | 0 | none | value/existence | PASS |

**Disabled tests on requirements:** 0.
**Circular patterns detected:** 0.
**Insufficient assertions:** 0.

### Decision Coverage

No trackable decisions in CONTEXT.md (the decision gate reports `total: 0`, `skipped: true`). The prose decisions in 18-CONTEXT.md were checked manually against the code and every one is honoured.

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
| ---- | ---- | ------- | -------- | ------ |
| `tests/fuzz/fuzz_state.c` | 215 | clang-format violation | 🛑 BLOCKER | `hygiene.format` fails; hosted hygiene job red; release cannot proceed. |
| `tests/core/tests.cmake` | 102-105 | `core.state.trace_cleared` carries the battery-flush fault sentence | ⚠️ WARNING | AGENTS.md rule 7: the comment names a fault the test does not prevent; WR-05 disposition claimed this fixed. |
| `.planning/REQUIREMENTS.md` | 18, 85 | STATE-06 unchecked/Pending | ⚠️ WARNING | Implementation and tests satisfy STATE-06; the traceability table is stale. |

Debt-marker gate: no `TBD`/`FIXME`/`XXX` in any phase-modified file.

### Human Verification Required

None. Every acceptance criterion is covered by a command that ran here; the remaining defects are deterministic and agent-fixable.

### Gaps Summary

The functional core is in place and proven: layout G, the chained checksum and three refusal statuses, the fault table, trace clearing, the generation rule, the four API-15 calls, the system-RAM accessor, the 600-frame fork, byte coverage, the rewind/run-ahead loops and `fuzz.state` all pass locally, and the full `ci` workflow exits 0. Two phase-completion claims do not hold on the final head:

1. **The final head is not green.** `cmake --workflow --preset hygiene` exits 8 on `tests/fuzz/fuzz_state.c:215` (introduced by the IN-05 review fix), and the hosted run on the PR head (48484622447) reports a failed hygiene job. The last green hosted run (48478975403) predates every review-fix commit.
2. **The recorded hosted cost read is stale.** It cites `state_cost bytes=293538` on run 48478975403, but the WR-01 fix re-pinned the exact size at 293,510. A correct hosted read exists on run 48484622447 (`bytes=293510 save_ir=4441116 load_ir=5334260`) but is not recorded and that run is not green.

These are small, deterministic fixes: wrap one line, strengthen one test, re-record the cost evidence, and obtain one green hosted run on the final head. No core format change is required.

---

_Verified: 2026-12-10T06:12:58Z_
_Verifier: Claude (gsd-verifier)_
