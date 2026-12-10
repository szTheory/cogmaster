---
id: SEED-017
status: dormant
planted: 2026-12-09
planted_during: owner-supplied cross-project advice (2026-12-09)
trigger_when: the next milestone is scoped, or the owner next runs RetroArch
scope: small
audit_acknowledged:
  milestone: v3.0
  at: 2026-12-10
  status: dormant
---

# SEED-017: a human-visible play report

## Why This Matters

Every gate in this repository is automated, and rule 6 makes the owner verify nothing by default. That is the
project's strength, but the owner's cross-project review found the portfolio-wide failure mode: large green test
counts beside no game a human has actually seen playing. Here there is no recorded owner play report; the only
owner-run evidence is a library compatibility run.

A play report is not a test and must not become a gate. It is one owner action: load a known cartridge in RetroArch
with this core, confirm picture, sound and input, and record the title, region, host version and any visible defect
as a sentence. Reference captures stay owner-local and are never committed (rule 3, rule 12).

## What to do

- Ask the owner for one play report after the v3.0 states release, or at the next release they choose.
- Record it in `.planning/RETROSPECTIVE.md` or a counts-only note, with no ROM bytes and no private path.
- A defect it finds becomes a normal seed or phase input, not a verification override.

## What this does not establish

A play report does not prove compatibility across the library, and a missing report does not mean the core is
unplayable. The ledger and the fixtures remain the repeatable evidence.
