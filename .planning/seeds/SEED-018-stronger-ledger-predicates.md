---
id: SEED-018
status: dormant
planted: 2026-12-09
planted_during: owner-supplied cross-project advice (2026-12-09)
trigger_when: the next ledger or compatibility milestone
scope: medium
audit_acknowledged:
  milestone: v3.0
  at: 2026-12-10
  status: dormant
---

# SEED-018: stronger compatibility predicates than `boots`

## Why This Matters

The ledger has 1,986 rows and 1,978 use the `boots` predicate: a sampled display that changes and no first fault
within 600 frames. That predicate passes a changing but wrong picture and fails a correct static one (CM-VIDEO-001),
so a row flip is not evidence that a mode renders correctly. The owner's cross-project review named this as the
main gap between reported numbers and what a human sees.

## What to do

- Define a small ladder of predicates above `boots`, each with a named fault it prevents and a rights-clean way to
  compute it without a ROM-specific oracle, for example: a frame-hash repeat count, a CRAM/VRAM write-pattern check,
  a sound-transition count, or a first-fault-free window with a minimum drawn-dot count.
- Keep `boots` as the floor; never rewrite existing rows silently. A new predicate is a new column or a new kind
  with a migration note, and the page states how many rows each kind covers.
- Re-run the owner-local library judge only when a new predicate can actually change a verdict; a predicate that
  no cartridge can distinguish is ceremony.

## What this does not establish

A stronger predicate still cannot prove that a specific commercial title plays correctly; only a human play report
(SEED-017) or a title-specific oracle can. Do not turn this into a compatibility campaign (rule 8).
