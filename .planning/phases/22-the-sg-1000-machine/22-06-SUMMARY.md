---
phase: 22-the-sg-1000-machine
plan: 06
subsystem: fixtures-oracles
tags:
  - sg-1000
  - tms9918a
  - graphics-i
  - graphics-ii
  - fixture
  - closed-form-oracle
  - hash-pins

requires:
  - phase: 22-the-sg-1000-machine
    provides: the SG-1000 machine, TMS palette, port map and legacy renderer gate (plans 22-03 to 22-05)
provides:
  - a headerless 32 KiB SG-1000 Graphics I and II fixture built from the shared legacy scene
  - PROFILE_SG in the closed-form oracle with an independent TMS9918A palette
  - the two SG image digests in tests/built/expected.txt
  - the two SG frame rows and fixture digest rows in the hash matrix
  - an SG wrong-hash control
affects:
  - 22-07 verification and phase close
  - 23 TMS9918 text and multicolour
  - 24 SG-1000 library and docs

actuals:
  tokens: 5476
  tasks: 3
  commits: 3

tech-stack:
  added: []
  patterns:
    - one asm source builds headerless variants through a wrapper that defines HEADERLESS and a V_SG_* define
    - the oracle takes its palette from the pinned MAME source triples, never from src/

key-files:
  created:
    - tests/roms/src/sg_modes.asm
    - tests/roms/src/sg_modes.link
  modified:
    - tests/roms/src/legacy_modes.asm
    - tests/fixtures/legacy.c
    - tests/fixtures/tests.cmake
    - tests/cmake/hashes.cmake
    - tests/runner/tests.cmake
    - tests/built/expected.txt
    - tests/roms/manifest.txt
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt

key-decisions:
  - "The SG wrapper skips the SMS header and the colour RAM loop: the TMS9918A has no header and no colour RAM, and a control code $C0 would land in a register."
  - "The SG Graphics II image programs R0 $02 and R1 $C0; R1 $D0 would select text, which must fault, so no text table exists."
  - "PROFILE_SG takes its 16 RGB444 entries from the pinned MAME tms9928a.cpp triples encoded as (B>>4)<<8 | (G>>4)<<4 | (R>>4), independent of src/."

requirements-completed: [SGM-06]

coverage:
  - id: D1
    description: "The two headerless 32 KiB .sg fixtures build and draw Graphics I and II on the SG profile, judged dot by dot against the closed-form oracle."
    requirement: SGM-06
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^fixtures.sg_modes.' (fixtures.sg_modes.g1.sg, fixtures.sg_modes.g2.sg)"
        status: pass
    human_judgment: false
  - id: D2
    description: "The SG oracle uses an independent TMS9918A palette and hand-computed literals, and asserts the SG digest differs from SMS2 and GG."
    requirement: SGM-06
    verification:
      - kind: unit
        ref: "ctest --preset ci -R '^fixtures.legacy.oracle$'"
        status: pass
    human_judgment: false
  - id: D3
    description: "The two SG image digests are pinned from the built bytes in tests/built/expected.txt and the two frame rows plus fixture digest rows are in the hash matrix, with no existing pin moved."
    requirement: SGM-06
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^(fixtures.sg_modes.|runner.hashes_file$)'"
        status: pass
    human_judgment: false
  - id: D4
    description: "A deliberately wrong SG digest is refused by the comparator."
    requirement: SGM-06
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^fixtures.sg_modes.wrong_hash$'"
        status: pass
    human_judgment: false

duration: 30min
completed: 2026-12-11
status: complete
---

# Phase 22 Plan 06: The SG-1000 fixture, oracle and image pins

**A headerless 32 KiB `.sg` fixture draws the shared Graphics I and II scenes and an independent TMS9918A oracle proves every dot, with the image digests and frame rows pinned and no shipped pin moved.**

## Performance

- **Duration:** 30 min
- **Tasks:** 3
- **Files modified:** 11

## Accomplishments

- Added `HEADERLESS`, `V_SG_G1` and `V_SG_G2` to `legacy_modes.asm`; the SG wrapper `sg_modes.asm` builds `sg_modes_g1.sg` and `sg_modes_g2.sg` at 32 KiB with no TMR SEGA header and no colour RAM loop.
- Extended `tests/fixtures/legacy.c` with `PROFILE_SG`, an independent TMS9918A palette from the pinned MAME triples, hand-computed SG literals, the SG legacy-mask path, the SG machine in the compare path, and digest controls that assert SG differs from SMS2 and GG.
- Pinned `sg_modes_g1` and `sg_modes_g2` in `tests/built/expected.txt` from the built bytes; every existing `.sms` image digest is unchanged.
- Added the `.sg` glob, the SG playing rows at frame 20 and the fixture digest rows to the hash matrix; the runner's hash matrix now requires both SG rows.
- Added `fixtures.sg_modes.g1.sg`, `fixtures.sg_modes.g2.sg` and the `fixtures.sg_modes.wrong_hash` control, with sorted inventory lines in both lists.

## Task Commits

1. **Task 1: The headerless .sg scene, the independent SG oracle and the image pins** - `f7d5752` (feat)
2. **Task 2: Pin the SG frame rows and the fixture notes** - `e8b0926` (feat)
3. **Task 3: The full fixture and hash-matrix run** - `ae71dd0` (test)

## Files Created/Modified

- `tests/roms/src/sg_modes.asm` - headerless SG wrapper that defines HEADERLESS, its bank map and one V_SG_* variant
- `tests/roms/src/sg_modes.link` - links `sg_modes.o`
- `tests/roms/src/legacy_modes.asm` - HEADERLESS guard, skipped colour RAM loop, SG variants, SG register tables
- `tests/fixtures/legacy.c` - PROFILE_SG, TMS palette, SG literals, SG machine and masks, digest controls
- `tests/fixtures/tests.cmake` - the sg legacy CASE profile, `fixtures_sg_image`, two SG tests and the wrong-hash control
- `tests/cmake/hashes.cmake` - `.sg` glob and the SG playing row
- `tests/runner/tests.cmake` - hash matrix expects both SG frame and fixture rows
- `tests/built/expected.txt` - the two SG image digests
- `tests/roms/manifest.txt` - notes the owned headerless `.sg` fixtures
- `tests/inventory/ci.txt`, `tests/inventory/wasm32.txt` - three sorted SG test lines each

## Decisions Made

- The SG wrapper skips `header.inc` and the colour RAM loop; the TMS9918A has neither, and a `$C0` control write would land in a register.
- The SG Graphics II fixture programs R0 `$02` (R0 bit 1) and R1 `$C0`; R1 `$D0` selects text (R1 bit 4) and is deliberately absent.
- The SG oracle's palette is the pinned MAME `tms9928a.cpp` triple table, encoded direct; it never reads `src/`.

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered

None.

## Verification

- `cmake --preset ci && cmake --build --preset ci && ctest --preset ci -R '^fixtures\.sg_modes\.'` - exit 0, 2/2 passed.
- `ctest --preset ci -R '^(fixtures\.sg_modes\.|runner\.hashes_file$)'` - exit 0, 3/3 passed.
- `ctest --preset ci -R '^(fixtures\.|runner\.hashes_file$)'` - exit 0, 130/130 passed.
- The five existing `.sms` legacy image digests were re-derived from the rebuilt bytes and equal their `expected.txt` lines.

## Next Phase Readiness

Plan 22-07 (verification and phase close) can run; the SG fixture, oracle, image digests and frame rows are all green beside the existing suite.

---
*Phase: 22-the-sg-1000-machine*
*Completed: 2026-12-11*

## Self-Check: PASSED
