---
phase: 18-the-state-format-is-frozen-and-public
plan: "08"
subsystem: state-format
tags:
  - state
  - fuzz
  - validator
  - overread
  - sanitizer

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "01"
    provides: cogmaster_state_size, cogmaster_state_save and cogmaster_state_load over a caller buffer
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "04"
    provides: the frozen format-18 refusal keys and the distinct STATE_SIZE, STATE_VERSION and STATE_CORRUPT statuses

provides:
  - fuzz_state.c, a patch mode that reseals through cogmaster__state_seal so VALIDATE is reached
  - a raw mode that loads a buffer of exactly the input length, including size 0
  - the refusal (byte-identical) and acceptance (re-save equal, one bounded frame) oracles
  - fuzz.regress.state on the ci and wasm32 lanes and report-only fuzz.libfuzzer.state in the fuzz lane

affects:
  - 20 (the deterministic claim and the hosted run rest on the load path this target stresses)

plan_head_before: 097a946a02c84a012f22288613ecf18e1e7139d5
plan_head_after: a641240a2b0df00f4b1ce1de47c56c8d91ac6bd0
commits: 2

actuals:
  tokens: 3559
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - a zero-length input is the raw size-0 case, special-cased before the mode selector
    - patch mode copies the freshly saved baseline, edits only body fields (offset >= 64) found through cogmaster__state_record, reseals and loads
    - raw mode copies the input into an exact-length buffer so a sanitizer sees any overread
    - one LLVMFuzzerTestOneInput entry runs unchanged on the libFuzzer and replay lanes

key-files:
  created:
    - tests/fuzz/fuzz_state.c
  modified:
    - tests/fuzz/seeds.c
    - tests/fuzz/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt
    - tests/inventory/fuzz.txt
    - docs/perf-fuzz.md

key-decisions:
  - "Patch mode indexes only body fields (the first record whose offset is at least the 64-byte header), so every mutation moves the body checksum and the reseal is what lets the load reach VALIDATE"
  - "The seed items land in VRAM and the VDP register block, whose bytes accept any value, so three items are accepted and the fault_opcode item is a refusal; both oracles run on every replay"
  - "The baseline state is regenerated from a static SMS2 instance at the start of every input, so no state byte is committed and the seeds stay short command streams"
  - "The fuzz.libfuzzer.state target is report-only for this phase: it is registered only in the nightly fuzz preset, never a required lane"

requirements-completed:
  - STATE-14

coverage:
  - id: C1
    description: "Patch mode edits a body field found through cogmaster__state_record and reseals through cogmaster__state_seal before loading, so a changed body byte reaches VALIDATE instead of stopping at the checksum"
    requirement: STATE-14
    verification:
      - kind: integration
        ref: "fuzz.regress.state (ctest --preset ci) exit 0; the state-patch.bin seed patches VRAM, CRAM and a VDP register (accepted) and fault_opcode (refused by the cross-field rule), 0.8 s local"
        status: pass
    human_judgment: false
  - id: C2
    description: "Raw mode passes a buffer of exactly the input length to cogmaster_state_load, covering size 0 (the zero-length input) and every length the seeds or libFuzzer supply, under the sanitizer lanes"
    requirement: STATE-14
    verification:
      - kind: integration
        ref: "fuzz.regress.state (ctest --preset asan) exit 0, 1.75 s local; state-empty.bin, state-raw.bin (length 1) and state-raw-magic.bin replay without an overread"
        status: pass
    human_judgment: false
  - id: C3
    description: "A refused load leaves the instance byte-identical and an accepted load re-saves equal and runs one bounded frame that reports COGMASTER_STOP_FRAME, draining its audio"
    requirement: STATE-14
    verification:
      - kind: integration
        ref: "the snapshot/memcmp refusal oracle and the re-save/memcmp plus run_bounded acceptance oracle in tests/fuzz/fuzz_state.c; the replay over 62 seeds exits 0 with no oracle abort"
        status: pass
    human_judgment: false
  - id: C4
    description: "fuzz.regress.state is in the ci and wasm32 inventories; fuzz.libfuzzer.state is in the fuzz inventory and listed by the fuzz preset, report-only until ten green nightly runs"
    requirement: STATE-14
    verification:
      - kind: integration
        ref: "cmake --preset ci exit 0; ctest --preset fuzz -N -R '^fuzz\\.libfuzzer\\.state$' lists Test #7; docs/perf-fuzz.md names the seventh target and the report-only rule"
        status: pass
    human_judgment: false

duration: 12min
completed: 2026-12-09
status: complete
---

# Phase 18 Plan 08: The State Fuzz Target Summary

**A state load path fuzz target reaches the validator through a resealing patch mode and an exact-length raw mode, with a byte-identical refusal oracle and a re-save-equal bounded-frame acceptance oracle, running on every CI lane as a replay and report-only in the nightly fuzz lane.**

## Performance

- **Duration:** about 12 min
- **Tasks:** 2
- **Files modified:** 7

## Accomplishments

- `tests/fuzz/fuzz_state.c` defines the one `LLVMFuzzerTestOneInput` entry. A zero-length input is the raw size-0 case; every other input's first byte low bit picks patch (0) or raw (1).
- Patch mode saves the static SMS2 baseline, resolves body fields through `cogmaster__state_record` (from the first record at or past the 64-byte header, so the checksum really moves), writes one to four bytes from the stream into a scratch copy, reseals through `cogmaster__state_seal`, and loads the copy. A changed body byte would stop at the body CRC without the reseal; with it the load reaches VALIDATE.
- Raw mode copies the input into a buffer of exactly its length and loads it, so lengths 0, 1 to 63 and the maximum are all reached and the sanitizer sees any overread.
- The refusal oracle snapshots `sizeof(struct cogmaster)` and aborts if a refused load changed a byte. The acceptance oracle re-saves the target and requires byte equality with the input buffer, then runs one `cogmaster_run_frame` that must report `COGMASTER_STOP_FRAME`, draining audio.
- `tests/fuzz/seeds.c` writes four short seeds: `state-patch.bin`, `state-raw.bin`, `state-raw-magic.bin` and a zero-length `state-empty.bin`. No state, ROM or save byte is committed.
- `tests/fuzz/tests.cmake` adds `state` to both target loops, extends the `# Fault prevented:` blocks to the checksum-valid hostile state fault, and adds provisional timeout notes.
- `docs/perf-fuzz.md` grows the target list to seven, describes fuzz.state's two modes and oracles, adds `fuzz.regress.state` to the replay list, marks `fuzz.libfuzzer.state` report-only until ten green nights, and adds the state save/load cost report paragraph.

## Task Commits

Each task was committed atomically:

1. **Task 1: fuzz_state.c with patch and raw modes** - `0588b48` (feat)
2. **Task 2: register both replay legs and the report-only libFuzzer target, and name it in the docs** - `a641240` (docs)

**Plan metadata:** committed after this summary.

## Files Created/Modified

- `tests/fuzz/fuzz_state.c` - `setup`, `patch_mode`, `raw_mode`, `load_oracle`, `run_bounded`, `LLVMFuzzerTestOneInput`
- `tests/fuzz/seeds.c` - `state_streams` and four seed files
- `tests/fuzz/tests.cmake` - `state` in both target lists, extended fault comments, provisional timeouts
- `tests/inventory/ci.txt`, `tests/inventory/wasm32.txt` - `fuzz.regress.state	fuzz,portable`, sorted
- `tests/inventory/fuzz.txt` - `fuzz.libfuzzer.state	fuzz`, sorted
- `docs/perf-fuzz.md` - seven targets, the state target paragraph, the replay list, report-only note, cost report

## Decisions Made

- Patch mode indexes only body fields so every mutation moves the body checksum; that makes the reseal the reason VALIDATE is reached, which is the point of the mode.
- The chosen seeds land in VRAM, CRAM and a VDP register (any value accepted) and in the fault record (refused), so a single replay exercises both oracles.
- The baseline instance is static and its bytes are re-saved at the start of every input, so no state is committed and seeds stay short.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Inventory rows moved into Task 1**
- **Found during:** Task 1 verify
- **Issue:** `cmake --preset ci` fails at configure when the registered tests differ from the sorted inventory, so adding `state` to the target loops without the inventory rows made Task 1 unbuildable.
- **Fix:** Added `fuzz.regress.state` to `ci.txt` and `wasm32.txt` and `fuzz.libfuzzer.state` to `fuzz.txt` with the Task 1 commit. Task 2's inventory work was therefore already done; its commit carries the docs changes.
- **Files modified:** `tests/inventory/ci.txt`, `tests/inventory/wasm32.txt`, `tests/inventory/fuzz.txt`
- **Commit:** `0588b48`

### Environment notes (not deviations)

- The local machine has no `clang-21`; the `fuzz` preset was configured with the same flags using the system Clang via `-DCMAKE_C_COMPILER`. CI/nightly use `clang-21`.
- The `wasm32` workflow was not run locally: this machine has no `build/pins/wasmtime` or WASI SDK. The `wasm32` inventory row and the shared target loop are the registration.

## Issues Encountered

A stale `build/fuzz` directory held a cache that forced a reconfigure with the wrong inventory; removing it and configuring with the available compiler produced a clean tree that lists `fuzz.libfuzzer.state` as Test #7.

## Verification

- Task 1: `cmake --preset ci` exit 0; `cmake --build --preset ci --target cogmaster-fuzz-replay-state` exit 0; `ctest --preset ci -R '^fuzz\.regress\.state$'` exit 0, 1 of 1 passed (0.91 s).
- Task 2: `cmake --preset ci` exit 0; `ctest --preset ci -R '^fuzz\.regress\.state$'` exit 0; `cmake --preset fuzz` exit 0 with the system compiler (clang-21 absent); `ctest --preset fuzz -N -R '^fuzz\.libfuzzer\.state$'` exit 0, Test #7 listed.
- Sanitizer: `cmake --preset asan` and the state replay build exit 0; `ctest --preset asan -R '^fuzz\.regress\.state$'` exit 0, 1 of 1 passed (1.75 s).
- Docs: `ctest --preset ci -R '^docs\.budgets$'` exit 0.
- Replay count: `cogmaster-fuzz-replay-state build/ci/tests/seeds` prints `replayed 62` and exits 0.
- Not run locally: `cmake --workflow --preset wasm32` (no wasmtime pin or WASI SDK on this machine).

## Known Stubs

None.

## Next Phase Readiness

- STATE-14 is complete: the load path is fuzzed through the real validator with both oracles, on CI as a replay and in the nightly fuzz preset report-only.
- The libFuzzer target must stay report-only until ten green nightly runs; phase 20's hosted work does not depend on promoting it.

## Self-Check: PASSED

- `tests/fuzz/fuzz_state.c` and the four seed outputs exist; the modified files are as listed.
- Commits `0588b48` and `a641240` are ancestors of HEAD.
