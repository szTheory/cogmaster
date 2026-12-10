# Roadmap: cogmaster

## Milestones

- ✅ **v1.0 SMS and Game Gear games play with sound in RetroArch** — Phases 1-4 (shipped 2026-11-09, releases v0.1.0 to v0.4.0)
- ✅ **v2.0 The whole library** — Phases 5-12 (shipped 2026-11-12, releases v0.5.0 to v0.13.0)
- ✅ **v2.1 Fewer failing cartridges** — Phases 13-15 (shipped 2026-11-13, releases v0.14.0 to v0.14.2)
- ✅ **v2.2 Legacy video modes** — Phases 16-17 (shipped 2026-11-15, releases v0.15.0 and v0.15.1)
- 🚧 **v3.0 States and rewind** — Phases 18-20 (in progress)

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

### 🚧 v3.0 States and rewind (In progress)

**Milestone goal:** a player can save, load, rewind and run ahead in RetroArch, because the core exposes a deterministic,
fully validated state through a public API. The state format is frozen once, in the first phase, before any host can
make a state; no later phase touches `src/state.c` or the format or behaviour revision. Three phases, each ending in a
release; the scope and its reasoning are in `.planning/research/v3.0-states/SUMMARY.md`. No movie format and no runner
state flags (both deferred by the owner, STATE-16 and STATE-17).

- [x] **Phase 18: The state format is frozen and public** - The pixel layout chosen by a recorded matrix, the review fixes in the blob, API 15 save, size and load with distinct refusals and the system RAM accessor, proven by forking, coverage, an in-process rewind and run-ahead and `fuzz.state`; the debt riders land as the first plan (release type `feat`) (completed 2026-12-10)
- [x] **Phase 19: Save states in RetroArch** - libretro serialize and unserialize over the public API, the `SYSTEM_RAM` export, the `savestate` and `serialized` claims tied to tests, and the presentation caches left alone by a load (release type `feat`) (completed 2026-12-10)
- [x] **Phase 20: Run-ahead and the deterministic claim** - A real RetroArch, run by the agent, saves, loads, rewinds and runs ahead with frame and audio equal to the straight run, and only then does the core info claim `deterministic` (release type `feat`) (completed 2026-12-10)

## Phase Details

### Phase 18: The state format is frozen and public

**Goal**: A host can size, save and load a state through API 15 over its own buffer, and every state it makes plays on
exactly as the straight run would: the pixel layout is the smallest one a recorded matrix shows exact, every
blob-affecting fix lands in state format 18 together with its behaviour revision, a refused state leaves the instance
untouched and says why, and the system RAM is reachable through a stable pointer. Forking, byte coverage, an in-process
rewind ring and run-ahead loop and a `fuzz.state` target prove it before the release. The comment, download-timeout and
firmware-scan debt rides in the first plan so the phase still ends in a release.
**Depends on**: Nothing (first phase of v3.0; v2.2 is shipped as v0.15.1)
**Requirements**: STATE-03, STATE-04, STATE-05, STATE-06, STATE-07, STATE-08, STATE-09, STATE-10, STATE-11, STATE-12, STATE-13, STATE-14, STATE-15, TUNE-18, TUNE-19, TUNE-20
**Success Criteria** (what must be TRUE):
  1. A recorded layout matrix saves at every frame for 600 frames and loads into a fresh instance for each candidate layout, on 192-line pictures, 224- and 240-line pictures saved mid-picture, native Game Gear with the LCD frozen after a 240-line frame (display on, and turned off after the load), a moving Light Phaser aim and `get_frame` straight after a load; the chosen layout equals the straight run in every case, the two layouts that must fail (all pixel buffers dropped, rows rebuilt without the LCD) are shown failing, and the chosen layout's bytes and per-state cost are recorded
  2. A host sizes, saves and loads a state through `cogmaster_state_size`, `cogmaster_state_save` and `cogmaster_state_load` (API 15) over a caller-owned buffer with no allocation; the size is zero before a load and constant from load to unload; a refused load leaves the instance byte-identical and reports a distinct status for wrong size, wrong version or profile, and corrupt; a changed header `frame` or `ticks`, a fault frame later than the saved frame, a fault pair the core never records and the legacy overflow record are each refused with a negative control, while an equal fault frame, every recordable fault and an API-only version difference are accepted; a format 17 state is refused with the new status
  3. Forking at every frame for 600 frames equals the straight run on every profile, the EEPROM board, the FM unit and the 224- and 240-line fixtures (full sweep native, a named subset on the big-endian and wasm32 lanes); a state loaded and re-saved is byte-equal; every byte of every saved struct is visited or on a reviewed allowlist and an omitted-field control per device fails the fork test; a 16-state rewind ring and a run-ahead loop (single instance and a second instance) on the public API equal the straight run; a load clears pending trace records and a draining host's fork equals the straight run; a save, play, load and flush writes the new battery bytes; a host write to system RAM through the accessor (null and zero before a load, the pointer equal across loads and resets) survives a save and a load
  4. `fuzz.state` reaches the validator through a patch mode that reseals the checksum and a raw mode for sizes zero, under 64 and the maximum, with a refusal leaving the instance byte-identical and an accepted state re-saving equal and running one bounded frame, replay legs in `ci` and the target report-only; state format 18 and its behaviour revision are recorded together once and the base-versus-head hashes comparison is equal for every shipped frame and audio pin; the bytes and instructions per save and per load are read from the hosted instruction gate in a draft pull request opened before the phase is complete, with no new allow line
  5. The saved-state offset comment in `src/internal.h` and `src/state.c` is true; the assembler and tool download scripts time out on a stalled download within the bound while a permanent failure still fails; `release.firmware_scan` skips a 262,656-byte static library and still refuses a real 262,656-byte firmware image; `docs/states.md`, `docs/saves.md`, `docs/audio.md` (drain before saving and after loading), the terse public declarations and `tests/api/v15.c` agree, the docs stay inside their byte caps after `docs/embedding.md` is pruned, and `cmake --workflow --preset ci` exits 0 on the phase head

**Plans**: 9/9 plans complete

Plans:
**Wave 1**
- [x] 18-01-PLAN.md — Tracer: API 15 size/save/load and the system-RAM accessor end to end, corrected offset comments, tightened legacy overflow (wave 1)

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 18-02-PLAN.md — Bounded downloads and the ar-magic firmware-scan skip with both controls (wave 2)

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 18-03-PLAN.md — Layout G frozen, `bus.vdp_at` removed, one crop function, and the recorded matrix with the pre-run `get_frame` case (wave 3)

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 18-04-PLAN.md — Chained CRC, informational `api_version`, three refusal statuses, format 18 and the API 15 pins (wave 4)

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 18-05-PLAN.md — Seven-pair fault table, trace cleared on load, battery generation out of the blob, exact size pin (wave 5)

**Wave 6** *(blocked on Wave 5 completion)*
- [x] 18-06-PLAN.md — RECORD coverage, omission controls and the 600-frame fork sweep with resave equality (wave 6)

**Wave 7** *(blocked on Wave 6 completion)*
- [x] 18-07-PLAN.md — 16-state rewind ring and run-ahead in single and second instance, audio drained (wave 7)

**Wave 8** *(blocked on Wave 7 completion)*
- [x] 18-08-PLAN.md — `fuzz.state` patch and raw modes, replay legs on every lane, report-only libFuzzer target (wave 8)

**Wave 9** *(blocked on Wave 8 completion)*
- [x] 18-09-PLAN.md — `docs/states.md`, pruned embedding, hosted cost read, settled timeouts and a green phase head (wave 9)

**Note**: Plans run in the research order: the debt riders first (TUNE-18, TUNE-19, TUNE-20; TUNE-18 touches `src/state.c`, so it cannot ride a later phase), then the layout gate, the blob changes, the public API, the proof, `fuzz.state` and the cost read. Because STATE-03 requires `get_frame` straight after a load to equal the straight run, the chosen layout must pass that case on its own, so RetroArch's paused-load display does not have to be measured before the freeze. The battery counter that a host compares stays out of the restored blob and only grows. The rewind ring is 16 states unless the fork proof needs more. Every new test is in the CI inventory and every gate names the fault it prevents. After this release no phase of the milestone touches `src/state.c`, the format revision or the behaviour revision.

### Phase 19: Save states in RetroArch

**Goal**: A player can save and load a state and rewind in RetroArch, and an achievements host can read the system RAM,
because the libretro core serializes through the public API at a size that never changes from load to unload, exports
`RETRO_MEMORY_SYSTEM_RAM` from the Phase 18 accessor, and claims only what a test backs.
**Depends on**: Phase 18 (its release merged on `main`)
**Requirements**: HOST-01, HOST-02, HOST-03, HOST-04
**Success Criteria** (what must be TRUE):
  1. The libretro core's serialize size is cached at load and equal from load to unload, after an unserialize, after 60 frames and after a soft and a power reset; serialize zeroes the tail of a larger buffer, unserialize refuses a buffer shorter than the size, a serialize and unserialize round trip gives frame and audio hashes equal to the straight run, and the in-process host test and the size-zero stubs are replaced by tests of the real behaviour
  2. `RETRO_MEMORY_SYSTEM_RAM` returns the same pointer and size as the public accessor, null and zero before a load and the pointer equal across a load, and a host write between frames round-trips through serialize and unserialize
  3. The core info file claims `savestate = "true"` and `savestate_features = "serialized"`, the repository check that ties each claim to a test maps `savestate_features` too and fails on a claim with no test (negative control), and the README says in one line that save states work
  4. An unserialize leaves the 3-D eye choice and the Light Phaser cursor as they were, the documentation says run-ahead advances the Light Phaser cursor once per speculative frame, the adapter tests compare frame and audio hashes only, `src/state.c` and the format revision are unchanged base versus head, and `cmake --workflow --preset ci` exits 0 on the phase head

**Plans**: 5/5 plans complete

Plans:
**Wave 1**
- [x] 19-01-PLAN.md — Tracer: cached serialize size, real serialize/unserialize and the first in-process round trip (wave 1)

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 19-02-PLAN.md — Size stability and round trip on every module, presentation caches left alone (wave 2)

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 19-03-PLAN.md — `RETRO_MEMORY_SYSTEM_RAM` from the accessor and a host-write round trip (wave 3)

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 19-04-PLAN.md — `.info` claims with tests, user-facing prose, and the replay shim retired (wave 4)

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 19-05-PLAN.md — Timeouts settled from a hosted lane and a green phase head (wave 5)

**Note**: The adapter is a thin client of `cogmaster_state_*`; no core state code changes here. `tests/retroarch/checkpoint.c` tests the shim rather than the adapter and goes. The open choice of calling `SET_SERIALIZATION_QUIRKS` is settled at the discuss step (low stakes, pick one). If the core's frame or audio after a load depends on anything outside the blob, that is a Phase 18 defect found too late, not a reason to reopen the format here.

### Phase 20: Run-ahead and the deterministic claim

**Goal**: A player can run ahead in RetroArch in single-instance and second-instance modes with the same picture and
sound as the straight run, and the core info claims `deterministic` only because an agent-run RetroArch session and the
Phase 18 in-process proof both show it.
**Depends on**: Phase 19 (its release merged on `main`)
**Requirements**: HOST-05, HOST-06
**Success Criteria** (what must be TRUE):
  1. A real RetroArch, run by the agent, saves and loads a state and rewinds at `serialized` with frame and audio equal to the straight run, each recorded as a command and an exit status
  2. The same RetroArch runs ahead in single-instance and second-instance modes, with audio drained, and its frame and PCM hashes equal the straight run, recorded as a command and an exit status
  3. The run settles the length RetroArch passes to unserialize and what each `savestate_features` level changes, written into the documentation; any round trip kept in CI stays inside the 300-line RetroArch budget that its test checks
  4. The core info file claims `savestate_features = "deterministic"` only with the in-process proof (STATE-11, STATE-13) and the RetroArch run (HOST-05) passing, the repository check ties that claim to a test, the documentation says netplay is not claimed, `src/state.c` and the format revision are unchanged base versus head, and `cmake --workflow --preset ci` exits 0 on the phase head

**Plans**: 2/2 plans complete

Plans:
**Wave 1**
- [x] 20-01-PLAN.md — In-process adapter run-ahead (single and second instance), the unserialize-length log, and the agent-run RetroArch session (wave 1)

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 20-02-PLAN.md — The `deterministic` claim backed by its test, the docs and the netplay limitation, and a green phase head (wave 2)

**Note**: RetroArch's run-ahead call order, second-instance copy and the effect of the `savestate_features` levels rest on low-confidence forum sources until this run; the RetroArch source is GPL and stays closed (rule 1), so only the released binary answers. A check with no recurring value is run once and recorded (rule 6); only a round trip that would catch a recurring regression goes to CI.

## Progress

| Milestone | Phases | Plans | Status | Shipped |
|-----------|--------|-------|--------|---------|
| v1.0 | 4/4 | 62/62 | Complete | 2026-11-09 |
| v2.0 | 8/8 | 94/94 | Complete | 2026-11-12 |
| v2.1 | 3/3 | 15/15 | Complete | 2026-11-13 |
| v2.2 | 2/2 | 13/13 | Complete | 2026-11-15 |
| v3.0 | 0/3 | 0/TBD | In progress | - |

| Phase | Plans Complete | Status | Completed |
|-------|----------------|--------|-----------|
| 18. The state format is frozen and public | 9/9 | Complete    | 2026-12-10 |
| 19. Save states in RetroArch | 5/5 | Complete    | 2026-12-10 |
| 20. Run-ahead and the deterministic claim | 2/2 | Complete    | 2026-12-10 |
