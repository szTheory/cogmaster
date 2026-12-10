# Next milestone recommendation: v3.1 "SG-1000 and SC-3000"

Written 2026-12-10 at the v3.1 `/gsd-new-milestone` step, from four lens reports (SG-1000 technical, SG-1000
evidence and licence, libfuturo, debt and tune-up) and one adversarial pass against the code at `b01695a`. Status:
owner-approved scope (four phases). The rolling order lives in `PRODUCT-ROADMAP.md`; the lessons are `CM-*` rows
in `LESSONS.md`.

## Recommendation

v3.1 = the SG-1000 and SC-3000 as machine profiles, in four phases, each ending in a release: (21) tune-up, (22) the
SG-1000 machine and Graphics I/II games, (23) TMS9918 text and multicolour, (24) the SG-1000 library, boards and
docs. Deferred: SEED-018 stronger predicates, SEED-019 libfuturo, the absolute instructions-per-frame ceiling.

## Why this over the others

- **Player value.** It is the only candidate that is a new behaviour a player can see (XFER-047). A libfuturo
  adapter is a compatibility claim whose real-core API is still unmerged on libfuturo's `main` and whose only host
  hard-codes Atari 7800 and Game Boy; SEED-018 is evidence work; SEED-017 is one owner sentence; SEED-020 is a prose
  checker the format-18 freeze has made unnecessary.
- **Reuse.** The Z80, the VDP legacy renderer shipped in v2.2, the bus/beam model, the pin-level controllers, the
  no-mapper cart path and the deterministic frame timing all carry over. The 212 SG facts (`src/cartdb.inc`, public
  flag set), the CC0 `hash/sg1000.xml`, the pin and the 214 catalog rows are already in the tree, and the library
  already hash-identifies an SG-1000 ROM and refuses it at `src/cart.c:329-331`.
- **Legal.** `sg1000.cpp`, `sk1100.cpp`, `tms9928a.cpp`, `sn76496.cpp` and `315_5124.cpp` carry BSD-3 headers at the
  pin; `hash/sg1000.xml` is CC0. `PROVENANCE.md` §2 must add `sg1000.cpp` and `sk1100.cpp` before routine use.

## What the adversarial pass corrected

- The evidence lens said the catalog loses the SG slot; it does not — column 4 keeps `castle`, `dahjee_typea` and
  the rest, and only the seed's mapper field drops it.
- The evidence lens said no SG fact rows exist; `src/cartdb.inc` holds 212 machine-0 facts with the public flag set.
  Only the two compound records are absent. This makes the hash path cheaper than first reported.
- The catalog is 1,676 data rows (821 gg), not 1,677 (822).
- The TMS beam model is not reusable "exactly": the frame-interrupt origin is SMS-specific (`src/bus.c:22-23`).
- The debt lens folded TMS modes 0-3 into the machine phase; the technical and evidence lenses split them out. The
  split is the approved shape, because modes 0-3 are the main scope risk and deserve their own release.

## The honest limits

- "209 of 214 boot" is board arithmetic, not evidence. A no-mapper profile reaches about 190 plain images plus 19
  RAM-window candidates (Dahjee 16, Othello 2, Castle 1); the other 5 are two compound records, Level 3 ×2 and
  Terebi ×1. **0 are verified**, and the 214 ledger rows would be `unknown` without the owner's dumps.
- Text (`0001`) and multicolour (`0100`) still record `UNSUPPORTED_VIDEO_MODE` (`src/vdp_render.c:213-215`), so those
  titles fail `boots` by construction until Phase 23. Static screens also fail `boots` (CM-VIDEO-001), and a wrong
  palette still passes it.
- 1 KiB RAM at `$C000` is sourced; SC-3000's 2 KiB is not in the preparation notes. The keyboard matrix, 8 KiB ROM
  mirroring and the Megacart mappers need a document or the owner's hardware, so they come last and only where a
  source exists.

## Phase sketch

1. **Phase 21 — tune-up (patch release).** The seven cheap tooling faults (`scripts/classify-changes.sh` sentinel,
   `scripts/publish.sh:45` regex grep, `tests/cmake/quality.cmake` integer validation, `scripts/digest.sh` spacing,
   the doc-cap split, `tests/retroarch/compare.c`, the digest list limits), the docs split that unblocks any
   API-adding milestone (CM-DOCS-001), the 40-run timeout re-derivation, Dependabot PR #53, and the
   `PRODUCT-ROADMAP`/`STATE.md` bookkeeping. No `src/` change, so the format-18 freeze is untouched.
2. **Phase 22 — the SG-1000 machine (minor release).** A profile kind (the two-boolean profile cannot express a
   TMS9918A machine), 1 KiB RAM and mirroring, no `$3E`/`$3F`, the TMS VDP port map and power-on registers, the TMS
   palette and backdrop, the discrete SN76489AN (15-bit LFSR, taps `$0003`, reset `$4000`, period 0 `$400`, a fixed
   documented power-on seed), content detection and `.sg`/`.sc`, an owned SG fixture and a closed-form oracle.
   **Player sees:** an SG-1000 Graphics I/II cartridge runs at the right speed, with the right colours and controller
   response. **Surface:** API 16, behaviour 20, state format 19.
3. **Phase 23 — TMS9918 text and multicolour (minor release).** Modes `0001` and `0100` with the mixed and invalid
   decisions stated, owned fixtures and closed-form oracles, the unsupported-mode fault removed on the SG profile
   only. **Player sees:** SC-3000/BASIC text screens and multicolour titles draw instead of a backdrop and a fault.
   **Surface:** behaviour 21; API and state unchanged unless new VDP fields are added.
4. **Phase 24 — SG-1000 library, boards and docs (minor release).** The generator's real status and board for machine
   0, the seed/whole-list/docs extension, 214 ledger rows (unknown unless the owner runs a local library), the
   RAM-window boards (Dahjee 16, Othello 2, Castle 1), a MAME `sg1000` nightly report-only oracle, the docs and a
   hosted RetroArch screenshot from an owned fixture. **Player sees:** a RAM-window cartridge boots and draws its
   title screen. **Surface:** API 17 only if the SC-3000 keyboard lands; state format 20 only if cart-RAM or
   keyboard state lands.

## Riders

- Phase 21: the seven tooling faults and the bookkeeping.
- Phase 24: the SEED-017 owner play-report ask at the release (one sentence in `RETROSPECTIVE.md`, never a gate).
- Close: the HOST-03/05 reconciliation in `RETROSPECTIVE.md`; SEED-020 closed with the rule-7 judgement (the size
  tripwires, the RECORD sweep and the coverage proof already pin the layout).

## Primary sources used

The code and `.planning/preparation/` (SMS-VDP §7, SMS-SYSTEM §3-4, SMS-CARTRIDGES §2-3, SMS-AUDIO §2.4 and the
LFSR rows, HOSTS-AND-INTEGRATION, CONFORMANCE CF.10), the CC0 `hash/sg1000.xml` at the pin, and MAME's BSD-3 headers
at `1d7a454ed79e`. libfuturo was read through the GitHub API: `main` at `fa1908a` is synthetic-only; the real-core
API lives on the unmerged `automation/phase10-linux-player` branch. No GPL source was opened and no ROM or BIOS
bytes were read.
