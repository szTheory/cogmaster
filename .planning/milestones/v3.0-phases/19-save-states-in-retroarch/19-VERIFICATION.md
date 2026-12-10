---
phase: 19-save-states-in-retroarch
verified: 2026-12-10T09:37:37Z
status: passed
score: 21/21 must-haves verified
covered_files: [".github/workflows/ci.yml", ".planning/phases/19-save-states-in-retroarch/19-01-PLAN.md", ".planning/phases/19-save-states-in-retroarch/19-01-SUMMARY.md", ".planning/phases/19-save-states-in-retroarch/19-02-PLAN.md", ".planning/phases/19-save-states-in-retroarch/19-02-SUMMARY.md", ".planning/phases/19-save-states-in-retroarch/19-03-PLAN.md", ".planning/phases/19-save-states-in-retroarch/19-03-SUMMARY.md", ".planning/phases/19-save-states-in-retroarch/19-04-PLAN.md", ".planning/phases/19-save-states-in-retroarch/19-04-SUMMARY.md", ".planning/phases/19-save-states-in-retroarch/19-05-PLAN.md", ".planning/phases/19-save-states-in-retroarch/19-05-SUMMARY.md", "README.md", "docs/conformance.md", "docs/controllers.md", "docs/embedding.md", "docs/hosted.md", "docs/saves.md", "docs/states.md", "libretro/CMakeLists.txt", "libretro/cogmaster_libretro.info.in", "libretro/libretro.c", "quality.json", "tests/cmake/repository.sh", "tests/inventory/ci.txt", "tests/libretro/battery.h", "tests/libretro/host.c", "tests/libretro/state.h", "tests/libretro/tests.cmake"]
covered_digest: "v4:sha256:b28368ca77f8b6a6395243de5be4d51608cdbf4572b5932a6a5cb52c7f71567a"
behavior_unverified: 0
overrides_applied: 0
re_verification:
  previous_status: gaps_found
  previous_score: 19/21
  gaps_closed:
    - "quality.json floors equal the measured tests/inventory/ci.txt and tests/inventory/wasm32.txt non-comment counts on the final head"
    - "A hosted CI run on the final phase head is green, and the evidence is its command, exit status and run URL"
  gaps_remaining: []
  regressions: []
---

# Phase 19: Save states in RetroArch Verification Report

**Phase Goal:** A player can save and load a state and rewind in RetroArch, and an achievements host can read the system RAM, because the libretro core serializes through the public API at a size that never changes from load to unload, exports `RETRO_MEMORY_SYSTEM_RAM` from the Phase 18 accessor, and claims only what a test backs.
**Verified:** 2026-12-10T09:37:37Z
**Status:** passed
**Re-verification:** Yes — after gap closure

## Goal Achievement

The phase goal is observably achieved on the current head. Both prior bookkeeping gaps are closed: `quality.json` now measures 763 ci / 717 wasm32 against floors of 763 / 717, and hosted run 48511202080 on the code head `d8e0de2` is green on every job (the docs-only head `b150ef2` has its own green run 48514201394). The adapter, the SYSTEM_RAM export, the `.info` claims, the docs and the removed replay shim were re-checked against the source; no implementation or test behaviour changed since the prior report.

### Observable Truths

| #   | Truth | Status | Evidence |
| --- | ----- | ------ | -------- |
| 1 | Size is 0 before a load and the core's `cogmaster_state_size` after it, unchanged through 60 frames, an unserialize and both resets | ✓ VERIFIED | `libretro/libretro.c:58,199,663-666,802-809`; `tests/libretro/state.h:107,135,175-191`; `libretro.state.roundtrip{,.rgb565,.gg}` registered and green on hosted run 48511202080 |
| 2 | `retro_serialize` writes exactly the cached size, zeroes the tail after success, refuses NULL/zero/short, and two saves compare equal | ✓ VERIFIED | `libretro/libretro.c:668-678`; `tests/libretro/state.h:152-172` |
| 3 | `retro_unserialize` refuses NULL/zero/short, accepts a longer buffer, loads exactly the cached size, and the loaded continuation equals the straight run's frame and audio hashes | ✓ VERIFIED | `libretro/libretro.c:680-686`; `tests/libretro/state.h:155-157,190,193-231` |
| 4 | `src/state.c`, `src/state.h` and `include/cogmaster.h` are byte-identical to `origin/main` | ✓ VERIFIED | `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` exit 0 on `b150ef2` |
| 5 | The default host branch asserts a nonzero size and a real save/load on xrgb8888, rgb565 and Game Gear | ✓ VERIFIED | `tests/libretro/host.c:881-894`; `libretro.host.{xrgb8888,rgb565,gg}` green on hosted run 48511202080 |
| 6 | The cached size is equal after 60 frames, an unserialize and both frontend reset kinds on all three modules | ✓ VERIFIED | `tests/libretro/state.h:173-191`; three roundtrip tests green hosted |
| 7 | A state saved at frame 30 loaded into a differently advanced session continues with equal frame and audio hashes on all three modules | ✓ VERIFIED | `tests/libretro/state.h:193-231`; three roundtrip tests green hosted |
| 8 | An unserialize leaves the presentation caches alone; a cache reset at load changes the first compared 3-D frame | ✓ VERIFIED | `retro_unserialize` touches no cache (`libretro/libretro.c:680-686`); `tests/libretro/state.h:294-405` (positive, negative control, Light Phaser); scope for `last_eye`-only honestly stated at `state.h:20-24,361-364` |
| 9 | `RETRO_MEMORY_SYSTEM_RAM` is NULL/0 before load and after unload, and 8192 bytes through `cogmaster_get_system_ram` after load | ✓ VERIFIED | `libretro/libretro.c:886-916`; `tests/libretro/state.h:431-432,454-461,500-508,521-523` |
| 10 | The SYSTEM_RAM pointer and length stay equal across frames and a state load, the adapter never caches the pointer, and a reload yields a fresh non-NULL 8192-byte span | ✓ VERIFIED | `libretro/libretro.c:877-896` (fetched per call, no store); `tests/libretro/state.h:477-496,503-512` |
| 11 | A host write at RAM offset 0x1F00 survives serialize, a host zeroing, and unserialize with pointer and length intact | ✓ VERIFIED | `tests/libretro/state.h:482-496` |
| 12 | `RETRO_MEMORY_SAVE_RAM` keeps the battery path and every other id returns NULL/0 | ✓ VERIFIED | `libretro/libretro.c:898-916`; `tests/libretro/state.h:514-519`; battery tests green hosted |
| 13 | The default branch and the battery tests require SYSTEM_RAM 8192 and non-NULL after a load | ✓ VERIFIED | `tests/libretro/host.c:897-898`; `tests/libretro/battery.h:54-55` |
| 14 | The built `.info` claims `savestate = "true"` and `savestate_features = "serialized"`, key=value mapped one test each | ✓ VERIFIED | `libretro/cogmaster_libretro.info.in:19-20`; `tests/cmake/repository.sh:89-92`; all four `libretro.info_claims*` tests green hosted |
| 15 | The claims negative control fails on `savestate_features = "deterministic"` (and on a multi-token value) and the inventory stays exact-match and sorted | ✓ VERIFIED | `tests/libretro/tests.cmake:379-407`; `libretro.info_claims.self_test{,.tokens}` pass; `LC_ALL=C sort -c tests/inventory/ci.txt` exits 0 |
| 16 | README says save states work and the guides state the adapter, SYSTEM_RAM, run-ahead and hosted facts | ✓ VERIFIED | `README.md:7`; `docs/states.md:55-61`; `docs/embedding.md:42-44`; `docs/saves.md:60`; `docs/controllers.md:142-146`; `docs/hosted.md:20,39`; `docs/conformance.md:500-505`; docs tests green hosted |
| 17 | The replay shim, its target, inventory rows and artifact are gone and the hosted replay steps load the production core | ✓ VERIFIED | no `cogmaster_libretro_replay`/`libretro.host.replay`/`checkpoint.c` reference; `tests/retroarch/checkpoint.c` absent; `ci.yml:416,455,480` load `cogmaster_libretro.dylib` |
| 18 | Every `libretro.state.*` timeout is at least twice the slowest hosted lane (10 s floor) and names the run ID | ✓ VERIFIED | `tests/libretro/tests.cmake:335-361` (60 s; 2 x 1.00 s / 0.52 s / 0.05 s; run 48502420947) |
| 19 | `cmake --workflow --preset ci` exits 0 on the phase head | ✓ VERIFIED | hosted run 48511202080 on `d8e0de2` green on all 20 jobs incl. `CI required`; prior local full-workflow exit 0, and the only later changes are `quality.json` (floor) and a docs-only summary commit |
| 20 | `quality.json` floors equal the measured ci/wasm32 inventory counts on the final head | ✓ VERIFIED | `quality.json:17-18` = 763 / 717; measured 763 / 717; `cmake -DQUALITY=quality.json "-DMEASURED=tests.ci=lines:tests/inventory/ci.txt;tests.wasm32=lines:tests/inventory/wasm32.txt" -P tests/cmake/quality.cmake` prints both equal, exit 0 |
| 21 | A hosted CI run on the final phase head is green, recorded as a command, exit status and run URL | ✓ VERIFIED | run 48511202080 on code head `d8e0de2` success, every job `success`; docs-only head `b150ef2` run 48514201394 success; recorded with URLs and `plan_head_after: d8e0de2` in `19-05-SUMMARY.md` |

**Score:** 21/21 truths verified (0 present, behavior-unverified)

### Deferred Items

None. HOST-05/HOST-06 (real RetroArch run, deterministic claim) are Phase 20 scope by REQUIREMENTS.md, not failed Phase 19 truths.

### Required Artifacts

| Artifact | Expected | Status | Details |
| -------- | -------- | ------ | ------- |
| `libretro/libretro.c` | cached size, real serialize/unserialize, SYSTEM_RAM helper | ✓ VERIFIED | lines 58, 199, 663-686, 805-809, 886-916 |
| `tests/libretro/state.h` | roundtrip, presentation and system_ram cases | ✓ VERIFIED | 544 lines; no literal state size; green hosted |
| `tests/libretro/host.c` | state dispatch and real default-branch assertions | ✓ VERIFIED | lines 766-774, 881-898 |
| `tests/libretro/battery.h` | real SYSTEM_RAM export assertion | ✓ VERIFIED | lines 54-55 |
| `tests/libretro/tests.cmake` | five state registrations, fault and timeout comments, claims self-tests | ✓ VERIFIED | lines 335-407 |
| `tests/inventory/ci.txt` | five state rows plus tokens self-test, sorted | ✓ VERIFIED | lines 379, 390-394; sort check exits 0 |
| `libretro/cogmaster_libretro.info.in` | two claims | ✓ VERIFIED | lines 19-20 |
| `tests/cmake/repository.sh` | key=value claim map with token validation | ✓ VERIFIED | lines 89-92 |
| `quality.json` | floors equal to measured inventories | ✓ VERIFIED | `tests.ci` 763 = measured 763; `tests.wasm32` 717 = measured 717 |
| `tests/retroarch/checkpoint.c` | removed | ✓ VERIFIED | absent |
| `.github/workflows/ci.yml` | replay artifact gone, production core in replay steps | ✓ VERIFIED | lines 252, 416, 455, 480 |
| `README.md` and six guides | prose within caps | ✓ VERIFIED | docs.budgets/docs.api_names green hosted; README 5,065 bytes |

### Key Link Verification

| From | To | Via | Status | Details |
| ---- | -- | --- | ------ | ------- |
| `retro_serialize_size` | cached `serialize_size` | return static set from `cogmaster_state_size` after load | ✓ WIRED | `libretro.c:663-666,805-809` |
| `retro_serialize` | `cogmaster_state_save` | exact cached size | ✓ WIRED | `libretro.c:673` |
| `retro_unserialize` | `cogmaster_state_load` | exact cached size | ✓ WIRED | `libretro.c:685` |
| memory callbacks | `lr_system_ram` | helper over `cogmaster_get_system_ram` | ✓ WIRED | `libretro.c:898-916` |
| `savestate=true` | `libretro.state.roundtrip` | key=value map + inventory | ✓ WIRED | `repository.sh:89-92` |
| `savestate_features=serialized` | `libretro.state.system_ram` | key=value map + inventory | ✓ WIRED | `repository.sh:89-92` |
| hosted replay `-DCORE` | production module | `cogmaster_libretro.dylib` | ✓ WIRED | `ci.yml:416,455,480` |

### Behavioral Spot-Checks

| Behavior | Command | Result | Status |
| -------- | ------- | ------ | ------ |
| Quality floors (both inventories) | `cmake -DQUALITY=quality.json "-DMEASURED=tests.ci=lines:tests/inventory/ci.txt;tests.wasm32=lines:tests/inventory/wasm32.txt" -P tests/cmake/quality.cmake` | `tests.ci measured=763 floor=763`; `tests.wasm32 measured=717 floor=717`; exit 0 | ✓ PASS |
| Inventory exact-match/sorted | `LC_ALL=C sort -c tests/inventory/ci.txt` | exit 0 | ✓ PASS |
| Core unchanged | `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` | exit 0 | ✓ PASS |
| Prohibited literals | `grep -n 'SET_SERIALIZATION_QUIRKS\|293510\|293,510' libretro/libretro.c` | no match (exit 1) | ✓ PASS |
| Full suite on the code head | hosted run 48511202080 on `d8e0de2` | all 20 jobs incl. `CI required`, `be32`, `wasm32`, `retroarch`, `hygiene` success | ✓ PASS |
| Current docs-only head | hosted run 48514201394 on `b150ef2` | all jobs success | ✓ PASS |

### Probe Execution

No phase-declared probe scripts (`scripts/*/tests/probe-*.sh`) exist for this phase; Step 7c not applicable.

### Requirements Coverage

| Requirement | Source Plan | Description | Status | Evidence |
| ----------- | ---------- | ----------- | ------ | -------- |
| HOST-01 | 19-01, 19-02, 19-05 | serialize/unserialize with a cached constant size; tail zeroed, short refused; size-zero stubs replaced by real tests | ✓ SATISFIED | `libretro.c:663-686,805-809`; `state.h` roundtrip; hosted run green |
| HOST-02 | 19-03, 19-05 | `RETRO_MEMORY_SYSTEM_RAM` from the accessor, null/zero before load, host write round-trips | ✓ SATISFIED | `libretro.c:886-916`; `state.h:414-529`; `libretro.state.system_ram` green hosted |
| HOST-03 | 19-04, 19-05 | `.info` claims both keys, repository check maps `savestate_features`, claim with no test fails, README line | ✓ SATISFIED | `info.in:19-20`; `repository.sh:89-92`; four claims tests green hosted; `README.md:7` |
| HOST-04 | 19-02, 19-04, 19-05 | presentation caches untouched by unserialize, run-ahead doc sentence, hash-only tests | ✓ SATISFIED | `retro_unserialize` no cache writes; `state.h:294-405`; `docs/controllers.md:142-146` |

All four Phase 19 requirement IDs are satisfied and accounted for; no orphaned IDs (REQUIREMENTS.md maps HOST-05/HOST-06 to Phase 20).

### Anti-Patterns Found

| File | Line | Pattern | Severity | Impact |
| ---- | ---- | ------- | -------- | ------ |
| `.planning/phases/19-save-states-in-retroarch/19-05-SUMMARY.md` | 30, 84, 88, 134, 143, 150, 160, 189, 192, 198, 199 | residual `762`/`a036c80` narration in the `provides` block, E3 coverage entry, decisions, files and self-check, while the frontmatter, headline and E1/E2 refs now name `d8e0de2`/763/run 48511202080 | ℹ️ Info | The authoritative evidence fields are fresh; the leftover prose is internally inconsistent but is not a must-have artifact and does not affect the phase goal or the green head. A one-line docs cleanup would remove the contradiction. |
| `tests/libretro/tests.cmake` | 337-361 | timeout comments name the run ID, not a URL | ℹ️ Info | Plan requires a run ID; the ID is unambiguous. |

No `TBD`/`FIXME`/`XXX` markers in any implementation file changed by this phase.

### Human Verification Required

None. The phase is automation-first; the real RetroArch save/load/rewind run is HOST-05 (Phase 20), explicitly deferred.

### Gaps Summary

None. The two prior gaps are closed: `quality.json` floors (763/717) equal the measured inventories and `quality.cmake` exits 0, and hosted run 48511202080 on the final code head `d8e0de2` is green on every job, with a further green run 48514201394 on the docs-only head `b150ef2`. The adapter serializes through the public API at a cached size, exports the Phase 18 system-RAM accessor, leaves the presentation caches alone, and each `.info` claim maps to a test that the hosted lanes run.

---

_Verified: 2026-12-10T09:37:37Z_
_Verifier: Claude (gsd-verifier)_
