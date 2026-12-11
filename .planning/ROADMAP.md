# Roadmap: cogmaster

## Milestones

- ✅ **v1.0 SMS and Game Gear games play with sound in RetroArch** — Phases 1-4 (shipped 2026-11-09, releases v0.1.0 to v0.4.0)
- ✅ **v2.0 The whole library** — Phases 5-12 (shipped 2026-11-12, releases v0.5.0 to v0.13.0)
- ✅ **v2.1 Fewer failing cartridges** — Phases 13-15 (shipped 2026-11-13, releases v0.14.0 to v0.14.2)
- ✅ **v2.2 Legacy video modes** — Phases 16-17 (shipped 2026-11-15, releases v0.15.0 and v0.15.1)
- ✅ **v3.0 States and rewind** — Phases 18-20 (shipped 2026-12-10, releases v0.16.0, v0.17.0 and v0.18.0)
- 🚧 **v3.1 SG-1000 and SC-3000** — Phases 21-24 (in progress)

## Phases

<details>
<summary>✅ v1.0 SMS and Game Gear games play with sound in RetroArch (Phases 1-4) — SHIPPED 2026-11-09</summary>

- [x] Phase 1: A test frame in RetroArch (12/12 plans) — completed 2026-10-19
- [x] Phase 2: The CPU matches the public vectors (17/17 plans) — completed 2026-10-20
- [x] Phase 3: Games play in RetroArch (18/18 plans) — completed 2026-10-20
- [x] Phase 4: Sound (15/15 plans) — completed 2026-11-09

Full phase details: `.planning/milestones/v1.0-ROADMAP.md`. Requirements: `.planning/milestones/v1.0-REQUIREMENTS.md`. Audit: `.planning/milestones/v1.0-MILESTONE-AUDIT.md`.

</details>

<details>
<summary>✅ v2.0 The whole library (Phases 5-12) — SHIPPED 2026-11-12</summary>

- [x] Phase 5: Tune-up (14/14 plans) — completed 2026-11-10
- [x] Phase 6: Korean cartridges play (11/11 plans) — completed 2026-11-10
- [x] Phase 7: Saves survive a restart (10/10 plans) — completed 2026-11-10
- [x] Phase 8: Sports Pad, Paddle and 3-D glasses (17/17 plans) — completed 2026-11-11
- [x] Phase 9: Light Phaser (12/12 plans) — completed 2026-11-11
- [x] Phase 10: BIOS boot (11/11 plans) — completed 2026-11-11
- [x] Phase 11: PAL and Japanese FM (9/9 plans) — completed 2026-11-11
- [x] Phase 12: The whole list in the ledger (10/10 plans) — completed 2026-11-12

Full phase details: `.planning/milestones/v2.0-ROADMAP.md`. Requirements: `.planning/milestones/v2.0-REQUIREMENTS.md`. Audit: `.planning/milestones/v2.0-MILESTONE-AUDIT.md`.

</details>

<details>
<summary>✅ v2.1 Fewer failing cartridges (Phases 13-15) — SHIPPED 2026-11-13</summary>

- [x] Phase 13: Why carts fail (5/5 plans) — completed 2026-11-12
- [x] Phase 14: Fix the causes (8/8 plans) — completed 2026-11-13
- [x] Phase 15: Re-run, merge and timeouts (2/2 plans) — completed 2026-11-13

Full phase details: `.planning/milestones/v2.1-ROADMAP.md`. Requirements: `.planning/milestones/v2.1-REQUIREMENTS.md`. Audit: `.planning/milestones/v2.1-MILESTONE-AUDIT.md`.

</details>

<details>
<summary>✅ v2.2 Legacy video modes (Phases 16-17) — SHIPPED 2026-11-15</summary>

- [x] Phase 16: Graphics I and II draw (9/9 plans) — completed 2026-11-14
- [x] Phase 17: Re-run, merge and clean state (4/4 plans) — completed 2026-11-14

Full phase details: `.planning/milestones/v2.2-ROADMAP.md`. Requirements: `.planning/milestones/v2.2-REQUIREMENTS.md`. Audit: `.planning/milestones/v2.2-MILESTONE-AUDIT.md`.

</details>

<details>
<summary>✅ v3.0 States and rewind (Phases 18-20) — SHIPPED 2026-12-10</summary>

- [x] Phase 18: The state format is frozen and public (9/9 plans) — completed 2026-12-10
- [x] Phase 19: Save states in RetroArch (5/5 plans) — completed 2026-12-10
- [x] Phase 20: Run-ahead and the deterministic claim (2/2 plans) — completed 2026-12-10

Full phase details: `.planning/milestones/v3.0-ROADMAP.md`. Requirements: `.planning/milestones/v3.0-REQUIREMENTS.md`. Audit: `.planning/milestones/v3.0-MILESTONE-AUDIT.md`.

</details>

### 🚧 v3.1 SG-1000 and SC-3000 (In progress)

**Milestone goal:** SG-1000 and SC-3000 cartridges and cards run on the same core, as machine profiles, with the
TMS9918 colours, the discrete SN76489AN's 15-bit noise and text and multicolour screens. Four phases, each ending in an
automated release: a tune-up, the SG-1000 machine, the TMS modes, then the ledger, boards and docs. The scope, the
reasoning and the adversarial corrections are in `.planning/research/NEXT-MILESTONE.md`.

- [x] **Phase 21: Tune-up** - The carried tooling and docs debt cleared so the API-adding phases start from correct gates; a patch release with no `src/` change (release type `fix`) (completed 2026-12-10)
- [x] **Phase 22: The SG-1000 machine** - An SG-1000 cartridge runs as the SG-1000 machine through the library, the runner and the libretro core: 1 KiB mirrored RAM, the TMS palette and port map, the discrete SN76489AN, content detection, an owned fixture and a closed-form oracle (release type `feat`) (completed 2026-12-11)
- [ ] **Phase 23: TMS9918 text and multicolour** - Text (`0001`) and multicolour (`0100`) screens draw with the TMS colours instead of the unsupported-video-mode fault, on the SG-1000 profile only (release type `feat`)
- [ ] **Phase 24: SG-1000 library, boards and docs** - The ledger rows, the RAM-window boards, a MAME `sg1000` nightly report-only oracle, a hosted screenshot and the docs (release type `feat`)

**Honest limits carried into this milestone.** "209 of 214 SG-1000 catalog images boot" is board arithmetic, not
evidence: a no-mapper profile reaches about 190 plain images plus 19 RAM-window candidates (Dahjee 16, Othello 2,
Castle 1), and 0 are verified until the owner runs their own dumps, so the ledger rows read `unknown` by default.
Text (`0001`) and multicolour (`0100`) still record the unsupported-video-mode fault until Phase 23, so those titles
fail `boots` by construction, and a static screen can fail it even when it draws. SC-3000's 2 KiB RAM, the SK-1100
keyboard, PAL SG-1000 and the Megacart mappers are unsourced and out of scope for this milestone.

## Phase Details

### Phase 21: Tune-up

**Goal**: A patch release that clears the carried tooling and docs debt: every CI timeout re-derived from a fresh
40-run read, the docs budget covering every guide with `docs/conformance.md` split, the release-input classifier and
the quality gate failing closed, the remaining tooling defects fixed with a test each, a Dependabot pull request
auto-merged only against its inspected head, and the measured CI critical path and shipped milestone state written
down. No `src/` change, so the state-format-18 freeze is untouched.
**Depends on**: Nothing
**Requirements**: TUNE-21, TUNE-22, TUNE-23, TUNE-24, TUNE-25, TUNE-26, TUNE-27
**Success Criteria** (what must be TRUE):
  1. Every CI job timeout equals twice its slowest live run from a fresh 40-run read, the run ID is recorded beside it, no timeout is lowered between the phase base and head, and `hygiene.timeout_comments` exits 0 on the phase head
  2. The docs budget covers every guide, `docs/hardware/*.md` included, and `docs/conformance.md` is split so every guide sits under one cap with headroom, proven by the docs cap check exiting 0
  3. A pull request whose file listing cannot be fetched is classified `unknown` so a release-pipeline change cannot merge without its rehearsal, and a null, empty or non-integer ceiling or floor in `quality.json` fails the gate instead of silently disabling it, each with a negative control
  4. The remaining tooling defects are fixed, each with a test that `cmake --workflow --preset ci` runs: release asset names compared literally, the digest's run-count spacing and list limits, and the screenshot helper's header and small-image control
  5. A green, mergeable Dependabot pull request receives an auto-merge request bound to its inspected head commit (the workflow's status is not taken as the request); the maintaining guide names the measured CI critical path and the planning docs name the shipped milestone state with no stale todo or roadmap line; and the phase's diff leaves `src/` and `include/` untouched
**Owner hand-off (not a gate)**: the first ten-minute play check ran on 2026-12-10 (Steam Deck, two titles, no defect observed; `.planning/PLAY-CHECK.md`). At this release, ask for the one untested step — save a state, play on, load it back — and a second session if wanted. Rule 6 keeps it out of verification.
**Rider**: the README says that RetroPad Start is the console's Pause button (the input descriptor labels it "Pause / Start"; the README does not), and the cheat backlog is recorded as SEED-021.
**Plans**: 7/7 plans complete

Plans:
**Wave 1**
- [x] 21-01-PLAN.md — CI job timeouts re-derived from a fresh 40-run read, raise-only

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 21-02-PLAN.md — measured critical path, README button mapping, planning state

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 21-03-PLAN.md — a failed listing classifies unknown and the merge gate fails closed

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 21-04-PLAN.md — a null, empty or non-integer quality limit fails the gate

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 21-05-PLAN.md — docs budget covers every guide; conformance split

**Wave 6** *(blocked on Wave 5 completion)*
- [x] 21-06-PLAN.md — literal asset names, digest spacing and limits, compare helper

**Wave 7** *(blocked on Wave 6 completion)*
- [x] 21-07-PLAN.md — Dependabot auto-merge bound to the inspected head

### Phase 22: The SG-1000 machine

**Goal**: An SG-1000 cartridge runs as the SG-1000 machine through the library, the runner and the libretro core, at
the right speed and with the right colours: a profile kind that can express a TMS9918A machine, 1 KiB of work RAM at
`$C000` mirrored through `$FFFF`, the TMS VDP port map and power-on registers, the TMS palette and backdrop, the
discrete SN76489AN's 15-bit noise, content detection for `.sg` and `.sc`, and an owned fixture judged by a closed-form
oracle. No shipped frame or audio pin moves; the public surface becomes API 16, behaviour revision 20 and state
format 19.
**Depends on**: Phase 21
**Requirements**: SGM-01, SGM-02, SGM-03, SGM-04, SGM-05, SGM-06, SGM-07
**Success Criteria** (what must be TRUE):
  1. An SG-1000 cartridge (a `.sg` or `.sc` file, or a hash-identified ROM) loads and runs as the SG-1000 machine through the library, the runner and the libretro core, with the machine reported in the run and probe output and a test for each path
  2. The profile has 1 KiB of work RAM at `$C000` mirrored through `$FFFF`; the public header exposes the SG-1000 machine constant; and a saved state saves the machine and the RAM length and round-trips the RAM
  3. An SG-1000 cartridge draws with the TMS9918 palette and backdrop, not the SMS legacy palette; the VDP port map has no V/H counter registers and no `$3E`/`$3F`, and a read of an absent port is open bus
  4. The SG-1000 profile's SN76489AN is the discrete chip (15-bit LFSR with taps `$0003`, reset `$4000`, period 0 `$400`, and a fixed documented power-on state), proven by a closed-form PSG test
  5. An owned SG-1000 fixture with Graphics I/II output equals a closed-form oracle on the SG-1000 profile, and every shipped frame and audio pin is unchanged base versus head
**Plans**: 7/7 plans complete

Plans:
**Wave 1**
- [x] 22-01-PLAN.md — the SG-1000 machine kind, API 16, 1 KiB RAM and the TMS port map

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 22-02-PLAN.md — state format 19, the SG RAM length and the reserved tail
- [x] 22-03-PLAN.md — the TMS palette, power-on, masks and frame origin
- [x] 22-04-PLAN.md — the discrete SN76489AN profile constants
- [x] 22-05-PLAN.md — SG detection through the library, runner and libretro

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 22-06-PLAN.md — the owned headerless .sg fixture, oracle and pins

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 22-07-PLAN.md — the base-vs-head pin proof, docs and release note

### Phase 23: TMS9918 text and multicolour

**Goal**: Text (`0001`) and multicolour (`0100`) modes draw with the TMS colours instead of recording the
unsupported-video-mode fault, on the SG-1000 profile only, with the mixed and invalid combinations decided and
documented once and owned fixtures judged by closed-form oracles. Behaviour revision 21; API and state format
unchanged unless new VDP fields are added.
**Depends on**: Phase 22
**Requirements**: TMS-01, TMS-02, TMS-03, TMS-04
**Success Criteria** (what must be TRUE):
  1. A text-mode (`0001`) screen renders 40×24 characters with the 6×8 glyphs and the TMS colours, instead of recording the unsupported-video-mode fault
  2. A multicolour-mode (`0100`) screen renders 64×48 four-pixel blocks with the TMS colours, instead of recording the fault
  3. The mixed and invalid mode combinations each render or fault with a stated reason, the rule is documented once, and a test covers each decision
  4. Owned text and multicolour fixtures equal closed-form oracles on the SG-1000 profile, the fault is removed on the SG profile only (the Master System and Game Gear profiles keep it), and every shipped frame and audio pin is unchanged
**Plans**: TBD

### Phase 24: SG-1000 library, boards and docs

**Goal**: The ledger holds an honest row for every SG-1000 catalog identity, the RAM-window boards load and play
through the core, a MAME `sg1000` nightly lane compares owned fixture output report-only and never gates a release, a
hosted RetroArch run's screenshot equals the runner's crop, and the docs and README state the machine, its unsourced
choices and its limits. The 214 rows read `unknown` without the owner's own dumps; SC-3000's 2 KiB RAM and keyboard,
PAL SG-1000 and the Megacart mappers stay out of scope because no source settles them.
**Depends on**: Phase 23
**Requirements**: SGL-01, SGL-02, SGL-03, SGL-04, SGL-05
**Success Criteria** (what must be TRUE):
  1. The compatibility ledger holds one row for every SG-1000 catalog identity, with an honest status and the board or its reason retained, and the page states how many rows are judged
  2. The SG-1000 RAM-window boards (Dahjee A/B, Othello, Castle) load and play through the core, proven by owned fixtures with a test per board family
  3. A MAME `sg1000` nightly lane compares owned SG-1000 fixture output report-only and never gates a release, with a recorded run naming the lane and its artifact
  4. A hosted RetroArch run loads an owned SG-1000 fixture and its screenshot equals the runner's crop, recorded as a command and an exit status
  5. The docs state the SG-1000 machine's behaviour, its unsourced choices (SC-3000's 2 KiB and the keyboard, PAL, the Megacart mappers) and its limits, and the README names SG-1000 support
**Plans**: TBD

## Progress

| Milestone | Phases | Plans | Status | Shipped |
|-----------|--------|-------|--------|---------|
| v1.0 | 4/4 | 62/62 | Complete | 2026-11-09 |
| v2.0 | 8/8 | 94/94 | Complete | 2026-11-12 |
| v2.1 | 3/3 | 15/15 | Complete | 2026-11-13 |
| v2.2 | 2/2 | 13/13 | Complete | 2026-11-15 |
| v3.0 | 3/3 | 16/16 | Complete | 2026-12-10 |
| v3.1 | 0/4 | 0/TBD | In progress | - |

| Phase | Plans Complete | Status | Completed |
|-------|----------------|--------|-----------|
| 21. Tune-up | 7/7 | Complete    | 2026-12-10 |
| 22. The SG-1000 machine | 7/7 | Complete    | 2026-12-11 |
| 23. TMS9918 text and multicolour | 0/TBD | Not started | - |
| 24. SG-1000 library, boards and docs | 0/TBD | Not started | - |
