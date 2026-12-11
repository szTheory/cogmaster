---
title: "Product roadmap (rolling)"
summary: "Immediate / Near / Mid / Long direction for cogmaster with the evidence and promotion trigger for each horizon; ROADMAP.md is the execution contract, seeds hold the source narratives."
read_when: "At every new-milestone and complete-milestone step, and when a finding changes priorities."
updated: 2026-12-10
---

# Product roadmap (rolling)

`ROADMAP.md` (created at kickoff) is GSD's execution contract for the current milestone. This file carries the
direction beyond it; each horizon names the seed that holds its narrative and the trigger that promotes it.
Planning milestones (v1.0, v2.0, …) are not package versions: packages follow pre-1.0 semver and every phase that
adds a capability publishes a new minor release. Every milestone names a behaviour a player can see (sibling
lesson XFER-047); governance and evidence work rides inside the tune-up phase, never as a milestone of its own.

**Refresh rule.** At each milestone boundary the agent reconciles shipped and partial work, keeps unresolved debt
visible, re-ranks the horizons, records why the order changed or stayed, presents the preferred next scope with
alternatives, and moves only owner-approved scope into Immediate. The file is snapshotted as
`milestones/vX.Y-PRODUCT-ROADMAP.md` at close. Future horizons stay less detailed than the current one.

## Shipped — v1.0 "SMS and Game Gear games play with sound in RetroArch" (v0.1.0 to v0.4.0)

Shipped 2026-11-09 with 26 of 26 requirements, audit status tech_debt and no gaps (`milestones/v1.0-MILESTONE-AUDIT.md`). Four phases, each merged by one pull request and released automatically: (1) a test frame in RetroArch with the
whole delivery path (library, runner, libretro core, six-platform CI, big-endian and wasm32 lanes, attested
releases, install line); (2) the Z80 matches the public SingleStepTests vectors on every cycle, with the bus,
the Sega, no-mapper and Codemasters boards, ports and the Pause NMI; (3) games play in RetroArch: VDP mode 4 on both machines (SMS field
and Game Gear window with its 12-bit palette), two pads, regions, battery saves, self-authored SMS and GG
fixtures with boot-to-play checks, the owner's carts through a local preset, the compatibility ledger;
(4) sound: the PSG with Game Gear stereo and the YM2413 for the Japanese profile, hashes identical on every
platform. Requirements: `milestones/v1.0-REQUIREMENTS.md`. Evidence: `.planning/research/SUMMARY.md`.

**Unresolved debt carried into the next milestone** (none blocking; SEED-007 holds the tune-up): provisional CI timeouts (windows-arm64 failed one main run), the perf gate still in report mode with the `boot_to_play` allow line to 2027-01-07, open review dispositions from phases 1, 2 and 4, the README's missing ROM step, nightly lanes not yet run on the sound code, and third-party sound ROM conformance with no lane.

## Shipped — v2.0 "The whole library" (v0.5.0 to v0.12.0)

Shipped 2026-11-12 with 49 of 49 requirements, audit status tech_debt and no gaps (`milestones/v2.0-MILESTONE-AUDIT.md`). Eight phases, each merged by one pull request and released automatically: (5) the tune-up of the v1.0 debt; (6) the Korean boards, Zemina, Nemesis, 4 PAK and Hi-Com detected hash-first; (7) 93C46 EEPROM and battery saves that survive a restart; (8) Sports Pad, Paddle and 3-D glasses at pin level; (9) the Light Phaser; (10) BIOS boot from the user's own dump; (11) PAL and Japanese FM over the ledger; (12) the whole Master System and Game Gear list in the ledger, with `compat.exit` tying `is_experimental` to the judged rows. The flag stays until the owner's own-library run meets the floors (decision 2026-11-12). Requirements: `milestones/v2.0-REQUIREMENTS.md`.

**Unresolved debt carried into the next milestone** (none blocking): the owner's batched run (SEED-013, with the SEED-010 judges and the SEED-009 thresholds), timeout drift in asan, the nightly bench and bench-wasm32 and the other CI-speed items (SEED-015, SEED-007), BIOS follow-ups (SEED-011), the hash-less audio predicate (SEED-012) and PAL and Japanese FM follow-ups (SEED-014).

## Shipped — v2.1 "Fewer failing cartridges" (v0.14.0 to v0.14.2)

Shipped 2026-11-13 with 10 of 10 requirements, audit status tech_debt and no gaps (`milestones/v2.1-MILESTONE-AUDIT.md`). Three phases, each merged by one pull request and released automatically: (13) a counts-only boot diagnostic in the runner and the library judge, with a leak scan, that grouped the 205 failing default-profile rows by cause; (14) the causes fixed or closed with a stated reason: routine cartridge writes and accesses to ports nothing decodes stopped being faults, the legacy video-mode rows were closed as not emulated by design, the boots check was shown sound, behaviour revision 18 and no hash pin moved; (15) the owner's library re-run merged through the ratchet (285 rows from `fail` to `pass`, none lost, the page at pass 1029 and fail 96) and the drifted CI timeouts re-derived. Requirements: `milestones/v2.1-REQUIREMENTS.md`.

**Unresolved debt carried into the next milestone** (none blocking): stale fault-vocabulary lines in `docs/audio.md`, `docs/embedding.md` and `docs/runner.md`; the reg-0 board question (needs new evidence); the owner's batched hand-offs (SEED-010 judges, SEED-009 thresholds); the rest of SEED-015 and SEED-007 (the SEED-015 ledger rows, and SEED-007's still-open review items: the check-title refusal (WR-02, `scripts/check-title.sh:21`), the candidate-tree ratchet judge (WR-05), the docs-budget comparison mismatch (IN-03), and the digest permission and auto-merge trigger rules (IN-05)); BIOS follow-ups (SEED-011), the hash-less audio predicate (SEED-012) and PAL and Japanese FM follow-ups (SEED-014).

## Shipped — v2.2 "Legacy video modes" (v0.15.0 and v0.15.1)

Shipped 2026-11-15 with 16 of 16 requirements, audit status tech_debt and no gaps (`milestones/v2.2-MILESTONE-AUDIT.md`). Two phases, each merged by one pull request and released automatically: (16) Graphics I and II draw on the Master System 1, Master System 2 and Game Gear in Master System video mode, with the legacy sprite rules, closed-form oracles written before the renderer, behaviour revision 19 and state format 17, every shipped pin unchanged and the instruction gate 19.5 percent lower; the fault-vocabulary docs, the dirty-tree refusal and the download retry rode along as plan 1; (17) the library re-run on `main` merged through the unchanged ratchet (87 rows from `fail` to `pass`, none lost; page pass 1116, fail 9), the dead diagnose vocabulary pruned once, the drifted timeouts re-derived, and `scripts/milestone-close.sh` reporting the clean state. Requirements: `milestones/v2.2-REQUIREMENTS.md`.

**Unresolved debt carried into the next milestone** (none blocking; SEED-015 holds the tooling items): a false comment about saved-state offsets in `src/internal.h` and `src/state.c`; the legacy overflow record the loader accepts; no download timeout in the assembler and tool fetch; `release.firmware_scan` reading a static library of exactly 262,656 bytes as firmware; `milestone-close.sh` at 103 lines classed as operation (owner judgment); the reducer covered end to end only for `vdpmode=text`; the owner's batched hand-offs (SEED-010 judges, SEED-009 thresholds); the reg-0 board question.

## Shipped — v3.0 "States and rewind" (v0.16.0, v0.17.0 and v0.18.0)

Shipped 2026-12-10 with 22 of 22 requirements, audit status tech_debt and no gaps (`milestones/v3.0-MILESTONE-AUDIT.md`). Three phases, each merged by one pull request and released automatically: (18) the state format is frozen as 18 and published through API 15 over a caller-owned buffer, with the pixel layout chosen by a recorded 600-frame matrix, one chained CRC and three distinct refusals, a fork sweep and a byte-coverage proof, in-process rewind and run-ahead, and `fuzz.state`; (19) libretro serialize and unserialize at a size cached at load, the `SYSTEM_RAM` export with a host-write round trip, and `savestate`/`savestate_features` claims each tied to a test; (20) an agent-run RetroArch 1.22.2 session proves save, load, rewind and run-ahead, and the core claims `savestate_features = "deterministic"` (netplay not claimed). Requirements: `milestones/v3.0-REQUIREMENTS.md`.

**Unresolved debt carried into the next milestone** (none blocking; SEED-020 is closed by judgement at v3.1): two requirement-text reconciliations (HOST-03 `serialized` → `deterministic`, HOST-05 single-instance audio two frames ahead), one missing SUMMARY frontmatter line (STATE-06), stale 19-05 prose, and the timeout comments that name a run ID rather than its URL.

## Immediate — v3.1 "SG-1000 and SC-3000" (owner-approved 2026-12-10, phases 21 to 24)

Approved at `/gsd-new-milestone` after a refreshed four-lens research pass and an adversarial check against the code (`research/NEXT-MILESTONE.md`). Phase 21 is the tune-up (seven cheap tooling faults, the docs split that unblocks any API milestone, the 40-run timeout re-derivation, the stuck Dependabot PR, bookkeeping; no `src/` change). Phase 22 is the SG-1000 machine: a profile kind, 1 KiB RAM and mirroring, the TMS VDP port map and power-on registers, the TMS palette, the discrete SN76489AN (15-bit LFSR, taps `$0003`, fixed power-on seed), content detection, and an owned fixture with a closed-form oracle (API 16, behaviour 20, state 19). Phase 23 draws TMS9918 text and multicolour. Phase 24 adds the SG-1000 library (214 rows, `unknown` unless the owner runs a local library), the RAM-window boards, a MAME `sg1000` nightly report-only oracle, the docs and a hosted screenshot. **Honest limit:** "209 of 214 boot" is board arithmetic; a no-mapper profile reaches about 190 plain images plus 19 RAM-window candidates, 0 verified.

## Mid — v3.2 "Stronger ledger evidence" (SEED-018), v4.0 "Measured accuracy" (SEED-003)

v3.2 (conditional): a small ladder of compatibility predicates above `boots`, each with a named fault it prevents and a rights-clean way to compute it, kept as a new kind or column with a migration note and never a silent rewrite (SEED-018). It is evidence work, so it follows a player-visible milestone, not replaces one. **Trigger:** v3.1's ledger phase ships, or a predicate can change a verdict a cartridge actually distinguishes.
v4.0: diagnostic ROMs run on the owner's consoles settle the fitted VDP and PSG constants; nightly oracle lanes against released binaries; the per-dot VDP model only where a measured case needs it. **Trigger:** a stable failing set in the ledger that documentation does not explain, or the owner wants hardware-measured timing.

**Conditional, owner decision:** a libfuturo adapter (SEED-019) belongs in the libfuturo repository, not here, and only after libfuturo merges its real-core API to `main` and tags a release. It is not a cogmaster deliverable under rule 2 unless the owner amends the rule. Re-checked 2026-12-10 with `gh api`: `main` (`fa1908a`) is still synthetic-only; the real-core API is in open PR #1 on `automation/phase3-browser-host` and on the newer `automation/phase10-linux-player` branch. **Trigger:** that PR merges and a release is tagged, plus an owner scope decision. The options and costs are in `.planning/decisions/2026-12-10-libfuturo-adapter.md`.

## Long — browser, movies, v5.0 "Tools" (SEED-004), v6.0 "Everywhere" (SEED-005)

The browser (SEED-008): the library as a zero-import wasm module with a hash test in the repo and the page in a
sibling repo that pins the release asset (DEC.68, owner decision 2026-11-13: rule 2 and DEC.01 stay unchanged). Movies (SEED-002's second
half): an own format only when a named consumer exists; BizHawk import needs an inflate seed and stays out of the
reference sources (use the TASVideos format pages). Hooks, debugger views, `ctypes` docs rather than PyPI or npm
packages; handheld ports and a libretro buildbot listing only after save states exist. **Triggers:** a user ask or
a met instructions-per-frame budget; each seed names its own.

## Decision log

| Date | Change | Why |
|---|---|---|
| 2026-10-18 | Initial horizons set during preparation | Library shares from the CC0 MAME lists (653 SMS, 823 GG, 214 SG-1000 entries at `1d7a454ed79e`); sibling velocity evidence (every phase a release; fixtures chosen at kickoff); owner decisions: SMS + GG in v1.0, SG-1000 as a seed, repo created at preparation |
| 2026-10-18 | The browser build is SEED-008 with a wasm32 hash lane already in phase 1 | Owner: running efficiently in the browser through WebAssembly is very important |
| 2026-11-10 | v1.0 shipped and archived; horizons unchanged, nothing yet moved into Immediate | The order of v2.0 and later was not re-ranked: no new evidence at close, and the next scope needs owner approval at `/gsd-new-milestone` |
| 2026-11-12 | v2.0 shipped and archived; v3.0 stays next in order, nothing moved into Immediate | The owner's own-library run, not a new milestone, is what removes `is_experimental`; no new evidence re-ranks states and movies, the browser or SG-1000, and the next scope needs owner approval at `/gsd-new-milestone` |
| 2026-11-13 | v2.1 shipped and archived; SEED-006 becomes the preferred next step, nothing moved into Immediate | The Phase 14 outcomes show 46 of the 49 remaining failing rows need the legacy modes, which is the trigger SEED-006 names ("already needed for an SMS title in the ledger"); the other horizons were not re-ranked and the next scope needs owner approval at `/gsd-new-milestone` |
| 2026-11-13 | v2.2 "Legacy video modes" recommended for Immediate; v3.0 re-scoped to "States and rewind" and pre-committed as the milestone after it; the SG-1000 machine moved to v3.1; movies and the browser moved to Long | A nine-lens fan-out and an adversarial pass ranked Graphics I and II first on hard evidence and low risk. Player value alone favours states, so the order is the owner's to swap. Movies have no named consumer, and the owner settled the browser question as DEC.68 (the library as wasm here, the page in a sibling repo). Awaiting owner approval at `/gsd-new-milestone` |
| 2026-11-15 | v2.2 shipped and archived; v3.0 "States and rewind" stays the preferred next scope, nothing moved into Immediate | Graphics I and II moved 87 rows from `fail` to `pass` (fail 9 left, 5 of them NTSC rows counted by cause), so the legacy-mode evidence that ranked modes first is spent and the v3.0 trigger fired; the SG-1000 machine stays promotable ahead of v3.0 at low rework cost; the next scope needs owner approval at `/gsd-new-milestone` |
| 2026-11-15 | v3.0 "States and rewind" approved and moved into Immediate | Owner chose the recommended scope and asked for refreshed research; it moved the in-process proof and the `SYSTEM_RAM` accessor into the format phase and left the pixel layout to a measured gate; runner state flags and movies stay deferred |
| 2026-12-10 | v3.0 shipped and archived; v3.1 "SG-1000 and SC-3000" approved and moved into Immediate; libfuturo moved to a conditional owner decision; SEED-018 placed at Mid | Four lens reports plus an adversarial pass ranked SG-1000 first: it is the only player-visible candidate, reuses the Z80, the legacy renderer, the bus model and the cart path, and its facts and CC0 list are already in the tree. The adversarial pass split TMS text/multicolour into its own release and re-baselined "209 of 214" to ~190 plain + 19 RAM-window candidates, 0 verified. libfuturo's real-core API is unmerged and the adapter belongs in that repo; SEED-020 is closed by judgement because the frozen format and the RECORD/coverage proofs already pin the layout |
