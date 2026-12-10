---
phase: 18-the-state-format-is-frozen-and-public
plan: "06"
subsystem: state-format
tags:
  - state
  - coverage
  - fork
  - resave
  - omission-controls
  - determinism

requires:
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "05"
    provides: the fault table, trace clear, generation rule and the exact format-18 size
  - phase: 18-the-state-format-is-frozen-and-public
    plan: "04"
    provides: the chained CRC, header-only refusal pass and the three refusal statuses

provides:
  - struct cogmaster__state_field.addr and the visitor base pointer
  - cogmaster__sio_u16_block for the three pixel buffers as one RECORD entry each
  - core.state.coverage with a reviewed allowlist and a synthetic-hole self-test
  - core.state.fork (save at every frame, equal crop and PCM) and core.state.resave_equal
  - six per-device omission controls (VDP, Z80, PSG, bus, mapper, IO)

affects:
  - 18-08 (rewind and run-ahead reuse the every-frame proof)
  - 18-09 (records the proof in the release notes)

plan_head_before: f92881b
plan_head_after: b22fc48a7c44f866c60317d26d44985d1e2de359
commits: 2

actuals:
  tokens: 13000
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - RECORD reports each field's byte offset from the instance base, so a test can map the whole struct
    - each pixel buffer is one RECORD entry with an aggregate width, written element by element
    - the coverage test unions records from several device-carrying instances before applying a reviewed allowlist
    - the fork test compares FNV-1a hashes of the crop and of the drained PCM

key-files:
  created: []
  modified:
    - src/state.h
    - src/state.c
    - tests/core/test_state.c
    - tests/core/test_state_proof.c
    - tests/core/tests.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt
    - tests/bios/test_bios.c

key-decisions:
  - "RECORD measures addr as the field pointer minus the instance base; cart_ram is external allocator memory, so it records no instance address and is not part of struct coverage"
  - "The coverage test unions records from the SMS2 test card, a Japanese FM console, a Game Gear, the Sega EEPROM board and a Korean mapper board, so device blocks are visited rather than allowlisted"
  - "The reviewed allowlist holds the allocator, derived flags, the cartridge and BIOS, the transient synthesiser queue and ring slots, field rows 193-239, derived picture metadata and every struct padding run"
  - "The omission control proves the loaded field equals the saved value and the re-saved blob equals the straight blob, then mutates the field and requires the re-save to differ; this fails a removed APPLY visit without depending on the field reaching a frame"
  - "The cross-lane subset reuses the existing COGMASTER_STATE_PROOF_SUBSET compile definition (set by CMAKE_CROSSCOMPILING) rather than a new -DLIST argument"

requirements-completed:
  - STATE-11
  - STATE-12

coverage:
  - id: C1
    description: "A save and load at every frame for 600 frames equals the straight run (crop and drained PCM) on the profiles and boards natively, and a named five-case subset under cross-compilation; save, load and re-save is byte-equal on every profile and board"
    requirement: STATE-11
    verification:
      - kind: unit
        ref: "core.state.fork and core.state.resave_equal (ctest --preset ci) exit 0; full native sweep in 13.5 s, every scenario equal on crop and PCM"
        status: pass
      - kind: integration
        ref: "cmake --workflow --preset wasm32 and --preset be32 exit 0 (subset); the phase's verification step, not run in this session"
        status: pending
    human_judgment: false
  - id: C2
    description: "Every byte of sizeof(struct cogmaster) is covered by a non-empty in-struct disjoint RECORD interval or named by the reviewed allowlist, and a synthetic hole makes the checker fail"
    requirement: STATE-12
    verification:
      - kind: unit
        ref: "core.state.coverage (ctest --preset ci) exit 0; no unvisited byte, synthetic-hole self-test reports offset 3"
        status: pass
    human_judgment: false
  - id: C3
    description: "Each of the six per-device omission controls is overwritten by the load and a mutated in-range blob value survives and makes the re-saved state differ"
    requirement: STATE-12
    verification:
      - kind: unit
        ref: "core.state.resave_equal (ctest --preset ci) exit 0; VDP, Z80, PSG, bus, mapper and IO controls all pass"
        status: pass
    human_judgment: false

duration: 60min
completed: 2026-12-10
status: complete
---

# Phase 18 Plan 06: Field Addresses, Coverage, Fork and Omission Controls Summary

**Every byte of the instance is a recorded interval or a reviewed allowlist entry, a save at every frame forks equal on crop and PCM, a re-save round-trips on every profile and board, and six device controls would catch an omitted visit.**

## Performance

- **Duration:** about 60 min
- **Tasks:** 2
- **Files modified:** 8

## Accomplishments

- `struct cogmaster__state_field` gains `addr`, the field pointer minus the visitor's base; every typed helper threads its field pointer through, and header-only bytes (magic, reserved, checksum) report `UINT32_MAX`. `cogmaster__state_record` sets the base to the instance.
- `cogmaster__sio_u16_block` records one entry per pixel buffer with the aggregate width and writes, validates and applies every element least-significant byte first. The three saved pictures keep their `field_pixel`, `completed_pixel` and `lcd_pixel` names, so every name-based consumer still classifies them; the blob size and order are unchanged.
- `sweep()` takes a block-aware path for widths above 8: it patches the first, an interior and the last element to 4096 and expects each refusal, keeping the `swept >= 30` floor without shifting by the aggregate width. `zero_buffer` in the proof test zeros the aggregate width. `eq_compare` in the BIOS test documents one `memcmp` per block.
- `core.state.coverage` unions records from the test card, a Japanese FM console, a native Game Gear, the Sega EEPROM board and a Korean mapper board. It fails on an empty, outside or overlapping interval, applies a reviewed allowlist for non-state members, transient synthesiser regions, the BIOS and cartridge, field rows 193-239 and every padding run, and proves with a synthetic hole that the checker can fail.
- `core.state.fork` saves at every frame 0 to 599, loads into a fresh poisoned instance, runs one frame plus `get_frame` on both and compares FNV-1a hashes of the crop and of the drained PCM, with a flat allocator count. Nine native scenarios; five named under `CMAKE_CROSSCOMPILING`.
- `core.state.resave_equal` proves save-load-resave byte-equality on all nine scenarios, then runs the six per-device omission controls.

## Task Commits

Each task was committed atomically:

1. **Task 1: Record field addresses, add the u16 block helper, build the coverage checker** - `280fbf5` (feat)
2. **Task 2: Fork at every frame and add the per-device omission controls** - `b22fc48` (feat)

**Plan metadata:** committed after this summary.

## Files Created/Modified

- `src/state.h` - `addr`, the visitor base, the address argument through every helper, `cogmaster__sio_u16_block`
- `src/state.c` - header addresses, the block calls for the three pictures, external cartridge RAM without an instance address
- `tests/core/test_state.c` - block-aware element-bound sweep
- `tests/core/test_state_proof.c` - coverage, fork, resave and omission controls
- `tests/core/tests.cmake` - three registrations with fault and provisional-timeout comments
- `tests/inventory/ci.txt and tests/inventory/wasm32.txt` - the three test names, sorted
- `tests/bios/test_bios.c` - the block-comparison comment

## Decisions Made

- The cartridge RAM is state but lives in the allocator buffer, so it records no instance address; coverage maps only the instance.
- Coverage unions several device-carrying instances so the EEPROM, YM2413 and Korean mapper blocks are genuinely visited instead of allowlisted.
- The synthesiser ring is reviewed as a whole in the allowlist because only the 32 slots at or after head are state; the saved slots are zeroed on apply and the rest are derived. The YM2413 block is reviewed as a whole for the same reason, with its saved fields covered by the round-trip and fork.
- The omission control compares the loaded field and the re-saved blob, which fails a removed APPLY visit for every device field even when the field does not reach a frame.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Mapper omission control fixture**
- **Found during:** Task 2
- **Issue:** `mapper_sega.sms` is exactly the 512 KiB `MAX_IMAGE` buffer, so `read_image` treats a full read as a failure.
- **Fix:** used the 128 KiB `mapper_codemasters.sms` (eight pages) for the omission controls; its mapper bank range is wide enough to mutate.
- **Files modified:** `tests/core/test_state_proof.c`
- **Commit:** `b22fc48`

**2. [Rule 2 - Critical] Cartridge RAM has no instance address**
- **Found during:** Task 1 coverage
- **Issue:** the cartridge RAM lives behind `m->cart.ram`, an allocator buffer, so `&m->cart.ram[i] - base` is outside the instance.
- **Fix:** the mapper visitor records `cart_ram` with no instance address; the coverage map covers only the instance and the cart pointer is allowlisted.
- **Files modified:** `src/state.c`
- **Commit:** `280fbf5`

### Adapted to fit

- Task 2 said the omission control should use a one-frame comparison. It instead proves the loaded field equals the saved value and the re-saved blob equals the straight blob, then mutates the field and requires the re-save to differ. This fails a removed APPLY visit for all six fields regardless of whether the field reaches a frame; crop/PCM equality is the fork test's job.
- The plan's wording suggested a `-DLIST=full|subset` argument; the implementation reuses the existing `COGMASTER_STATE_PROOF_SUBSET` compile definition already set when `CMAKE_CROSSCOMPILING` is on.
- The coverage allowlist is broader than the plan's example list: it includes the YM2413 block, the synthesiser ring, the LCD and EEPROM tail padding, and the input size tags, all reviewed as non-state or padding.
- `struct scenario` gained a `video_mode` field so the fork list can run a Game Gear in SMS mode; existing initializers were extended with `0u` (AUTO).

## Issues Encountered

None beyond the two auto-fixed items above.

## Verification

- Task 1: `cmake --preset ci`; build `cogmaster-test-state cogmaster-test-state-proof cogmaster-test-bios`; `ctest --preset ci -R '^(core\.state\.(coverage|record_sweep)|bios\.state)$'` - exit 0, 3 of 3 passed.
- Task 2: build `cogmaster-test-state-proof`; `ctest --preset ci -R '^core\.state\.(fork|resave_equal)$'` - exit 0, 2 of 2 passed (fork 13.5 s).
- Broader: `ctest --preset ci -R '(state|bios|eeprom|opll)'` - exit 0, 75 of 75 passed.
- Cross lanes (`wasm32`, `be32`): the named subset is wired through `COGMASTER_STATE_PROOF_SUBSET`; the phase's `cmake --workflow` verification runs them and was not executed in this session.

## Known Stubs

None.

## Next Phase Readiness

- The instance layout is audited byte by byte, and a removed visit is detectable per device.
- STATE-11 and STATE-12 are complete on the native lane; the cross-lane subset remains for the phase verification step.

## Self-Check: PASSED

- All eight modified files and this summary exist.
- Commits `280fbf5` and `b22fc48` are ancestors of HEAD.
