# Project Retrospective

*A living document updated after each milestone. Lessons feed forward into future planning.*

## Milestone: v1.0 — SMS and Game Gear games play with sound in RetroArch

**Shipped:** 2026-11-09 (release v0.4.0; phase 4 PR #11, release PR #12, audit PR #13)
**Phases:** 4 | **Plans:** 62 | **Sessions:** 37 Runtime Log rows in STATE.md, this close included

### What Was Built
- Phase 1: the whole delivery path before any emulation: library, `cogmaster-run` and libretro core draw a hashed test card, built and released on six platforms plus big-endian and wasm32 lanes, installed into RetroArch by one README line (v0.1.0).
- Phase 2: an own Z80 that matches the public SingleStepTests vectors on every cycle, the tick-lattice bus, the Sega, no-mapper and Codemasters boards, ports, the Pause NMI and the first-fault trace (v0.2.0).
- Phase 3: VDP mode 4 on both machines, the Game Gear window, two pads, regions, battery saves and the compatibility ledger, with owned fixtures playing in a hosted RetroArch (v0.3.0).
- Phase 4: the SN76489 with Game Gear stereo and the YM2413 for the Japanese profile, an exact 801 or 802 samples per frame, `--hash-audio`, and a hosted RetroArch recording against a silent control (v0.4.0).
- 26 of 26 requirements, 399 of 399 tests in the `ci` workflow, frame and audio hashes byte-identical on the eight hosted lanes.

### What Worked
- One pull request, one automated release per phase: four releases (v0.1.0 to v0.4.0) over the 22 days, each merged on green CI, with the audit finding 18 of 18 connections wired and 6 of 6 flows complete.
- Proving the CPU against public vectors before any game ran: the vector suite ran 160,400 executed cases before the VDP existed.
- Owned fixtures with a RAM mailbox and frozen pins in text files, compared on every lane through `hashes.txt`: determinism was shown by equal bytes, not asserted.
- A lockstep oracle for a port: the YM2413 matched the unmodified MIT emu2413 over 2,000,000 seeded samples before it touched the bus, and the run found a real 16-bit overflow in the chip's sum.
- Automation-first verification: the owner verified nothing by hand, and the hosted RetroArch checks stayed inside the 300-line budget.

### What Was Inefficient
- Provisional CI timeouts were set before the code existed. The first hosted run of the phase 4 head failed GCC, MSVC, UBSan and macOS x64 on timeouts, and the windows-arm64 timeout (3 minutes) later failed a main run.
- Review dispositions were not triaged in their phase: phase 1 still has 12 open rows, two of them live warnings (WR-02, WR-04), and phases 2 and 4 carry open info findings.
- Budgets were left at their ceiling: `tests/retroarch` ends at 299 of 300 lines and `docs/testing.md` at 7 bytes of headroom, so the next change must pay for itself.
- Work that was meant to follow a phase did not: the perf gate is still report-only with a `boot_to_play` allow line to 2027-01-07, and nightly lanes have not run on the sound code.
- The README did not move with the scope: its Quick start still covers only the no-content test card.
- The execution chain was one sequential line per phase (62 plans, parallelization off); Phase 4 alone had 15 plans in 15 waves.

### Patterns Established
- Each phase ends in a release: Conventional Commit pull request title, `gh pr merge --auto --squash`, CI run confirmed on the head commit, release pull request confirmed green.
- Evidence is a command, an exit status and a run URL, never a committed log.
- Closed-form unit oracles for chips, owned WLA-DX fixtures for behaviour, frozen hash pins for determinism, and an independent decoder or recording as the control for hosted checks.
- Every repository check ships with a negative control that fails with its named message.

### Key Lessons
1. Measure a CI timeout on the first hosted run of the code it covers before leaving it labelled provisional; a guess from an earlier phase does not hold when the per-frame work grows.
2. Triage review dispositions at the end of the phase that produced them; at milestone close they are debt that has lost its context.
3. When a budget is within a line or a few bytes of its cap, raise or shrink it in the same plan that reaches it, not in the plan that needs one more line.
4. Move the README with the scope in the phase that changes what a user can do, not after the audit.
5. Port third-party logic against a frozen digest of the unmodified original before wiring it to the bus; the oracle found a defect the register tests could not.

### Cost Observations
- Model mix by Runtime Log row: 21 claude-sonnet-5-5 (57%), 8 GPT-6 under Codex (22%), 7 claude-opus-5-5 (19%), 1 claude-fable-5-1 (3%); phase 4 planning used claude-opus-5-5 for the planner.
- Sessions: 37 Runtime Log rows, one GSD step per session.
- Notable: phases 1 and 2 were planned and executed on Opus, phase 3 on Codex and phase 4 on Sonnet; all four passed verification.

### Tech Debt Carried Forward
From `.planning/milestones/v1.0-MILESTONE-AUDIT.md` (status tech_debt, no gaps):
- Phase 1: provisional CI timeouts; untriaged review dispositions (WR-02, WR-04 live); the post-merge CI follow-ups todo (perf gate in report mode, nightly issue path unexercised, no dependabot configuration, wasm32 report-only).
- Phase 2: review findings IN-01 to IN-06 deferred; fuzz targets do not drain audio or the trace log.
- Phase 3: README Quick start covers the test card only.
- Phase 4: `boot_to_play` perf allow line to 2027-01-07; hosted sound check proves non-silence rather than PCM equality; review IN-01 to IN-04 open; be32 and wasm32 audio timings provisional; nightly lanes not yet run on the sound code; `cogmaster_info.audio_channels` and `.fm` read only by tests; third-party SN76489 and YM2413 ROM conformance deferred with no lane.

## Milestone: v2.0 — The whole library

**Shipped:** 2026-11-12 (release v0.12.0; phase 12 PR #33, release PR #34, audit PR #35)
**Phases:** 8 | **Plans:** 94 | **Sessions:** 84 Runtime Log rows in STATE.md since the v1.0 close, this close included

### What Was Built
- Phase 5: the v1.0 debt merged away: timeouts derived from live runs, the perf gate armed, `quality.json` floors and ceilings, Dependabot, the weekly digest and the README's ROM step (v0.5.0).
- Phase 6: the Korean, Zemina, Nemesis, 4 PAK and Hi-Com boards detected hash-first from binary SHA-1 rows, with a bounded scan below a valid header and exit 77 plus a reason for boards that stay unsupported (v0.6.0).
- Phase 7: the 93C46 EEPROM and battery saves that survive a restart in the runner and in a hosted RetroArch, with `.srm` interop only in measured layouts (v0.7.0).
- Phase 8: one pin-level port layer with the Sports Pad, Paddle and 3-D glasses behind a grown, backward-compatible input struct (v0.8.0).
- Phase 9: the Light Phaser, sensed from the emitted pixel at the beam position (v0.9.0).
- Phase 10: BIOS boot from the user's own dump with two firmware legality scans (v0.10.0).
- Phase 11: PAL timing proven on every lane and PAL and Japanese FM rows through the library judge (v0.11.0).
- Phase 12: one honest ledger row per Master System and Game Gear entry at the pin, a bounded compatibility page and `compat.exit` tying `is_experimental` to the judged rows; the flag stays until the owner's own-library run (v0.12.0).
- 49 of 49 requirements, 671 of 671 tests in the `ci` workflow (399 at the v1.0 close); API 9 to 14, state format 11 to 16, behaviour revision 17, and every phase kept the frame and audio pins that existed before it.

### What Worked
- Fan-out discuss with an adversarial pass: the Runtime Log shows five to six advisors plus an adversarial cross-check per discuss step, and the decisions that came out held; the milestone audit found 0 blockers.
- A draft pull request opened early to exercise a CI change before it was on main: the perf gate failed a +4.87 percent change on throwaway draft pull request 18 before it was trusted, and the ledger bridge in `ci.yml` ran on draft pull request #31.
- Code review that found real defects: 118 findings across the eight phases, 2 critical (both fixed), 56 fixed, 62 seeded or skipped with a reason, one fix round per phase against a limit of two.
- One release per phase held: eight phase pull requests and eight release pull requests, each published with 19 assets, each merged on green CI.
- Writing an owner decision into a test instead of a note: the 2026-11-12 decision that `is_experimental` stays until the owner's own run became `compat.exit`, which fails both ways (flag removed with floors unmet, floors met with the flag present).
- Hand-offs kept out of the gates: every VERIFICATION says `human_needed: false`, and the owner's runs are batched into SEED-013, SEED-010 and SEED-009 as `not_run` items.

### What Was Inefficient
- Provisional timeouts needed rework again: the phase 9 gun test went from a provisional 120 s to 20 s, phases 10 and 12 each spent a plan settling timeouts from hosted runs, and at the audit asan, the nightly bench and bench-wasm32 had drifted below twice their slowest run (W1). `hygiene.timeout_comments` reads only the comment format, so CI could not see it.
- Hosted runner DNS flakiness: on the first hosted dispatch of phase 10 the perf, be32 and wasm32 jobs failed at their `apt-get` step three times and on main, which left those legs unproven until a later dispatch.
- The rehearsal cleanup race: the release rehearsal read a deleted tag back once and failed once (SEED-014); it was fixed in a review round, but the rehearsal still adds about six minutes to any pull request that edits `ci.yml` or a release script.
- A flag-removal checklist that was incomplete: the SEED-013 list missed `docs/testing.md` and the page's second Experimental sentence until the audit (W4), and its flag-absent control tree omits both, so that proof is vacuous for them.
- Requirement wording was amended in fourteen requirements to match what could be proven in CI; each amendment landed with its code, but the as-written text lives in per-phase context files, not in one place.

### Patterns Established
- A throwaway draft pull request stacked on the phase branch proves a CI gate before it is on main.
- Every new test ships with a negative-control row, and every user doc claim is scoped by a check (`policy.claims_scoped`, `policy.no_title_table`).
- Owner-bound runs are `not_run` seeds with `human_judgment: true`, batched into one ask, never a requirement and never a gate.
- A timeout is `max(floor, 2 x the slowest hosted second)` from raw seconds over several runs, with the run named beside it.
- One function that returns a status, a message and lines (the exit command, the page) lets a self-test run its controls in process.

### Key Lessons
1. A check that reads only the format of a timeout comment cannot see the number being wrong; verify the arithmetic where it is stated, or re-measure at the end of every phase that adds runtime. This is the second milestone in which timeouts needed rework.
2. Triaging review findings inside the phase that produced them worked: 118 findings, none open and untriaged at the audit, against 12 open rows in phase 1 alone at the v1.0 close.
3. When an owner decision changes what a requirement can claim, put the decision in a command that fails both ways and amend the requirement text in the same plan.
4. A hand-off list is a requirement of its own: walk it against the code in the phase that writes it, because the audit found two lists that named the wrong files or commands (W4, W5).
5. Plan for hosted-runner outages as a normal event: a dispatch that fails at `apt-get` says nothing about the code, so record the leg as unproven and re-run rather than reading it as a failure.

### Cost Observations
- Model mix by Runtime Log row since the v1.0 close: 82 claude-sonnet-5-5 and 2 claude-sonnet-5-5 with a claude-opus-5-5 planner; every row ran under Claude Code.
- Sessions: 84 Runtime Log rows. Phases ran as autonomous sessions on the owner's authorisation, one GSD step per row.
- Notable: token and dollar cost were not measured; no number is claimed.

### Tech Debt Carried Forward
From `.planning/milestones/v2.0-MILESTONE-AUDIT.md` (status tech_debt, no gaps):
- Timeout drift (W1) and the leftover `Timeout: provisional` comments in `tests/fixtures/tests.cmake`; the 188-in-1 status word (W2); 50 Game Gear rows judged as `video=gg` (W3); the flag-removal control tree (W4); BIOS wording (W5); doc and CI claim drift (W6); libretro `pal` with Game Gear content (W7); the default-fm literal in five places (W8).
- Seeds: SEED-007 (phase 5 tooling), SEED-009 (scan thresholds), SEED-010 (pad and phaser leftovers, three judges), SEED-011 (BIOS), SEED-012 (hash-less audio predicate), SEED-013 (own-library run), SEED-014 (PAL and Japanese FM), SEED-015 (whole-list and CI speed).

---

## Milestone: v2.1 — Fewer failing cartridges

**Shipped:** 2026-11-13 (releases v0.14.0 to v0.14.2; phase PRs #40, #42 and #44, release PRs #41, #43 and #45, audit on the milestone branch)
**Phases:** 3 | **Plans:** 15 | **Sessions:** 22 Runtime Log rows in STATE.md since the v2.1 start, this close included

### What Was Built
- Phase 13: a counts-only boot diagnostic (`cogmaster-run --diagnose`, `sh scripts/library.sh diagnose`) with a canary leak scan and five negative controls, run over the owner's library, grouping the 205 failing default-profile rows by cause (v0.14.0).
- Phase 14: the causes fixed or closed with a stated reason, in group-size order: `$FFFC` unused-bit writes, writes to non-register ROM addresses and undriven or undecoded port accesses stopped being recorded as faults; the legacy video-mode rows were closed as not emulated by design; the boots check was shown sound; behaviour revision 18 and no hash pin moved (v0.14.1).
- Phase 15: the owner's library re-run merged through the unchanged ratchet (285 rows from `fail` to `pass`, none lost) and seven drifted CI timeouts re-derived from a fresh 40-run read in one workflow commit (v0.14.2).
- 10 of 10 requirements, 681 of 681 tests in the `ci` workflow (671 at the v2.0 close); API 14 and state format 16 unchanged, behaviour revision 17 to 18.

### What Worked
- Measuring before fixing: the diagnostic grouped 205 rows into a handful of leaves, and one cause (`$FFFC` writes) explained 109 of them, so fixing in group-size order took the diagnose from 205 to 104 to 69 to 49 failing rows with no leaf growing.
- A sourced decision table written before any core edit: each raise site had a decision and a document section, and count gates (D-04, D-07, D-08) meant plans 14-04 and 14-07 changed no code because the evidence did not call for it.
- The leak test as the permission to look: with a canary scan and negative controls over every output channel, the agent ran the diagnostic on dumps it may not read and committed counts, kinds and catalog titles only.
- The ratchet as the safety net for an unproven shift: the Sega bank-shift trace was not taken, and the Phase 15 run merged with no pass row lost, which is the evidence the trace would have been for.
- No target number for flipped rows: the causes decided the count, and a stricter check was never needed.

### What Was Inefficient
- SUMMARY front matter drifted from the rule: `requirements-completed` is empty in 13-01, 13-02 and 14-01 to 14-07, so the three-source matrix read FIX-01 and FIX-03 as partial though both were satisfied.
- Reports were not refreshed when their open item closed: `14-VERIFICATION.md` still reads `human_needed` for a pad press that `14-UAT.md` records as passed, and the Phase 13 verification went stale when Phase 14 changed five files it covers on purpose.
- A fix that removes behaviour did not sweep the prose for it: `docs/audio.md`, `docs/embedding.md` and `docs/runner.md` still describe port faults the core no longer records, and the port classes in `runner/diag_class.h` are dead vocabulary.
- The Phase 14 code-review step was skipped (denied by the auto-mode classifier) and is recorded only as advisory in its VERIFICATION.
- The ledger stamp names the pre-squash commit of PR #44, which is not an ancestor of `main`; the recorded ancestry check held only before the squash.

### Patterns Established
- Counts-only diagnostics: a closed-vocabulary record per item, a reducer that validates every record against fixed patterns, and a leak scan with one negative control per channel.
- A fix phase starts from a decision table (event, decision, document section) and gates every optional change on a measured count.
- Ledger rows carry the core commit that produced them as one `core=` stamp, and a library run is judged by the ratchet, never by hand.
- A timeout is re-derived from a fresh run read in one workflow commit per file, with `hygiene.timeout_comments` as the check.

### Key Lessons
1. When a core change removes a behaviour, grep the docs and the test vocabulary for its name in the same plan; the audit found three docs and a dead class list that the tests could not see.
2. Write `requirements-completed` in the plan that completes the requirement; the audit matrix treats an empty field as partial and a manual read has to override it.
3. Refresh the report when its open item closes: a UAT that passes should rewrite the VERIFICATION body in the same step, not leave `human_needed` for the audit to reconcile.
4. A stamp written before a squash merge names a commit that is not on `main`; record the merge-base or keep the branch until the stamp is replaced.
5. A third of the failing carts were one cause, not 200: group before fixing, and let the largest group set the order.

### Cost Observations
- Model mix by Runtime Log row since the v2.0 close: 17 claude-sonnet-5-5, 2 with sonnet advisors, 2 with a claude-opus-5-5 planner and a claude-haiku-5-5 plan checker (one also with a sonnet researcher), 1 with sonnet reviewer, fixer and verifier; every row ran under Claude Code.
- Sessions: 22 Runtime Log rows, one GSD step per row.
- Notable: token and dollar cost were not measured; no number is claimed.

### Tech Debt Carried Forward
From `.planning/milestones/v2.1-MILESTONE-AUDIT.md` (status tech_debt, no gaps):
- Stale docs and dead vocabulary after the Phase 14 fault removals; empty `requirements-completed` in the Phase 13 and 14 SUMMARYs; the `14-VERIFICATION.md` body; the pre-squash `core=` stamp; the dirty-tree check on the run path of `scripts/library.sh`; advisory WR-02 (`ram=live|still`); the open Phase 15 review items; the reg-0 board question (needs new evidence).
- Seeds: SEED-016 is done; SEED-006 now has the evidence its trigger names (46 failing rows need the legacy modes); SEED-007, SEED-009 to SEED-012, SEED-014 and SEED-015 stay dormant.

---

## Milestone: v2.2 — Legacy video modes

**Shipped:** 2026-11-15 (releases v0.15.0 and v0.15.1; phase PRs #47 and #49, release PRs #48 and #50, audit on `milestone/v2.2-close`)
**Phases:** 2 | **Plans:** 13 | **Sessions:** 20 Runtime Log rows in STATE.md since the v2.2 start, this close included

### What Was Built
- Phase 16: Graphics I and II draw on the Master System 1, Master System 2 and Game Gear in Master System video mode, with the legacy sprite rules (four slots, 8x8 and 16x16, magnification, fifth-sprite and coincidence flags), behaviour revision 19 and state format 17; the fault-vocabulary docs, the dirty-tree refusal and the download retry rode along as plan 1 (v0.15.0).
- Phase 17: the library re-run on `main` merged through the unchanged ratchet (87 rows from `fail` to `pass`, none lost, page pass 1116 and fail 9), the dead diagnose vocabulary pruned once (`diagnose 2`), the drifted timeouts re-derived in one workflow commit, and `scripts/milestone-close.sh` (v0.15.1).
- 16 of 16 requirements, 743 tests in the `ci` workflow (681 at the v2.1 close); API 14 unchanged, behaviour revision 18 to 19, state format 16 to 17.

### What Worked
- Oracles before the renderer: six pinned images, a closed-form pixel oracle and 22 derived sprite-status rows were committed in plan 16-02, so the renderer in 16-04 and the sprite engine in 16-07 were judged against something that could not have been fitted to them.
- One classifier per render call, with the mode 4 output compared byte for byte against base hashes captured first: no shipped pin moved and the instruction gate came out 19.5 percent lower.
- A draft pull request opened after plan 16-03 gave the first hosted perf read before the phase was done, and the second and third pushes each had a green hosted run.
- The ratchet again: the judge ran once in a detached worktree of the phase base, and the result was carried by `git apply` into one commit under a stamp that is an ancestor of `main`, which fixed the v2.1 pre-squash stamp problem.

### What Was Inefficient
- A comment on a persisted layout went false (review WR-01): the comments in `src/internal.h` and `src/state.c` still say the saved-state offsets stay where they were after the sprite slots grew by 8, and no check reads a comment.
- The milestone-close script planned at 45 to 60 lines landed at 103 and stays green only by being classed as operation; the first dispatched run also found a Windows fault in it that the local run had not.
- `release.firmware_scan` took a static library of exactly 262,656 bytes for a firmware image, a size rule applied to a file it was never meant to read; it hit by chance and is not fixed.
- `hygiene.tree` sat at 58.1 s of its 60 s limit before Phase 17 raised it to 75 s, so two plans carried a near-miss note.
- SUMMARY front matter drifted from the rule again: `requirements-completed` is empty in 16-02, 16-03, 16-06 and 16-07, and Phase 16's verification reads stale because Phase 17 changed ten files it covers on purpose.

### Patterns Established
- Write the oracle and the base hashes first, commit them, and only then write the code they judge.
- Carry a judged ledger into the tree by `git apply` from a detached worktree of a known base, so the stamp names a commit that will survive the squash.
- A check script that only reports (`milestone-close.sh`) is operation, not a gate; any size it gains is argued in `tests/policy/repository-checks.txt`.

### Key Lessons
1. A comment about a persisted layout is a claim no test reads; change the layout and the comment in one commit, or put the layout in a test (review WR-01).
2. A scan that classifies files by size must exclude files it can identify by magic (`ar`), or a build can land on a size by chance (`release.firmware_scan`).
3. Tooling plans underestimate by half: budget a script at twice its sketch, and dispatch it on the Windows lane before the phase ends.
4. A phase that edits files an earlier phase's verification covers makes that report stale on purpose; record the acceptance in the audit instead of re-running the verifier (seen at v2.0, v2.1 and v2.2).

### Cost Observations
- Model mix by Runtime Log row: claude-sonnet-5-5 for most steps, with a claude-opus-5-5 planner and a claude-haiku-5-5 plan checker on the planning steps, and research, review and verifier subagents spawned per step.
- Sessions: 20 Runtime Log rows, one GSD step per row.
- Notable: token and dollar cost were not measured; no number is claimed.

### Tech Debt Carried Forward
From `.planning/milestones/v2.2-MILESTONE-AUDIT.md` (status tech_debt, no gaps):
- The false comment on the saved-state offsets, the legacy overflow record the loader accepts, no download timeout in the assembler and tool fetch, `release.firmware_scan` on an exact-size archive, the stale `runner.diagnose` timeout comment, thin reducer coverage beyond `vdpmode=text`, and no ctest for a legacy fixture on native Game Gear through the runner (seeds in SEED-015).
- Owner judgment: keep `milestone-close.sh` as operation with an honest reason, or trim it (103 lines).
- Ledger stamp ancestry has no test, CI step or script row; it stays a manual command by design.

---

## Milestone: v3.0 — States and rewind

**Shipped:** 2026-12-10 (releases v0.16.0, v0.17.0 and v0.18.0; phase PRs #55, #57 and #59, release PRs #56, #58 and #60, audit and close on `milestone/v3.0-close`)
**Phases:** 3 | **Plans:** 16 | **Sessions:** 11 Runtime Log rows in STATE.md since the v3.0 start, this close included

### What Was Built
- Phase 18: the saved state frozen as format 18 and published through API 15 — layout G chosen by a recorded 600-frame matrix (293,510 bytes), one chained CRC over the whole state, distinct size/version/corrupt refusals, a stable writable 8 KiB system-RAM pointer, a 600-frame fork sweep, a byte-coverage proof with six omission controls, `fuzz.state`, and a 16-state rewind ring plus a run-ahead loop in process; the tune-up debt (offset comment, bounded downloads, the firmware-scan `ar` magic skip) rode in plan 1 (v0.16.0).
- Phase 19: libretro serialize and unserialize at a size cached at load and constant from load to unload, `RETRO_MEMORY_SYSTEM_RAM` exported from the accessor with a host-write round trip, the presentation caches left alone by a load, and `.info` `savestate`/`savestate_features` claims each tied to a registered test (v0.17.0).
- Phase 20: the adapter's serialize/speculative/restore/shown order proved in process for one and two instances, `libretro.state.runahead` registered, an agent-run RetroArch 1.22.2 session exercising save, load, rewind, run-ahead and the level matrix, and `savestate_features = "deterministic"` claimed with netplay not claimed (v0.18.0).
- 22 of 22 requirements, 764 tests in the `ci` workflow (743 at the v2.2 close); API 14 to 15, behaviour revision 19 unchanged, state format 17 to 18.

### What Worked
- Freeze first: the format was frozen in Phase 18 before any host could make a state, and every later phase asserted `git diff 048ac2e HEAD -- src/ include/` empty, so "no later phase touches the format" was a check, not a promise.
- A recorded matrix, not an estimate, chose the layout and showed the two smaller candidates failing; the exact size and the per-save/load instruction cost were pinned from a hosted read.
- The audit's independent re-run (30/30) and the integration checker's WIRED verdict made the stale verification flags on Phases 18 and 19 bookkeeping, not doubt, so the close could accept them as in v2.1 and v2.2.
- The resealing patch mode in `fuzz.state` reaches the validator instead of bouncing off the CRC, which is the right shape for a state fuzzer.
- Each phase ran as an autonomous discuss→plan→execute chain and ended in a release; one GSD step per session held for the rest.

### What Was Inefficient
- SUMMARY one-liners were empty for 18-02, 19-05, 20-01 and 20-02, so the milestone tool's auto-extraction stopped at Phase 19 and the Phase 20 achievements had to be written by hand at the close; two SUMMARY frontmatter lines also omitted requirement IDs (STATE-06).
- 19-05-SUMMARY kept pre-refresh figures (762 / a036c80) in its prose after its headline was refreshed to d8e0de2 / 763, a second inconsistency in one file.
- Two REQUIREMENTS statements were superseded by later work and needed reconciliation at close: HOST-03's `serialized` (shipped `deterministic`) and HOST-05's "audio equal to the straight run" (single-instance PCM is two frames ahead).
- A stale Phase 18 `hygiene.format` deferred note stayed in the scanner even though the phase shipped green; it was acknowledged at this close.

### Patterns Established
- Freeze a public format in the first phase and assert the freeze with an empty `git diff <freeze-commit> HEAD -- src/ include/` on every later phase.
- Choose a layout or size by a recorded matrix, pin the exact byte size, and keep a re-save-equal proof beside the fork sweep.
- Fuzz a state loader through a resealing patch mode plus an exact-length raw mode, so mutations reach the validator.
- Back an ordinal feature claim (`serialized` → `deterministic`) with both an in-process test and a real-host run, and state explicitly what is not claimed (netplay).

### Key Lessons
1. A SUMMARY one-liner is a field the milestone tool reads; an empty one silently drops an accomplishment, so write it or the close fills the gap by hand.
2. State a freeze invariant as a command and run it every phase; prose cannot show that no later phase touched the format.
3. Real-host behaviour that is not byte-identical must be documented as observed and the requirement text reconciled, not rounded up to "equal".
4. A deferred note that its own phase resolved should be acknowledged at close; the scanner cannot tell a fixed item from an open one.

### Cost Observations
- Model mix by Runtime Log row: `preset/ivs-flash-sail` and `preset/ivs-flash-sticky` for the phase and close steps, with claude-sonnet-5-5 and claude-haiku-5-5 advisor and verifier subagents on the discuss and audit steps.
- Sessions: 11 Runtime Log rows, one GSD step per row (three autonomous phase chains plus this close).
- Notable: token and dollar cost were not measured; no number is claimed.

### Tech Debt Carried Forward
From `.planning/milestones/v3.0-MILESTONE-AUDIT.md` (status tech_debt, no gaps):
- 18-05 and 18-06 do not list STATE-06 in `requirements-completed`, though its substance is verified.
- 19-05-SUMMARY prose still narrates the pre-refresh 762 / a036c80 figures.
- HOST-03 says `savestate_features = "serialized"` while the shipped `.info` claims `deterministic` (an intentional ordinal superset); HOST-05 says run-ahead audio equals the straight run while real-host single-instance PCM is two frames ahead (documented in `docs/hosted.md`).
- The `libretro.state.*` timeout comments name the hosted run ID, not its URL (info only).

---

## Hands-on play reports

Human evidence, kept separate from the automated gates (rule 6: never a gate; rule 3: no ROM bytes or private paths).

### 2026-12-10 — v0.18.0, Steam Deck (Linux x64)

**Host:** Steam Deck, ES-DE → RetroArch, wired Xbox controller. No original-hardware comparison and no clips.
**Titles:** *Psycho Fox* (Master System, USA/Europe) and *Sylvan Tale* (Game Gear, Japan) — public catalog titles; no
bytes recorded.

- **Psycho Fox:** booted, accepted controller input, and played through the opening stretch with no issue observed.
  The title screen starts with Master System Button 1 or 2. RetroPad Start is the console Pause button (the input
  descriptor labels it "Pause / Start"), which is why Menu/Start initially seemed to do nothing.
- **Sylvan Tale:** the intro completed, movement worked in the first playable area, and the first screen transition
  looked clean. A slot-9 save state was written after the intro; **reloading it is untested**.
- **Not judged:** colour accuracy against hardware, sound balance, long-session behaviour.
- **Backlog:** Game Genie / cheat support would reach later regression scenes faster; the v0.18.0 cheat callbacks
  are empty and `.info` says `cheats = "false"` (SEED-021).

This is the first recorded human play report; it satisfies the SEED-017 ask. It does not change any gate, and a
defect it found would become a seed or a phase input.

---

## Cross-Milestone Trends

### Process Evolution

| Milestone | Sessions | Phases | Key Change |
|-----------|----------|--------|------------|
| v1.0 | 37 | 4 | One phase, one pull request and one release each; automation-first verification |
| v2.0 | 84 | 8 | Fan-out discuss with an adversarial pass; draft pull request early for CI changes; owner hand-offs batched as seeds and kept out of the gates |
| v2.1 | 22 | 3 | Measure first: a counts-only diagnostic grouped the failures, a sourced decision table and count gates decided each fix, and the ratchet judged the re-run |
| v2.2 | 20 | 2 | Oracle first: pinned images, closed-form oracles and base hashes were committed before the renderer, and the ledger stamp was carried from a detached worktree so it stays an ancestor of `main` |
| v3.0 | 11 | 3 | Freeze first: the state format was frozen in Phase 18 and asserted by an empty `git diff` on every later phase; each phase ran as an autonomous chain and ended in a release |

### Cumulative Quality

| Milestone | Tests (ci workflow) | Source lines (src and include) | Hashed lanes |
|-----------|---------------------|--------------------------------|--------------|
| v1.0 | 399 | about 7,700 | 8 hosted lanes, byte-identical |
| v2.0 | 671 | 9,403 in `src` | 8 hosted lanes, byte-identical; no earlier pin moved |
| v2.1 | 681 | 9,386 in `src` | no hash pin moved (behaviour revision 18) |
| v2.2 | 743 | 9,738 in `src` | no shipped hash pin moved (behaviour revision 19, state format 17); 13 legacy rows added to the cross-lane hashes file |
| v3.0 | 764 | 10,239 (src and include) | no shipped hash pin moved (behaviour revision 19, state format 18); eight hash lanes equal and the frozen-format `git diff` empty |

### Top Lessons (Verified Across Milestones)

1. Timeouts set before the code runs need a measurement afterwards, and the check must see the number, not only its comment (v1.0 lesson 1, v2.0 lesson 1, the v2.1 phase 15 re-derivation of seven drifted timeouts and the v2.2 phase 17 re-derivation of three more: seen four times).
2. Triage review findings inside the phase that produced them (v1.0 lesson 2; v2.0 held it with one fix round per phase and no open untriaged finding; v2.1 skipped the Phase 14 code review, recorded as advisory).
3. Not yet repeated across milestones: budgets raised in the plan that reaches them, the README moving with the scope, and a frozen digest of the original before a port.
4. Freeze a public format in the first phase and assert it with a command every later phase (the empty `git diff 048ac2e HEAD -- src/ include/` at v3.0); a promise in prose is not a check.
