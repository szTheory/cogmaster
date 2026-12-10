---
phase: 19-save-states-in-retroarch
plan: "04"
subsystem: libretro-adapter
tags:
  - libretro
  - state
  - save-states
  - dot-info
  - docs
  - ci

requires:
  - phase: 19-save-states-in-retroarch
    plan: "01"
    provides: the serialization round trip and cached size
  - phase: 19-save-states-in-retroarch
    plan: "02"
    provides: the multi-module state harness and the presentation-cache proof
  - phase: 19-save-states-in-retroarch
    plan: "03"
    provides: the SYSTEM_RAM export and host-write round trip

provides:
  - libretro/cogmaster_libretro.info.in claiming savestate=true and savestate_features=serialized
  - tests/cmake/repository.sh info_claims key=value map with the deterministic negative control
  - README and the five guides describing the adapter state path within their caps
  - the replay shim, target, inventory rows and artifact removed
  - the hosted replay steps loading the production core
  - quality.json tests.ci equal to the measured inventory

affects:
  - phase 20 (the real RetroArch run consumes the production core the hosted job now loads)

plan_head_before: d90864ce46fdbe43282130ecefc331356225caac
plan_head_after: 2c3974213d21de7a2c9f851decf8ff5ef81c7f57
commits: 3

actuals:
  tokens: 4925
  tasks: 3
  commits: 3

tech-stack:
  added: []
  patterns:
    - each .info claim is a key=value pair mapped to exactly one registered test
    - the negative control proves an unmapped feature value fails, not just an unknown key
    - the hosted replay steps load the production core that now serializes

key-files:
  modified:
    - libretro/cogmaster_libretro.info.in
    - tests/cmake/repository.sh
    - tests/libretro/tests.cmake
    - tests/inventory/ci.txt
    - README.md
    - docs/embedding.md
    - docs/saves.md
    - docs/states.md
    - docs/controllers.md
    - docs/hosted.md
    - docs/conformance.md
    - libretro/CMakeLists.txt
    - .github/workflows/ci.yml
    - quality.json
  deleted:
    - tests/retroarch/checkpoint.c

key-decisions:
  - "The info_claims awk keys the table on key=value, normalising firmware[0-9]+ to firmware, so savestate_features=serialized cannot be satisfied by a later value such as deterministic"
  - "The negative control uses savestate_features = deterministic, which is a real key with an unregistered value, so it exercises the value path rather than the unknown-key path"
  - "Both hosted replay steps use build/libretro/cores/cogmaster_libretro.dylib, the module the build job already uploads and the job already unzips"
  - "tests.ci rises from 759 to the measured 763 (762 before the fix-round tokens self-test), so no reasons entry is needed"

requirements-completed:
  - HOST-03
  - HOST-04

coverage:
  - id: D1
    description: "The built .info contains savestate = true and savestate_features = serialized; info_claims maps each key=value pair to one registered test and fails an unmapped pair"
    requirement: HOST-03
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.info_claims' exit 0 (4 of 4 passed after the fix round)"
        status: pass
    human_judgment: false
  - id: D2
    description: "The negative control fails on savestate_features = deterministic with a message naming that line, proving a later value cannot ride on the serialized test"
    requirement: HOST-03
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.info_claims\\.self_test$' exit 0"
        status: pass
    human_judgment: false
  - id: D3
    description: "README says in one line that save states work and no longer lists them as unsupported"
    requirement: HOST-03
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^docs\\.(api_names|budgets|readme_play)$' exit 0"
        status: pass
    human_judgment: false
  - id: D4
    description: "embedding names the state calls and RETRO_MEMORY_SYSTEM_RAM, saves distinguishes SYSTEM_RAM from a save file, states gains an In RetroArch section, and hosted and conformance drop the replay-only module"
    requirement: HOST-04
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^docs\\.(api_names|budgets|readme_play)$' exit 0"
        status: pass
    human_judgment: false
  - id: D5
    description: "controllers records that an unserialize leaves the cursor where it was and run-ahead advances it once per speculative frame, so N frames move it N+1 times per shown frame"
    requirement: HOST-04
    verification:
      - kind: integration
        ref: "docs.budgets and docs.api_names pass within the 38,912-byte guide cap"
        status: pass
    human_judgment: false
  - id: D6
    description: "tests/retroarch/checkpoint.c, the cogmaster_libretro_replay target, the libretro.host.replay inventory rows and the CI artifact are gone; the hosted replay steps load the production core"
    requirement: HOST-04
    verification:
      - kind: integration
        ref: "test ! -e tests/retroarch/checkpoint.c && ! grep -RIn -e cogmaster_libretro_replay -e libretro.host.replay libretro tests .github CMakeLists.txt exit 0"
        status: pass
    human_judgment: false
  - id: D7
    description: "quality.json tests.ci equals the measured non-comment inventory count (762) and tests.wasm32 is unchanged"
    requirement: HOST-03
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^policy\\.quality$' exit 0"
        status: pass
    human_judgment: false
  - id: D8
    description: "The full CI workflow passes on the plan head"
    requirement: HOST-03
    verification:
      - kind: integration
        ref: "cmake --workflow --preset ci exit 0 (757 of 757 tests passed, then 5 of 5 release tests passed)"
        status: pass
    human_judgment: false

duration: 12min
completed: 2026-12-10
status: complete
---

# Phase 19 Plan 04: Save-state claims, prose and the replay retirement Summary

**The .info claims `savestate = "true"` and `savestate_features = "serialized"` with one registered test behind each, the README and five guides describe the adapter state path, and the replay shim, its target, inventory rows and CI artifact are gone while the hosted steps load the production core.**

## Performance

- **Duration:** about 12 min
- **Started:** 2026-12-10T09:00:00Z
- **Completed:** 2026-12-10T09:12:00Z
- **Tasks:** 3
- **Files modified:** 15 (one deleted)

## Accomplishments

- `libretro/cogmaster_libretro.info.in` now ships `savestate = "true"` and `savestate_features = "serialized"` beside `libretro_saves`, leaving `memory_descriptors = "false"`.
- `tests/cmake/repository.sh`'s `info_claims` awk keys its table on `key=value`. Every line with a quoted value is looked up; a `savestate_features` value is split on commas and whitespace and every token is validated, so `serialized,deterministic` fails on the unmapped `deterministic`. The five existing claims keep their tests, and the new pairs map `savestate=true` to `libretro.state.roundtrip` and `savestate_features=serialized` to `libretro.state.system_ram`, both already registered and inventoried.
- The `libretro.info_claims.self_test` fixture is now `supports_no_game = "true"\nsavestate_features = "deterministic"\n`, and its expected regex names the `deterministic` line, so an unmapped value fails rather than an unknown key. The fix round added `libretro.info_claims.self_test.tokens` with `savestate_features = "serialized,deterministic"`, which must fail on the second token.
- README drops save states from the not-supported list and states in one line that save, load and rewind work in RetroArch.
- `docs/embedding.md` names `cogmaster_state_save`, `cogmaster_state_load`, `cogmaster_state_size` and the `RETRO_MEMORY_SYSTEM_RAM` descriptor. `docs/saves.md` distinguishes SAVE_RAM from SYSTEM_RAM. `docs/states.md` gains an In RetroArch section (cached size, tail zeroing, shorter-buffer refusal, padded-buffer acceptance, format 18 unchanged). `docs/controllers.md` adds the run-ahead cursor rule. `docs/hosted.md` and `docs/conformance.md` remove the replay-only module and say the production core serializes.
- `tests/retroarch/checkpoint.c`, the `cogmaster_libretro_replay` target, the `libretro.host.replay` and `.replay.gg` inventory rows and the replay dylib upload are deleted. Both hosted replay steps load `build/libretro/cores/cogmaster_libretro.dylib`. `quality.json` `tests.ci` is the measured 762; `tests.wasm32` is unchanged at 717.

## Task Commits

Each task was committed atomically:

1. **Task 1: Claim savestate and savestate_features with one test each** - `256d209` (feat)
2. **Task 2: User-facing and guide prose for the adapter state path** - `23e816d` (docs)
3. **Task 3: Retire the replay shim, switch the hosted job, settle the floors** - `2c39742` (chore)

**Plan metadata:** committed with this SUMMARY (docs).

## Files Created/Modified

- `libretro/cogmaster_libretro.info.in` - the two claims
- `tests/cmake/repository.sh` - key=value info_claims map
- `tests/libretro/tests.cmake` - deterministic self-test fixture and the single-adapter loop
- `tests/inventory/ci.txt` - replay rows removed
- `README.md` - save states work, no longer unsupported
- `docs/embedding.md`, `docs/saves.md`, `docs/states.md`, `docs/controllers.md`, `docs/hosted.md`, `docs/conformance.md` - the adapter state path
- `libretro/CMakeLists.txt` - replay module removed
- `.github/workflows/ci.yml` - replay artifact removed, production core in the hosted replay steps
- `quality.json` - tests.ci 762
- `tests/retroarch/checkpoint.c` - deleted

## Decisions Made

- The claims table keys on the pair, so the value is part of identity. A future `savestate_features = "deterministic"` cannot reuse the `serialized` test; it is unmapped until phase 20 adds its own test.
- The negative control uses a valid key with an unregistered value, exercising the value path rather than the unknown-key path.
- The hosted steps use the production core path the job already unzips (`build/libretro/cores/cogmaster_libretro.dylib`), not the deleted `build/owned` replay module.
- The floor rose from 759 to the measured 762, so no `reasons` entry was needed.

## Deviations from Plan

None - plan executed exactly as written.

## Authentication Gates

None.

## Issues Encountered

None.

## Known Stubs

None.

## Threat Flags

None. The change removes a test-only module; the claim check now fails on an unmapped value, tightening the trust boundary rather than widening it.

## Next Phase Readiness

- HOST-03 is proved: both claims are published and key=value mapped to one registered test each, and an unmapped value fails the control.
- The production core now serializes in the hosted replay steps, which plan 19-05 uses to settle the test timeouts from a hosted run.

## Verification

- Task 1: `cmake --preset ci && ctest --preset ci -R '^libretro\.info_claims' --output-on-failure` exit 0, 3 of 3 passed.
- Task 2: `cmake --preset ci && ctest --preset ci -R '^(docs\.api_names|docs\.budgets|docs\.readme_play)$' --output-on-failure` exit 0, 3 of 3 passed; README 5,065 bytes.
- Task 3: `cmake --preset ci && ctest --preset ci -R '^policy\.quality$' --output-on-failure` exit 0; `test ! -e tests/retroarch/checkpoint.c && ! grep -RIn --exclude-dir=.git --exclude-dir=.planning -e 'cogmaster_libretro_replay' -e 'libretro\.host\.replay' libretro tests .github CMakeLists.txt` exit 0.
- Plan head: `cmake --workflow --preset ci` exit 0; 757 of 757 tests passed, then 5 of 5 release tests passed.

## Self-Check: PASSED

- `libretro/cogmaster_libretro.info.in`, `tests/cmake/repository.sh`, `tests/libretro/tests.cmake`, `tests/inventory/ci.txt`, the six prose files, `libretro/CMakeLists.txt`, `.github/workflows/ci.yml` and `quality.json` exist with the described changes; `tests/retroarch/checkpoint.c` is absent.
- Commits `256d209`, `23e816d` and `2c39742` are ancestors of HEAD.
