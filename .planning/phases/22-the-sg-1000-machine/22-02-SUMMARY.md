---
phase: 22-the-sg-1000-machine
plan: 02
subsystem: state
tags:
  - state
  - sg-1000
  - format-19
  - ram-length
  - psg-bounds
requires:
  - phase: 22-the-sg-1000-machine
    provides: the SG-1000 machine profile, the per-instance ram_mask/ram_length and the discrete SN76489AN from plans 22-01 and 22-04
provides:
  - state format 19, which writes a u16 ram_length before exactly that many work-RAM bytes and ends the body with a 64-byte reserved block
  - an SG-1000 state round trip and the format-pair-before-machine/length refusal split
  - SG-1000 PSG state bounds (LFSR 0x7FFF, tone counter 0x400, noise counter 128)
  - the run-derived format-19 test-card size pin (293,576 bytes)
affects:
  - 22-03
  - 22-05
  - 22-06
  - 22-07
actuals:
  tokens: 6731
  tasks: 3
  commits: 4
  plan_head_before: 870ea84ab95835dbbc8bd3f9cc49ac7bb6c96002
  plan_head_after: 97bc9ac26e46842626582b603eb782b875d592de
tech-stack:
  added: []
  patterns:
    - a derived body field saved by the same field list and cross-checked in VALIDATE
    - a reserved zero block that fixes the format's tail offsets append-only
key-files:
  created: []
  modified:
    - src/state.c
    - src/state.h
    - tests/core/state_size.h
    - tests/core/test_state.c
    - tests/vdp/test_background.c
    - tests/bios/test_bios.c
    - docs/states.md
key-decisions:
  - "The body writes a fixed u16 ram_length (1024 on SG, 8192 otherwise) before exactly that many RAM bytes; it has no instance member and VALIDATE refuses a length that is not the target profile's."
  - "A 64-byte zero-filled reserved_device block ends the body so a later field moves no existing offset."
  - "header_check checks the format and behaviour pair before the machine and length, so a real format-18 blob is a version error while a same-format cross-machine state is a size error."
  - "The format-19 test-card size pin was read from a failing run (293,576), never computed."
  - "The SG-1000 discrete PSG bounds (LFSR 0x7FFF, tone counter 0x400, noise counter 128) differ from the integrated SMS/GG bounds (UINT16_MAX, 1023, 64)."
requirements-completed:
  - SGM-02
  - SGM-07
coverage:
  - id: D1
    description: "Saving an SG-1000 state writes the machine byte, a ram_length of 1024, exactly 1024 RAM bytes and the 64-byte reserved tail; loading it restores the machine, the 1 KiB length, a written pattern and the $C400 mirror."
    requirement: SGM-02
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^core\\.state\\.public_roundtrip$'"
        status: pass
    human_judgment: false
  - id: D2
    description: "An SG-1000 test card round-trips byte for byte through save and load, beside the Master System 2 and Game Gear profiles."
    requirement: SGM-02
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^core\\.state\\.round_trip$'"
        status: pass
    human_judgment: false
  - id: D3
    description: "A saved SG-1000 state loaded into a Master System 2 is refused with ERR_STATE_SIZE, and a real format-18/behaviour-19 blob is refused with ERR_STATE_VERSION, with no migration."
    requirement: SGM-07
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^(core\\.state\\.public_roundtrip|core\\.state\\.rejects_header|vdp\\.background\\.sms1_state)$'"
        status: pass
    human_judgment: false
  - id: D4
    description: "The SG-1000 PSG state accepts a 15-bit shift register, a $400 tone counter and a 128 noise counter and refuses one step beyond, while the SMS/GG bounds are unchanged."
    requirement: SGM-07
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^core\\.state\\.(record_sweep|coverage|legacy_roundtrip)$'"
        status: pass
    human_judgment: false
  - id: D5
    description: "The format-19 test-card size pin (293,576) equals the size a run prints, and the whole suite keeps every shipped frame and audio pin."
    requirement: SGM-07
    verification:
      - kind: unit
        ref: "ctest --preset ci (787 tests) and ctest --preset ci -R '^core\\.state\\.cost$' under the hosted perf job"
        status: pass
    human_judgment: false
metrics:
  duration: 45min
completed: 2026-12-11
status: complete
---

# Phase 22 Plan 02: State format 19 for the SG-1000

**State format 19 now saves the SG-1000 machine and its 1 KiB work RAM through a u16 `ram_length` before the RAM bytes and a 64-byte reserved tail, keeps the exact format-plus-behaviour refusal with no migration, and bounds the discrete PSG's state.**

## Performance

- **Duration:** ~45 min
- **Tasks:** 3
- **Files modified:** 7
- **Commits:** 4

## Accomplishments

- `ram_io` writes a fixed u16 `ram_length` derived from the profile (1024 on SG, 8192 otherwise) immediately before exactly that many RAM bytes. VALIDATE refuses a length that is not the target profile's, so an SG state of 8192 or an SMS state of 1024 never reaches APPLY.
- `state_io` ends the body with a 64-byte zero-filled `reserved_device` block written by the new `cogmaster__sio_u8_block` helper (one RECORD entry, zero in WRITE when the pointer is NULL, every byte range-checked in VALIDATE). A later field can be appended without moving an existing offset.
- `header_check` reads the header before the size and orders the refusals: magic stays corruption; a wrong format version, behaviour revision or header size is `ERR_STATE_VERSION`; then a wrong machine or length is `ERR_STATE_SIZE`; then the rest is `ERR_STATE_VERSION`. A buffer shorter than the header is a size error.
- The SG-1000 PSG state bounds are the discrete chip's: LFSR at most `0x7FFF`, tone counter at most `0x400`, noise counter at most 128; the integrated SMS/GG bounds are unchanged.
- The format-19 test-card Master System 2 size pin is 293,576 bytes, read from a failing run.
- `docs/states.md` names format 19, the `ram_length` field, the reserved tail and the refusal order, and states that a state in the previous format is refused while battery saves are unaffected.

## Task Commits

1. **Task 1: SG-1000 state round trip on the pre-layout tree** - `58bd798` (test)
2. **Task 2: Format 19 ram_length, reserved tail and refusal order** - `9275578` (feat; carries the `BREAKING CHANGE:` footer)
3. **Task 3: SG-1000 PSG state bounds** - `dc93d51` (feat)
4. **Collateral gates** - `97bc9ac` (fix)

## Files Created/Modified

- `src/state.c` - ram_length field, reserved tail, reordered header_check, SG PSG bounds, layout comments.
- `src/state.h` - `cogmaster__sio_u8_block` and the format-19 note.
- `tests/core/state_size.h` - the run-derived 293,576 pin.
- `tests/core/test_state.c` - SG round trip, SG cross-machine refusal, format-18 blob refusal, refused_status split, SG in the round-trip profile list.
- `tests/vdp/test_background.c` - a Master System 1 state into a Master System 2 is now a size error.
- `tests/bios/test_bios.c` - classify `ram_length` and `reserved_device` as compared.
- `docs/states.md` - format 19, the refusal sentence and the validation order.

## Decisions Made

- `ram_length` is a body field with no instance member (it is derived from the profile at load) and is cross-checked in VALIDATE, so a mismatched length is refused before APPLY touches RAM.
- The reserved tail is written by a NULL-pointer block that is zero in WRITE and validated as zero, so it never maps to an instance byte and the coverage proof needs no entry for it.
- The refusal order is format pair, then machine and length, then the remaining profile and firmware keys, which keeps a real format-18 blob a version error and a same-format cross-machine state a size error.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Version-source policy forbade the literal decision sentence**
- **Found during:** full-suite verification (`release.single_version_source.next`)
- **Issue:** The decided `docs/states.md` sentence named `v0.19.0`, but the repository's single-version-source policy refuses any tracked file other than `version.txt` holding a version string.
- **Fix:** The sentence is phrased version-free ("States saved in the previous format are refused; battery saves are unaffected"), preserving its meaning.
- **Files modified:** `docs/states.md`
- **Commit:** `97bc9ac`

**2. [Rule 3 - Blocking] BIOS-equivalence walk left the new fields unclassified**
- **Found during:** full-suite verification (`bios.equivalence`)
- **Issue:** The BIOS equivalence test pins every state field name as compared or excluded; `ram_length` and `reserved_device` were in neither list.
- **Fix:** Both are compared (they are identical across boot paths), and the pinned count moved from 87 to 89.
- **Files modified:** `tests/bios/test_bios.c`
- **Commit:** `97bc9ac`

**3. [Rule 1 - Bug] `cogmaster__sio_u8_block` VALIDATE doubled its cursor**
- **Found during:** Task 2, first run of `core.state.public_roundtrip`
- **Issue:** The VALIDATE/APPLY loop advanced `io->r` each iteration while indexing `io->r[i]`, reading every other region twice and running off the zero tail.
- **Fix:** Read `io->r[0]` and advance one byte per iteration, matching the `u16_block` pattern.
- **Files modified:** `src/state.h`
- **Commit:** `9275578`

### Not a deviation

- `tests/core/test_state_proof.c` needed no change: the coverage allowlist already carries `ram_mask` and `ram_length` as profile-derived, and the cost case asserts the same `STATE_TESTCARD_SMS2_SIZE` macro.

## Issues Encountered

- The first layout build made `core.state.public_roundtrip` fail with a corrupt status; the `u8_block` cursor bug above was the cause.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- Format 19 is saved and restored for every profile with the refusal split, so the later SG-1000 plans can rely on a truthful cross-machine refusal.
- The SG-1000 PSG state bounds match the discrete chip, completing the state half of the SN76489AN work.
- The full `ctest --preset ci` suite passes (787 tests), so no shipped frame or audio pin moved.

## Self-Check: PASSED

- `ctest --preset ci` exits 0 with 787/787 tests passing.
- `core.state.public_roundtrip`, `core.state.round_trip`, `core.state.rejects_header`, `core.state.layout_matrix`, `core.state.record_sweep`, `core.state.coverage`, `vdp.background.sms1_state`, `bios.equivalence` and `release.single_version_source.next` pass.
- The size pin 293,576 is the value a failing run printed.
