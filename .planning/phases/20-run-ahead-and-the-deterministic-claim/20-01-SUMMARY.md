---
phase: 20-run-ahead-and-the-deterministic-claim
plan: "01"
subsystem: libretro-adapter
tags:
  - libretro
  - state
  - run-ahead
  - rewind
  - retroarch
  - evidence

requires:
  - phase: 19-save-states-in-retroarch
    plan: "01"
    provides: the cached serialize size and the padded-buffer load
  - phase: 19-save-states-in-retroarch
    plan: "02"
    provides: the presentation-cache load behaviour

provides:
  - the adapter's serialize, speculative run, restore, shown-run order proved in process for one and two instances
  - the cogmaster: unserialize len=/size= diagnostic that makes the frontend's length observable
  - libretro.state.runahead registered and inventoried, ci floor raised to 764
  - a recorded RetroArch 1.22.2 session for save/load, rewind, run-ahead and the savestate_features level matrix

affects:
  - plan 20-02 (the deterministic claim and docs use the observed level matrix and unserialize length)

plan_head_before: a649c3e2d2b3738d9f190e639fdbad7ae15453c9
plan_head_after: 026b89e85d8dfb7abbf754a4c2469316b9236297
commits: 2

actuals:
  tokens: 51000
  tasks: 3
  commits: 2

tech-stack:
  added: []
  patterns:
    - a second adapter instance is a byte-for-byte copy of the module file opened into its own handle
    - a speculative frame is counted through the digest's own delivered-frame counter, never the host callbacks
    - a real-host check with no recurring value is a command and an exit status, never a committed log

key-files:
  created:
    - tests/libretro/state.h (the runahead case and the second-instance callbacks)
  modified:
    - libretro/libretro.c
    - tests/libretro/host.c
    - tests/libretro/state.h
    - tests/libretro/tests.cmake
    - tests/inventory/ci.txt
    - quality.json

key-decisions:
  - "The single-instance run-ahead output is exactly run_ahead_frames ahead of the straight run: the recorded PCM equals the straight PCM advanced by 1602 stereo frames (2 x 801), cmp exit 0 over 185,836 bytes; the plan's byte-identical cmp premise holds only for second-instance mode"
  - "RetroArch 1.22.2 loads a core's .info (and enforces savestate_features) only when the core is inside libretro_directory, so every level and run-ahead run copied the module into <RA_DIR>/cores"
  - "RetroArch 1.22.2 logs no [Run-Ahead] enable line for a config-enabled run-ahead; positive evidence is the adapter's unserialize traffic, and the unsupported wording is absent in both run-ahead modes"
  - "Auto-load with --max-frames=1 captures a blank frame before the first restored frame is presented; FRAMES=2 shows the restored picture equal to straight frame 61"
  - "The rewind screenshot matches the contiguous straight frames 9 to 14 because boot_to_play is static after its last scroll; a blank or corrupt rewind picture would match none"

requirements-completed:
  - HOST-05

coverage:
  - id: C1
    description: "The adapter's single-instance save, speculative frame with drained audio, restore and shown frame deliver the straight run's picture and PCM, frame by frame, in the registered libretro.state.runahead test"
    requirement: HOST-05
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.state\\.runahead$' exit 0"
        status: pass
    human_judgment: false
  - id: C2
    description: "A second independently loaded adapter module restores the primary's state, runs the speculative frame, and the primary's shown frame and PCM equal the straight run"
    requirement: HOST-05
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^libretro\\.' exit 0 (47 of 47)"
        status: pass
    human_judgment: false
  - id: C3
    description: "A real RetroArch 1.22.2 auto-saves at frame 60 and auto-loads the state, and the restored picture equals frame 61 of a straight run"
    requirement: HOST-05
    verification:
      - kind: e2e
        ref: "./build/compare build/frames/p20-load.bmp build/frames/p20-straight61.bmp exit 0"
        status: pass
    human_judgment: false
  - id: C4
    description: "A real RetroArch rewind at savestate_features=serialized shows an emulated picture and the adapter's unserialize line proves rewind used the state path"
    requirement: HOST-05
    verification:
      - kind: e2e
        ref: "grep -c 'cogmaster: unserialize' build/ra-p20-rewind-in/retroarch.log -> 2; compare against straight frames 9-14 exit 0"
        status: pass
    human_judgment: false
  - id: C5
    description: "Real run-ahead in second-instance mode gives a byte-identical PCM payload and an identical picture to the straight run, and single-instance mode gives output exactly run_ahead_frames ahead"
    requirement: HOST-05
    verification:
      - kind: e2e
        ref: "cmp build/p20/runahead-second.pcm build/p20/straight.pcm exit 0; cmp runahead-single.pcm straight.pcm exit 1, then tail-aligned by 1602 stereo frames cmp exit 0"
        status: pass
    human_judgment: false
  - id: C6
    description: "The savestate_features level matrix in RetroArch 1.22.2 refuses rewind and run-ahead at basic, refuses run-ahead only at serialized, allows both at deterministic, and core_info_savestate_bypass makes serialized behave like deterministic"
    requirement: HOST-05
    verification:
      - kind: e2e
        ref: "level logs: basic rewind_unsupported=0 runahead_unsupported=0; serialized rewind_unsupported=1 runahead_unsupported=0; deterministic both=1; bypass2 both=1 with the key in the saved merged config"
        status: pass
    human_judgment: false
  - id: C7
    description: "The observed unserialize length equals the cached size on every frontend path, and the frozen core and public header are unchanged from origin/main"
    requirement: HOST-05
    verification:
      - kind: other
        ref: "grep -o 'cogmaster: unserialize len=293510 size=293510' in state, rewind, run-ahead, level and bypass logs; git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h exit 0"
        status: pass
    human_judgment: false

duration: about 40min
completed: 2026-12-10
status: complete
---

# Phase 20 Plan 01: Run-ahead Through the Adapter and the Real RetroArch Session Summary

- The adapter's save, one speculative frame with its audio drained, restore and shown-frame order is proved in process for one and two instances, and the real pinned RetroArch 1.22.2 shows the same picture and sound for save/load, rewind and both run-ahead modes, with the three `savestate_features` levels behaving as designed and every unserialize call logging `len=293510 size=293510`.

## Performance

- **Duration:** about 40 min, including the one-off RetroArch session
- **Started:** 2026-12-10
- **Completed:** 2026-12-10
- **Tasks:** 3
- **Commits:** 2 (code); this SUMMARY is the plan metadata commit
- **Files modified:** 6

## Accomplishments

- Added the `cogmaster: unserialize len=%zu size=%zu` line to `retro_unserialize`, emitted before the length refusal for any non-NULL buffer and nonzero cached size; it prints only the two integers.
- Added `libretro.state.runahead`: a 16-frame straight reference, then per frame save -> one speculative run counted through `st_delivered` (801 or 802 frames) -> restore (asserting the log line) -> shown frame whose RGB444 picture hash and PCM hash equal the reference.
- Added a second independently loaded module to `tests/libretro/host.c` (a byte-for-byte copy under `<module>.second`, its own `q_*` entry-point set, `second_open`/`second_close`, `run_second`) and extended the test so the speculative frame runs beside the primary while the primary's shown frame and PCM still match.
- Registered `libretro.state.runahead` and added its sorted inventory row; raised `quality.json` `tests.ci` to 764 (the measured non-comment inventory count).
- Ran the real RetroArch 1.22.2 session for save/load, rewind at `serialized`, run-ahead in single and second instance, the level matrix and the bypass probe; every check is a command and an exit status below.

## Task Commits

1. **Task 1: Single-instance run-ahead and the unserialize length line** - `dabf757` (feat)
2. **Task 2: Second-instance run-ahead with an independent module** - `026b89e` (feat)

## Files Created/Modified

- `libretro/libretro.c` - the unserialize length diagnostic
- `tests/libretro/state.h` - `st_delivered`, `run_one_counted`, `state_load_card`, `second_callbacks`, `run_second_counted`, `state_runahead`
- `tests/libretro/host.c` - the second module loader, `q_*` set, `resolve_second`, `second_open`, `second_close`, `run_second`, the state dispatch taking the module path
- `tests/libretro/tests.cmake` - the `libretro.state.runahead` registration
- `tests/inventory/ci.txt` - the sorted `libretro.state.runahead	libretro,portable` row
- `quality.json` - `tests.ci` 763 -> 764

## Verification

Task 1:

- `cmake --preset ci && cmake --build --preset ci --target cogmaster-test-libretro-host cogmaster_libretro && ctest --preset ci -R '^libretro\.state\.runahead$' --output-on-failure` -> exit 0 (1 of 1 passed).
- `grep -n 'unserialize len=%zu size=%zu' libretro/libretro.c` -> exit 0 (line 687).
- `grep -vc '^\s*#' tests/inventory/ci.txt` -> 764, matching `quality.json`.

Task 2:

- `cmake --preset ci && cmake --build --preset ci --target cogmaster-test-libretro-host cogmaster_libretro cogmaster_libretro_rgb565 cogmaster_libretro_gg && ctest --preset ci -R '^libretro\.' --output-on-failure` -> exit 0 (47 of 47 passed).

Task 3:

- `cmake --preset ci && cmake --build --preset ci --target cogmaster_libretro cogmaster-test-libretro-host cogmaster-run` -> exit 0; `build/ci/libretro/cogmaster_libretro.dylib` present.
- `/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' /Applications/RetroArch.app/Contents/Info.plist | grep -qx 1.22.2` -> exit 0.
- `test -f build/ra-p20-state/retroarch.log && grep -q 'cogmaster: unserialize len=' build/ra-p20-state/retroarch.log` -> exit 0.
- `./build/compare build/frames/p20-load.bmp build/frames/p20-straight61.bmp` -> exit 0 (`256x192, every pixel equal`).
- `./build/compare build/frames/p20-rewind-in.bmp build/frames/p20-straight-in-<k>.bmp` -> exit 0 for k = 9..14 (the fixture is static after its last scroll; a blank or corrupt picture matches none).
- `cmp build/p20/runahead-second.pcm build/p20/straight.pcm` -> exit 0 (byte-identical).
- `cmp build/p20/runahead-single.pcm build/p20/straight.pcm` -> exit 1 at byte 3217; `tail`-aligned by `run_ahead_frames x 801` stereo frames (6,408 bytes) -> `cmp` exit 0 over 185,836 bytes. Single-instance run-ahead presents output two frames ahead, which is the feature's own behaviour.
- `cmake "-DMOV=$PWD/build/p20/control.mov" -DMODE=control -P tests/retroarch/audio.cmake` -> exit 0 (`192244 bytes, 0 not zero`); the three sound recordings each report `192244 bytes, 72336 not zero` in `MODE=sound`.
- Level matrix with `level.cfg` and 8 frames, core in `<RA_DIR>/cores` (so the `.info` is read):
  - `basic`: `Rembobinage indisponible` present (grep exit 0), `Exécution en avance indisponible` present (exit 0).
  - `serialized`: rewind unsupported absent (grep exit 1), rewind buffer initialised, run-ahead unsupported present (exit 0).
  - `deterministic`: both unsupported lines absent (grep exit 1), rewind buffer initialised, run-ahead used the state path (2 `cogmaster: unserialize` lines).
- Bypass probe: `core_info_savestate_bypass = "true"` is written into the saved merged config (grep exit 0); with `serialized` it removes both unsupported lines (grep exit 1) and produces 2 unserialize lines, exactly like `deterministic`.
- Observed length on every path: `cogmaster: unserialize len=293510 size=293510` (state, rewind, run-ahead single/second, level deterministic, bypass).
- `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` -> exit 0.

## RetroArch 1.22.2 one-off session (commands and exit statuses)

Every run used `/Applications/RetroArch.app/Contents/MacOS/RetroArch`, the local `build/ci` module and fixtures, `tests/retroarch/run_retroarch.cmake`, config fragments under `build/p20`, `-DKEEP=1`, and a core copy in `<RA_DIR>/cores` so RetroArch read the variant `.info`. No log or recording was committed.

| Check | Command (abridged) | Exit |
|-------|--------------------|------|
| `ra.state.roundtrip` auto-save | info-serialized, autosave.cfg, FRAMES=60, boot_to_play.sms | 0 |
| `ra.state.roundtrip` auto-load | same RA_DIR, autoload.cfg, FRAMES=2 (FRAMES=1 is blank; see deviations) | 0 |
| straight control | FRAMES=61, no fragment | 0 |
| `ra.rewind.serialized` record | FRAMES=14, `--record-replay=baseline.bsv` | 0 |
| `ra.rewind.serialized` replay | info-serialized, rewind.cfg (`input_rewind_btn = "0"`), FRAMES=14 | 0 |
| straight frames 1..14 | input replay, no rewind fragment | 0 each |
| `ra.runahead.single` | info-deterministic, runahead-single.cfg, FRAMES=60, record | 0 |
| `ra.runahead.second` | info-deterministic, runahead-second.cfg, FRAMES=60, record | 0 |
| run-ahead straight control | info-deterministic, no run-ahead fragment, FRAMES=60, record | 0 |
| silent control | no content, FRAMES=60, record + `audio.cmake MODE=control` | 0 / 0 |
| `ra.level.matrix` basic/serialized/deterministic | level.cfg, FRAMES=8 | 0 each |
| `ra.level.matrix` bypass | serialized + `core_info_savestate_bypass`, FRAMES=8 | 0 |

The frontend logged no `[Run-Ahead]` enable wording in any config-enabled run (grep exit 1); the positive evidence is the adapter's unserialize traffic and the level gate. No run-ahead-disabled or not-supported string appeared in either run-ahead log (grep exit 1).

## Deviations from Plan

### Findings (plan premise corrected by measurement)

**1. [Rule 1 - Measurement] Single-instance run-ahead output is two frames ahead**
- **Found during:** Task 3, `ra.runahead.single`
- **Issue:** The plan requires the single-instance PCM payload to equal the straight payload with `cmp`. It differs at byte 3217; the content is byte-identical after advancing the straight payload by 6,408 bytes (2 x 801 stereo frames), `cmp` exit 0 over 185,836 bytes. Run-ahead single mode presents its output `run_ahead_frames` ahead; that is the feature, not a core fault. Second-instance mode is byte-identical.
- **Fix:** None in code. The evidence is recorded as the literal `cmp` exit 1 plus the aligned `cmp` exit 0; plan 20-02's docs must not claim byte-identical single-instance audio without the frame offset.
- **Files modified:** none (evidence only)

**2. [Rule 3 - Blocking] Core info is read only from `libretro_directory`**
- **Found during:** Task 3, level matrix
- **Issue:** With the module loaded from `build/ci/libretro`, RetroArch 1.22.2 never read the variant `.info`, so `savestate_features` gated nothing. Copying the module into `<RA_DIR>/cores` (the configured `libretro_directory`) made the gate work.
- **Fix:** Every real-host run copies the module into `<RA_DIR>/cores` and passes that path to `-DCORE`.
- **Files modified:** none (build/ only)

**3. [Rule 1 - Frontend behaviour] Auto-load with one frame captures a blank picture**
- **Found during:** Task 3, `ra.state.roundtrip`
- **Issue:** With `savestate_auto_load` and `--max-frames=1`, the screenshot is all zero (`./build/compare` exit 1 vs the straight frame); `--max-frames=2` shows the restored picture and equals straight frame 61 (`compare` exit 0).
- **Fix:** The recorded load picture is the FRAMES=2 run; the FRAMES=1 blank is kept as `build/frames/p20-load-frames1.bmp` and recorded here.
- **Files modified:** none (build/ only)

**4. [Rule 1 - Fixture granularity] Rewind matches more than one straight frame**
- **Found during:** Task 3, `ra.rewind.serialized`
- **Issue:** The plan expects exactly one straight frame to equal the rewind screenshot. `boot_to_play.sms` is static after its last input-driven scroll, so frames 9 through 14 are identical and all compare equal; a blank or corrupt rewind picture would match none. The log carries the core unserialize line, so rewind used the state path.
- **Fix:** None; recorded as the observed match set (9..14).
- **Files modified:** none (evidence only)

## Authentication Gates

None.

## Issues Encountered

- RetroArch 1.22.2 emits no `[Run-Ahead]` enable line for a config-enabled run-ahead, so the plan's "enabled line" assertion was replaced by the adapter's unserialize traffic plus the absence of the unsupported wording and the level gate.

## Known Stubs

None.

## Threat Flags

None. The diagnostic logs two public integers and never a state byte, address or path (T-20-01); the second module path is the test's own module path with a fixed suffix and a failed copy/open/symbol leaves no handle (T-20-02). No package was added or installed (T-20-SC).

## Self-Check: PASSED

- `tests/libretro/state.h` exists and contains `state_runahead`.
- `tests/libretro/host.c` exists and contains `second_open`.
- `libretro/libretro.c` contains `unserialize len=%zu size=%zu`.
- `tests/inventory/ci.txt` contains `libretro.state.runahead`.
- `quality.json` `tests.ci` is 764.
- Commit `dabf757` is an ancestor of HEAD.
- Commit `026b89e` is an ancestor of HEAD.
