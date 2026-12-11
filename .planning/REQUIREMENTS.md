# Requirements: cogmaster v3.1 "SG-1000 and SC-3000"

**Defined:** 2026-12-10
**Core Value:** Master System and Game Gear games behave as they do on the console, identically on every platform,
from a small MIT-licensed C library that any host can embed.

## v1 Requirements

Requirements for this milestone. Each maps to exactly one roadmap phase.

### Tune-up

- [x] **TUNE-21**: Every CI job timeout is twice its slowest live run from a fresh 40-run read, with the run ID
      recorded beside it, and no timeout is lowered.
- [x] **TUNE-22**: The docs budget covers every guide, `docs/hardware/*.md` included, and `docs/conformance.md` is
      split so every guide sits under one cap with headroom.
- [x] **TUNE-23**: A pull request whose file listing cannot be fetched is classified `unknown`, so a
      release-pipeline change cannot merge without its rehearsal.
- [x] **TUNE-24**: A null, empty or non-integer ceiling or floor in `quality.json` fails the gate instead of
      silently disabling it.
- [x] **TUNE-25**: The remaining tooling defects are fixed, each with a test: release asset names compared
      literally, the digest's run-count spacing and list limits, and the screenshot helper's header and small-image
      control.
- [x] **TUNE-26**: A green, mergeable Dependabot pull request receives an auto-merge request bound to its inspected
      head commit, and the workflow's status is not taken as the request.
- [x] **TUNE-27**: The maintaining guide names the measured CI critical path, and the planning docs name the shipped
      milestone state without stale todo or roadmap lines.

### SG-1000 machine

- [x] **SGM-01**: A user can load an SG-1000 cartridge (`.sg`, `.sc`, or a hash-identified ROM) and the core runs
      it as the SG-1000 machine, through the library, the runner and the libretro core.
- [x] **SGM-02**: The SG-1000 profile has 1 KiB of work RAM at `$C000` mirrored through `$FFFF`, and the saved state
      round-trips it.
- [x] **SGM-03**: An SG-1000 cartridge draws with the TMS9918 palette and backdrop, not the SMS legacy palette.
- [x] **SGM-04**: The SG-1000 VDP port map has no V/H counter registers and no `$3E`/`$3F`, and a read of an absent
      port is open bus.
- [x] **SGM-05**: The SG-1000 profile's SN76489AN is the discrete chip: 15-bit LFSR with taps `$0003`, reset
      `$4000`, period 0 `$400`, and a fixed documented power-on state.
- [x] **SGM-06**: An owned SG-1000 fixture with Graphics I/II output equals a closed-form oracle on the SG-1000
      profile, and no shipped frame or audio pin moves.
- [x] **SGM-07**: The public header exposes the SG-1000 machine constant, and the state format saves the machine and
      the RAM length.

### TMS9918 text and multicolour

- [ ] **TMS-01**: A text-mode (`0001`) screen renders 40×24 characters with the 6×8 glyphs and the TMS colours
      instead of recording the unsupported-video-mode fault.
- [ ] **TMS-02**: A multicolour-mode (`0100`) screen renders 64×48 four-pixel blocks with the TMS colours instead of
      recording the fault.
- [ ] **TMS-03**: The mixed and invalid mode combinations each render or fault with a stated reason, and the rule is
      documented once.
- [ ] **TMS-04**: Owned text and multicolour fixtures equal closed-form oracles on the SG-1000 profile, and every
      shipped frame and audio pin is unchanged.

### SG-1000 library and boards

- [ ] **SGL-01**: The compatibility ledger holds one row for every SG-1000 catalog identity, with an honest status
      and the board or its reason retained, and the page states how many rows are judged.
- [ ] **SGL-02**: The SG-1000 RAM-window boards (Dahjee A/B, Othello, Castle) load and play through the core,
      proven by owned fixtures.
- [ ] **SGL-03**: A MAME `sg1000` nightly lane compares owned SG-1000 fixture output report-only and never gates a
      release.
- [ ] **SGL-04**: A hosted RetroArch run loads an owned SG-1000 fixture and its screenshot equals the runner's crop.
- [ ] **SGL-05**: The docs state the SG-1000 machine's behaviour, its unsourced choices and its limits, and the
      README names SG-1000 support.

## v2 Requirements

Acknowledged but not in this milestone's roadmap.

### Evidence

- **SEED-018**: A ladder of compatibility predicates above `boots`, each with a named fault and a rights-clean
  computation, kept as a new kind or column with a migration note.

### Compatibility

- **SEED-019**: A libfuturo adapter, in the libfuturo repository, after its real-core API merges and the owner
  decides the scope.

## Out of Scope

| Feature | Reason |
|---------|--------|
| SC-3000's 2 KiB RAM and the SK-1100 keyboard | No primary source in hand settles the RAM size or the matrix; a model without a source would be a guess. Revisit when a document or the owner's hardware arrives. |
| Megacart and the remaining Taiwanese multicart mappers | Need a dump or hardware evidence; the Dahjee, Othello and Castle windows are the sourced subset. |
| PAL SG-1000 / SC-3000 | Not documented; the profile refuses PAL like the Game Gear does. |
| SG-1000 BIOS or built-in games | No BIOS exists for the SG-1000; a built-in-game image needs a source and an owner decision. |
| A libfuturo adapter in this repository | Rule 2 names three deliverables; libfuturo's real-core API is unmerged and its adapters live in its own tree. |
| SEED-020 mechanical layout-comment check | Format 18 is frozen, and the size tripwires, the RECORD sweep and the coverage proof already pin the layout; a prose checker is the validator rule 7 rejects. |
| An absolute instructions-per-frame ceiling and a coverage lane | Performance work with no measured fault yet; the gate is armed and its delta reported. |
| Movies, netplay, state compression, the browser page | Out of scope as before; a movie needs a named consumer, netplay needs big-endian and network tests, and the page belongs in a sibling repo. |
| Hardware-measured VDP and PSG constants | v4.0; needs the owner's consoles. |

## Traceability

| Requirement | Phase | Status |
|-------------|-------|--------|
| TUNE-21 | Phase 21 | Complete |
| TUNE-22 | Phase 21 | Complete |
| TUNE-23 | Phase 21 | Complete |
| TUNE-24 | Phase 21 | Complete |
| TUNE-25 | Phase 21 | Complete |
| TUNE-26 | Phase 21 | Complete |
| TUNE-27 | Phase 21 | Complete |
| SGM-01 | Phase 22 | Complete |
| SGM-02 | Phase 22 | Complete |
| SGM-03 | Phase 22 | Complete |
| SGM-04 | Phase 22 | Complete |
| SGM-05 | Phase 22 | Complete |
| SGM-06 | Phase 22 | Complete |
| SGM-07 | Phase 22 | Complete |
| TMS-01 | Phase 23 | Pending |
| TMS-02 | Phase 23 | Pending |
| TMS-03 | Phase 23 | Pending |
| TMS-04 | Phase 23 | Pending |
| SGL-01 | Phase 24 | Pending |
| SGL-02 | Phase 24 | Pending |
| SGL-03 | Phase 24 | Pending |
| SGL-04 | Phase 24 | Pending |
| SGL-05 | Phase 24 | Pending |

**Coverage:**
- v1 requirements: 23 total
- Mapped to phases: 23
- Unmapped: 0 ✓

---
*Requirements defined: 2026-12-10*
*Last updated: 2026-12-10 after the v3.1 roadmap mapped all 23 requirements to phases 21 to 24*
