---
phase: 20-run-ahead-and-the-deterministic-claim
reviewed: 2026-12-10T11:33:24Z
depth: standard
files_reviewed: 11
files_reviewed_list:
  - README.md
  - docs/hosted.md
  - docs/states.md
  - libretro/cogmaster_libretro.info.in
  - libretro/libretro.c
  - quality.json
  - tests/cmake/repository.sh
  - tests/inventory/ci.txt
  - tests/libretro/host.c
  - tests/libretro/state.h
  - tests/libretro/tests.cmake
findings:
  critical: 0
  warning: 2
  info: 2
  total: 4
status: issues_found
---

# Phase 20: Code Review Report

**Reviewed:** 2026-12-10T11:33:24Z
**Depth:** standard
**Files Reviewed:** 11
**Status:** issues_found

## Summary

The claim plumbing is correct and well-scoped: `savestate_features = "deterministic"` replaced the old
`serialized` value, `tests/cmake/repository.sh` maps that exact pair to `libretro.state.runahead` with no stale
`serialized` entry, both `info_claims` negative controls now probe the still-unmapped token `unclaimed` (and the
token form `deterministic,unclaimed`), `quality.json` `tests.ci` 764 equals the non-comment inventory count
(verified: `grep -c '^[^#]' tests/inventory/ci.txt` is 764 and the list is sorted), the new inventory row and the
`# Fault prevented:`/timeout comments are present, `src/state.c`/`src/state.h`/`include/cogmaster.h` are byte-equal
to `origin/main`, and no planning IDs, float, host clock, absolute home paths, or new dependency entered the tree.
The adapter diagnostic in `retro_unserialize` is genuinely log-only (it prints two integers, never a byte/address/
path, and leaves the NULL/short-buffer refusals unchanged).

The problems are in the proof and one doc figure, not in the claim wiring:

1. `libretro.state.runahead` runs on the built-in test card, which is a **static picture and silent audio**, so its
   picture-equality assertion cannot fail and its PCM equality reduces to sample-count parity. It is the sole
   adapter test behind a public, one-way `deterministic` capability claim, yet it cannot catch the "run-ahead
   teleports the picture" fault it names.
2. `docs/hosted.md` records the single-instance audio offset as "two stereo frames" when it is 1,602 stereo frames
   (6,408 bytes = two *emulated* frames).

No security or memory-safety defect was found in the changed source.

## Warnings

### WR-01: `libretro.state.runahead` cannot catch the picture fault it claims, because the test card is static and silent

**File:** `tests/libretro/state.h:576-587`, `tests/libretro/state.h:605-650`, `tests/libretro/state.h:665-694`
**Issue:** The new test loads the built-in card with `p_load_game(NULL)` (`state_load_card`). The card is a pure
function of `(x, y, machine)` with no time dependence (`src/testcard.c:108-114`), redrawn identically every frame
(`src/frame.c:67-85`), and it produces no PSG/synth signal. The existing adapter test proves both facts for this
fixture: `tests/libretro/host.c:38` (`FRAMES 60`), `:1112-1114` (`check_same(first, run)` for the first 60 frames)
and `:1131-1132` (`batch_nonzero == 0`, `sample_nonzero == 0` over 4,375 frames).

Consequences:
- The frame comparison (`strcmp(got_frame, ra_ref_frame[i])`, `:641` and `:681`) compares against a hash that is
  identical on every frame. A restore that is a complete no-op, or restores the wrong picture state, still shows
  the same static card, so this assertion passes vacuously. The test's declared fault — "an adapter whose save,
  speculative run, restore, shown-run order changes the shown picture ... so run-ahead teleports the picture"
  (`tests/libretro/tests.cmake:363-365`) — cannot fire on this fixture.
- The PCM comparison (`:646`, `:688`) hashes all-zero samples, so it distinguishes only the *number* of samples
  delivered (the 801/802 parity held in the saved audio pacing). Wrong sound content would also pass.
- This is the one test `info_claims` maps to `savestate_features=deterministic`
  (`tests/cmake/repository.sh:89`; one token to one test per the phase decision). The claim is public and, per
  `20-CONTEXT.md`, one-way. `docs/states.md:74-77` says the test "proves the adapter's save, speculative run,
  restore and shown-frame order", which overstates what a static/silent fixture can prove.

Note the sibling `state_presentation` test (`tests/libretro/state.h:297-443`) already uses real, changing content
(`dev_stereo_image`) precisely because a moving picture is needed to detect a wrong restore. The run-ahead test
should do the same. (The phase-18 core proof `tests/core/test_state_proof.c:1382-1454` also uses the static card
and has the same picture blind spot; its extra value is the `COGMASTER_STOP_FRAME` assertion, which the adapter
test does not have.)
**Fix:** Run the run-ahead order test on a fixture whose picture and audio depend on emulated state, not the test
card — for example load `dev_stereo_image` the way `state_presentation` does, or plumb an owned fixture such as
`boot_to_play.sms` through the test's arguments (as `libretro.host.content` already does). Keep the card only if a
separate test covers the audio-pacing remainder; the equality assertions that back the claim must use content
where frame N differs from frame N+1 and the PCM is non-zero.

### WR-02: `docs/hosted.md` misstates the single-instance run-ahead audio offset

**File:** `docs/hosted.md:62`
**Issue:** The recorded finding is "advanced by two stereo frames ... after the 6,408-byte advance". 6,408 bytes is
4 bytes per stereo sample (L+R), i.e. **1,602 stereo frames**, which is two *emulated video* frames of 801 stereo
frames each. `20-01-SUMMARY.md:58,185` states the same measurement as "1602 stereo frames (2 x 801)". As written,
"two stereo frames" (8 bytes) is wrong by a factor of 801 and reads as a two-sample offset. This is the phase's own
honesty finding, so the number must be exact.
**Fix:** Change to "advanced by 1,602 stereo frames (two emulated frames, 6,408 bytes)". The surrounding sentence
already gives the byte offset, which makes the mistake easy to spot.

## Info

### IN-01: A failed `second_open` dereferences NULL `q_*` pointers

**File:** `tests/libretro/state.h:660-663`, `tests/libretro/host.c:250-333`
**Issue:** `CHECK(second_open(module_path))` is non-fatal (`tests/check.h:13-19`), so when the copy/`dlopen` fails
the test continues to `second_callbacks()`/`q_init()`, which invoke NULL function pointers and crash the test
binary instead of reporting a clean failure. The failure is still non-zero, but the diagnostics (which case failed
and why) are lost.
**Fix:** After `CHECK(second_open(...))`, `if (module2 == NULL) { p_unload_game(); p_deinit(); free(saved); return
1; }` (or make the open fatal), so a broken second module fails with a message rather than a segmentation fault.

### IN-02: The run-ahead session is documented as producing only two `unserialize` lines

**File:** `docs/hosted.md:59-61`
**Issue:** A config-enabled single-instance run-ahead over 60 frames should call `retro_serialize`/`retro_unserialize`
roughly once per frame, so the adapter's new `cogmaster: unserialize` line should appear on the order of 60 times,
not twice. `20-01-SUMMARY.md:214` also reports two lines for the 8-frame level-matrix run. Two lines is weak
positive evidence that run-ahead engaged on every frame rather than only at the start/end; the recorded picture/PCM
equality is then covering fewer frames than the doc implies. No log is committed, so this cannot be checked here.
**Fix:** Confirm from the retained recording/log that the adapter's `unserialize` traffic is continuous for the
whole recorded run (or say explicitly that run-ahead engaged only for the last frames), and adjust the "two
`unserialize` lines" wording to the observed count so the one-off evidence is not overstated.

---

_Reviewed: 2026-12-10T11:33:24Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
