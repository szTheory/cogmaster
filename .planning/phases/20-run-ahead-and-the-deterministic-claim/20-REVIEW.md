---
phase: 20-run-ahead-and-the-deterministic-claim
reviewed: 2026-12-10T13:05:00Z
depth: standard
files_reviewed: 2
files_reviewed_list:
  - tests/libretro/state.h
  - docs/hosted.md
findings:
  critical: 0
  warning: 1
  info: 0
  total: 1
  necessity: 0
status: issues_found
---

# Phase 20: Code Review Report (convergence re-review, fix round 1)

**Reviewed:** 2026-12-10T13:05:00Z
**Depth:** standard
**Files Reviewed:** 2
**Status:** issues_found

## Summary

This pass re-reviews the two files changed by fix commit `353acac` against the four findings in the previous
REVIEW.md. Three are verified resolved:

- **WR-02 resolved.** `docs/hosted.md:63-65` now says the single-instance PCM advances by 1,602 stereo frames
  (two emulated frames, 6,408 bytes). The arithmetic is exact: 1,602 x 4 bytes = 6,408 and 1,602 / 801 = 2.
- **IN-01 resolved.** `tests/libretro/state.h:732-739` returns immediately when `second_open` fails and
  `module2 == NULL`, before `second_callbacks()`/`q_init()` can call NULL function pointers.
- **IN-02 resolved.** `docs/hosted.md:59-62` now records 60 `unserialize` lines for the 60-frame single-instance
  run and states the second-instance count (2) and what it does and does not show, without overclaiming.
- **WR-01 substantively resolved.** The run-ahead test now runs an owned program (`state_load_motion`,
  `tests/libretro/state.h:589-638`) whose backdrop and PSG tone change each vblank. The equality assertions compare
  content that differs frame to frame, and the negative controls (`:667-684`) reject a repeated picture, a repeated
  PCM, or all-zero PCM by incrementing `check_failures`. The second-instance branch hashes the same moving content.

Verified locally (commands + exit status): `ctest --test-dir build/ci -R '^libretro\.state\.'` exit 0 (6/6
passing: roundtrip, roundtrip.rgb565, roundtrip.gg, presentation, system_ram, runahead), so no regression in the
existing state tests. The new `st_pcm_nonzero` counter is only read by the run-ahead case and does not change any
existing assertion.

One new defect remains in the new fixture: the 32-entry palette loop does not write 32 entries because its relative
jump is off by one byte. It does not make the test vacuous (CRAM[0], the visible backdrop, still changes every
frame), but it contradicts the fixture's own comment and narrows the palette coverage the test claims.

## Warnings

### WR-01: The 32-entry CRAM loop jumps into an operand, so only one palette entry is rewritten per frame

**File:** `tests/libretro/state.h:604-609`
**Issue:** The loop body is `OUT ($BE),A; INC A; DEC C; JR NZ,-5`, encoded as
`0xD3,0xBE, 0x3C, 0x0D, 0x20,0xFB`. The body before the `JR NZ` is 4 bytes and the `JR NZ` is 2 bytes, so the
backward displacement must be `-6` (`0xFA`) to return to the `OUT ($BE),A`. The encoded `0xFB` (`-5`) targets the
byte after `OUT`'s opcode, i.e. the operand `0xBE`, which is `CP (HL)`. The loop therefore runs as
`CP (HL); INC A; DEC C; JR NZ,-5` and writes the CRAM data port exactly once per frame instead of 32 times.
Consequences:

- The comment at `:596-598` ("rewrite all 32 CRAM entries from it so any palette index changes") is false; only
  `CRAM[0]` (the backdrop colour, which is what every visible pixel shows while VRAM is zeroed and all tile pixels
  are palette index 0) is updated. The picture still changes every frame, which is why the test's motion check
  passes and the ordering fault is still caught through `CRAM[0]`.
- The intended coverage of palette entries 1..31 is absent, and the misleading comment invites a future reader to
  trust coverage the test does not have.
- The loop still terminates (`DEC C` clears at 32 iterations); no hang. Tone programming after the loop is
  unchanged (`A = B + 32` either way), so the audio assertions are unaffected.

**Fix:** Change the displacement to `0xFA` so the back edge lands on the `OUT ($BE),A` opcode:
```c
0xD3, 0xBE, 0x3C, 0x0D, 0x20, 0xFA, /* OUT ($BE),A; INC A; DEC C; JR NZ,-6 */
```
Then re-run `ctest -R '^libretro\.state\.runahead$'`; the picture is still driven by `CRAM[0]`, so the motion,
non-silence and equality checks should be unchanged. Alternatively, if a single-entry update is intended, correct
the comment and the fault description instead of claiming all 32 entries change.

---

_Reviewed: 2026-12-10T13:05:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
