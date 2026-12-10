---
id: SEED-020
status: dormant
planted: 2026-12-09
planted_during: owner-supplied cross-project advice (2026-12-09)
trigger_when: the phase after the state-format freeze, or the next tune-up
scope: small
audit_acknowledged:
  milestone: v3.0
  at: 2026-12-10
  status: dormant
---

# SEED-020: a mechanical saved-layout comment check

## Why This Matters

Format 17 added an `attr` byte to each sprite slot before `cram` and `vram`, which moved every later offset by 8,
while the comment in `src/internal.h` and `src/state.c` still said the offsets stayed. TUNE-18 corrected the text
by hand in phase 18. The cross-project review's proposal is to make the class of defect mechanical: a comment that
claims a layout should be checked against the layout.

## What to do

- At the format-18 freeze, pin the saved field order (the RECORD pass already emits every name, offset and width).
  Add a small check that the documented order in `src/internal.h` matches the RECORD order, or derive the comment
  block from RECORD in a generated include.
- Keep it proportional (rule 7): a CMake `-P` or a C test, not a prose validator. Name the fault: a comment that
  disagrees with the frozen layout.
- If the freeze makes the comment stable enough that a check costs more than it prevents, record that judgement in
  the phase and leave the text alone.

## What this does not establish

A comment check proves the prose matches the field list, not that the field list is correct; the fork and coverage
proofs own that.
