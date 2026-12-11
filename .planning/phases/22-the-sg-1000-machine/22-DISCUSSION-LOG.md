# Phase 22: The SG-1000 machine - Discussion Log

> **Audit trail only.** Do not use as input to planning, research, or execution agents.
> Decisions are captured in CONTEXT.md — this log preserves the alternatives considered.

**Date:** 2026-12-10
**Phase:** 22-the-sg-1000-machine
**Areas discussed:** machine kind and API/state, TMS9918A VDP, SN76489AN, memory and detection, fixtures and oracles

---

## Machine kind, API 16 and state format 19

| Option | Description | Selected |
|--------|-------------|----------|
| Append machine enum 4 + internal discriminator | Additive, no public struct change; audit every SMS shortcut | ✓ |
| New public profile-kind field | Clearer model, but ABI churn on a frozen struct | |
| Reuse SMS2 plus flags | No enum change, but the machine is not an SMS | |

**User's choice:** decided autonomously — enum 4 plus an internal discriminator.
**Notes:** API 16 is a macro-only bump; state format 19 adds a body `ram_length`, saves only that many RAM bytes, and appends a 64-byte reserved tail. The exact pair refusal stays.

## TMS9918A VDP

| Option | Description | Selected |
|--------|-------------|----------|
| SG port map `$80-$BF`, no counters or `$3E/$3F`, TMS palette | Matches MAME `sg1000.cpp` and `tms9928a.cpp` | ✓ |
| Keep the SMS legacy palette | Reuses the table, but the colours are the darker Sega approximation | |
| `$BE/$BF` only | Misses the mirrored `$80-$BF` decode | |

**User's choice:** decided autonomously — the MAME-derived port map, palette and power-on state.
**Notes:** The frame interrupt moves to the end of line 192 / start of line 193 for SG only; the palette channel order must be derived from the source and pinned by a known-colour test.

## SN76489AN

| Option | Description | Selected |
|--------|-------------|----------|
| One `psg.c`, per-profile constants | 15-bit, `$0003`, `$4000`, period 0 `$400`; SMS path unchanged | ✓ |
| A second `psg_sg.c` | Duplicates the write protocol for four data points | |
| MAME's `sn76489a` parameters | Anomalous constructor; MAME's SG-1000 noise is not an oracle | |

**User's choice:** decided autonomously — one implementation with per-profile constants.
**Notes:** Fixed silent power-on documented as a model; SG state bounds become LFSR ≤ `0x7FFF`, counter ≤ `0x400`.

## Memory map, detection and loader/probe

| Option | Description | Selected |
|--------|-------------|----------|
| 8 KiB buffer + per-instance mask/length | Smallest change; `get_system_ram` reports 1024 on SG | ✓ |
| Shrink the buffer per machine | More invasive; state and bus churn | |
| Regenerate cartdb now | Pulls Phase 24's ledger work forward | |

**User's choice:** decided autonomously — per-instance mask/length; machine-0/slot-0 rows map to SG, board slots still refuse.
**Notes:** `.sg`/`.sc` route by extension in the runner and libretro; the MAME copier-header rule stays and the 24/40 KiB gap is documented.

## Fixtures and oracles

| Option | Description | Selected |
|--------|-------------|----------|
| New headerless 32 KiB `.sg` from the shared scene | Proves `.sg` detection and the TMS palette | ✓ |
| Reuse the `.sms` image with `--machine sg` | Does not prove detection | |
| A `.sc` fixture | SC-3000 limits are out of scope | |

**User's choice:** decided autonomously — a new `.sg` fixture with `PROFILE_SG` oracle, SG hash rows and the subset compare.
**Notes:** The oracle asserts SG differs from SMS2 and GG; every shipped pin must be unchanged base versus head.

---

## Claude's Discretion

Module boundaries and test names within the stated placements; the palette table and frame-origin tick must be sourced and recorded as models.

## Deferred Ideas

- Phase 23 text/multicolour; Phase 24 ledger, boards, MAME lane, docs.
- SC-3000 2 KiB/keyboard, PAL SG-1000, Megacart mappers.
- Widening the copier-header strip; the sprite-Y and fifth-index model questions.
