# Project Research Summary

**Project:** cogmaster v3.0, States and rewind (MIT C17 SMS and Game Gear core: library, runner, libretro core)
**Domain:** Save states, rewind, run-ahead and a SYSTEM_RAM export for a deterministic embeddable core
**Researched:** 2026-11-15
**Confidence:** MEDIUM. Code facts are HIGH, and the disputed ones were re-checked against the tree. The pixel layout is open, and RetroArch behaviour is MEDIUM or LOW.

## Executive Summary

cogmaster already holds most of what v3.0 needs inside the core. One state visitor drives five modes (size, write, validate, apply, record). A load validates the whole state before it writes anything, and the body carries a CRC. The v3.0 job is to freeze that format once, expose three functions and a RAM accessor in API 15, and wire libretro serialize. Rewind and run-ahead are frontend features. The core supplies exact save and load, and tests prove determinism from outside. No report proposes a dependency, and the Stack report says none is needed.

The decision that cannot wait is the layout of the state. Pixel buffers are 291,840 of 317,618 bytes. The Stack spike dropped all three buffers, measured 25,778 bytes, and matched nine fixtures for 120 frames after load. The Architecture and Pitfalls reports show that a 224- or 240-line frame ends mid-picture, so dropping `field` loses rows that change later output. The Features report shows that native Game Gear output reads the LCD buffer, so a frozen 240-line picture is state too. The Architecture layout (124,594 B) fails the frozen case as written. No option in the reports passes every named case. The smallest candidate that does passes all of them at 170,674 B by derived arithmetic, and nobody has run it. This belongs in the phase that freezes the format. The public API ships `cogmaster_state_save` in that same release, so any layout change after it orphans every state a user has made.

The risks sit in the format and the load path rather than in emulation. The highest are a battery-generation alias that can skip a save flush after a load, audio and trace state that a load does not reset, a `sizeof` tripwire that cannot see padding, an `api_version` field that refuses every state on any API bump, and a fuzz target that never reaches validation unless the checksum is resealed. Each one has a named test below.

## Open Decisions and Disagreements

The reports disagree on the pixel layout, the refusal statuses, the battery rule and the harness location. The synthesis found two more gaps that the roadmap has to carry. Each row says who said what and what the tree shows. Decisions 1 to 12 are the agent's to make by the named test (rule 6). Decision 13 is a scope call for the owner.

### 1. Pixel layout (the core disagreement)

Stack measured dropping `field`, `completed.pixels` and `lcd.pixels`: 25,778 B, nine fixtures identical for 120 frames after load. Architecture and Pitfalls found that in 224- and 240-line modes the frame boundary falls mid-picture. `field` differs from `completed` at 47 of 2,400 boundaries, and rows 0 to 192 of `field` hold data that changes later output. Features found that `lcd.pixels` is output state. The tree confirms it: `src/frame.c:128-146` selects `m->lcd.pixels` for native Game Gear output, and `src/vdp_render.c:297-306` freezes that picture for a 240-line frame. The nine spike fixtures are not reported to include a 224/240-line or frozen Game Gear picture, so their agreement says nothing about the two cases the other reports found failing.

Named cases: **(a)** 192-line pictures. **(b)** 224/240-line pictures saved mid-picture, cursor at line 193. **(c)** native Game Gear with the LCD frozen after a 240-line frame. **(d)** `get_frame` straight after a load.

| Layout | Bytes | Per-state CRC at 440 MB/s (derived) | (a) 192 | (b) 224/240 | (c) frozen GG | (d) get_frame after load |
|---|---|---|---|---|---|---|
| S1: Stack spike, all three buffers dropped | 25,778 (measured) | 0.06 ms | exact (spike) | fails | fails (LCD dropped) | blank |
| B: S1 with `lcd.pixels` kept | 71,858 (derived) | 0.16 ms | exact | fails | exact | blank |
| S4: Architecture, keep `field` rows 0 to 192, rebuild `completed` and `lcd` | 124,594 (measured) | 0.28 ms | exact | exact | fails (backdrop or live field shown) | exact in 192-line only |
| D: S4 with `lcd.pixels` kept | 170,674 (derived) | 0.39 ms | exact | exact | exact | blank, so load must define `completed` |
| G: D with `completed` kept | 293,554 (derived) | 0.67 ms | exact | exact | exact | exact |
| E: today's layout, CRC made faster | 317,618 (measured) | 0.72 ms | exact | exact | exact | exact |

Derived sizes add the reports' buffer sizes: `lcd` 46,080, `completed` 122,880, `field` rows 0 to 192 98,816, against the 25,778 B of non-pixel state. The CRC column uses Stack's byte-wise rate of about 440 MB/s.

**Reading the table.** D is the smallest layout that passes (a) to (c). G is the smallest that also passes (d) exactly. E is the fallback with no layout risk. Its only cost is a faster CRC. B and S1 must fail (b), and S4 must fail (c). A matrix that cannot fail on the layout it rejects proves nothing, which is Pitfall 2's lesson again.

**Decision rule.** Run T1 on B, D, G and E, with S1 and S4 as controls. Choose D unless a consumer calls `get_frame` between a load and the next `run_frame`. T3 decides that for RetroArch, and the runner's load path decides it for us. If it does, choose G. Under D, the load must define `completed` (clear it, or derive it from the field rows), or `get_frame` after a load depends on the instance's history.

**Principle (synthesis inference from the reports and rule 4).** Every buffer that the next frame or `get_frame` reads must be in the blob, derived from it, or cleared by load. Otherwise two loads of one state can show different pictures. `field` rows 193 onward carry no data that changes later output, so 193 rows is enough. The behaviour revision stays 19 only if the chosen layout passes (c) and (d) as defined. S1 changes post-load output, so it would need a behaviour bump.

**Tests that settle it.**
- **T1, the matrix.** Use fixtures at 192 lines (SMS and GG), 224 and 240 lines on SMS 2, native GG at 240 lines with the LCD frozen, and native GG at 224 lines. Include the Light Phaser fixture with a moving aim. For each layout, save at every frame for 600 frames, load into a fresh instance, and compare frame and audio hashes with the straight run. Compare with the FULL_FIELD flag set too. Record height and cursor at each boundary so the 47-of-2,400 sample can be reproduced. Assert that no save site stops mid-frame. The public header has one stop reason, `COGMASTER_STOP_FRAME` (`include/cogmaster.h:65`), so public saves are always at a frame boundary, and only internal harnesses could save mid-frame.
- **T2, the frozen LCD.** Save while frozen, load, run N frames, and compare frame hashes with the straight run. Run once with the display enabled and once with it turned off after the load, which is the Stack report's case.
- **T3, the paused load.** One agent-run RetroArch session, recorded as a command and an exit status (rule 11). After a load while paused, does RetroArch show a core picture before the next run? The answer decides between D and G.

### 2. Other decisions

| # | Decision | Positions in the reports | What the tree shows | Settle by |
|---|---|---|---|---|
| 1 | `api_version` in the header | Architecture: informational (a range). Pitfalls: owner call. Stack: silent. | `state.c:112` fixes `api_version` with `fixed()`, so every API bump refuses every state. | P1. Recommend informational. The 17-to-18 bump refuses v17 states anyway, so changing the field now costs nothing. |
| 2 | Refusal statuses | Architecture: no new status, `ERR_ARGUMENT` for every refusal. Features and Pitfalls: distinct classes (size, version or profile, corrupt). | `state.h:37-41` returns `ERR_ARGUMENT` for every refusal. | P1, at API 15. Recommend distinct statuses. The libretro log line and runner exit 5 both need the difference. Skip an inspect call until something needs it. |
| 3 | Battery generation | Features: keep it host-side or bump on load. Pitfalls: do not restore it, or use a non-saved load epoch. Architecture: silent. | `state.c:371` puts `battery_generation` in the blob. Pitfalls cites the runner's flush skip at `runner/save.c:289` (not re-checked). | P1, blob-affecting. Recommend a host-visible counter that stays out of the restored blob and only grows across loads. Add a flush-after-load test and a line in `docs/saves.md`. |
| 4 | `audio_dropped` and trace on load | Pitfalls: a load discards undrained PCM, and IN-04 clears trace on apply. The harness drains before save. | `state.c:157` saves `audio_dropped`. `state.c:473-476` zeroes PCM on APPLY. | P1 (IN-04), plus a drain-before-save-and-load contract in `docs/audio.md`. Recommend keeping the counter in the blob. The fork test failed without draining, so the contract is what keeps it honest. |
| 5 | Adapter presentation caches | Architecture: do not reset on unserialize, because run-ahead would starve the 3-D hysteresis. Stack: reset or document. Pitfalls: document the Light Phaser limit. | `libretro/libretro.c:74` (`stereo`, `last_eye`), `:82` (`phaser_cursor`, `phaser_aim`), `:401` (cursor advances on each `retro_run`). The file says none of this is hashed or saved. | P2. Recommend no reset. Document that run-ahead advances the Light Phaser cursor twice per shown frame. Test PCM and frame hashes only. |
| 6 | `SET_SERIALIZATION_QUIRKS` | Stack: call once in load with 0, and assert it. HOSTS-AND-INTEGRATION (line 79), Features and Pitfalls: do not call it. | Not checked. | P2. Low stakes, so pick one. |
| 7 | `.info` staging | Stack: `savestate` true and `savestate_features` deterministic together. Pitfalls: `serialized` in P2, `deterministic` only after P3 is green. Architecture: claims only after `fuzz.state` and the harness pass. | `libretro/info.in:19` says `savestate = "false"`. The awk at `tests/cmake/repository.sh:88-89` maps only `key = "true"` lines, so `savestate_features` is unguarded. | P2 and P3. Recommend the Pitfalls staging. Extend the awk to map `savestate_features` to a test, in a few lines (rule 7). |
| 8 | `savestate_features` level meanings | Stack: values from the libretro-super example, HIGH. Features: ladder HIGH. Pitfalls: forum-sourced, LOW. Architecture: its search found no source for the key. | Not checked. | P3. Treat the level names and their RetroArch effects as unverified until one agent-run check confirms them. |
| 9 | Rewind ring size | Stack: at most 16 buffers. Architecture: 64. | On layout D, 16 is 2.7 MB and 64 is 10.9 MB (derived). | P1 harness. Recommend 16, unless the fork proof needs 64 frames back. |
| 10 | Where the rewind and run-ahead proof lives | Architecture: after the freeze, in P3. Stack: in-process on the public API, with no libretro, window or device code. | Not checked. | Recommend moving the in-process part into P1. A harness that finds a blob problem after the freeze orphans P2's states. |
| 11 | SYSTEM_RAM accessor: name and phase | Stack: `cogmaster_get_ram` in API 15. Architecture: `cogmaster_get_memory(m, COGMASTER_MEMORY_SYSTEM_RAM, &out)` in API 15. Orchestrator's plan: P2. | The precedent is `cogmaster_get_battery` (`include/cogmaster.h:278`), with the `cogmaster_battery` struct at `:36`. | P1. Recommend shipping the accessor with API 15, so P2 only switches the libretro memory descriptor. Name it after the battery precedent. |
| 12 | Fork-test lanes | Architecture: every profile, EEPROM board, FM unit and 224/240 fixtures. Pitfalls: full sweep native, subset on be32 and wasm32 (CM-CI-001). | `CMakePresets.json` defines the be32 and wasm32 presets. | P1 gate budget. Recommend the subset, named in `tests/inventory/ci.txt`. |
| 13 | Runner state flags | HOSTS-AND-INTEGRATION section 4 plans `--state-at-frame`, `--load-state`, `--hash-state` and exit 5 (state rejected) for v3.0. Features: not in the approved list. | Not in the approved scope. | **Owner decision (scope, not format).** The flags add no blob change. |

Smaller reconciliations, which need no decision:
- **Costs.** Stack gives a save of about 1.0 ms and run-ahead of about 3.2 ms. Architecture gives 0.89 ms and 2.0 ms, and Pitfalls 0.92 ms. Each report measured on one machine. Use the CM-PERF-001 Ir gate in CI, not any report's figure.
- **Lane count.** Features and Pitfalls say eight lanes, and PROJECT.md agrees. HOSTS-AND-INTEGRATION (line 79) says six plus big-endian. Use the presets as the source.
- **Budget.** Stack reports `embedding.md` at 37,204 B against a 38,912 B cap. Prune it before adding `docs/states.md` and the API lines.

## Key Findings

### Recommended Stack

Add nothing (STACK.md). The work is existing code.
- **API 15:** `cogmaster_state_size`, `cogmaster_state_save` and `cogmaster_state_load` are thin forwarders over `src/state.c`. Save writes into the caller's buffer, and nothing allocates.
- **Integrity:** the existing `cogmaster__crc32` is chained over three ranges (IN-07). No new code is needed.
- **libretro:** the vendored `libretro.h` at v1.22.2 stays. Do not re-vendor.
- **SYSTEM_RAM:** the pointer to `m->ram` is an inline 8,192-byte array, so it is stable from create to destroy.
- **Fuzzing:** `fuzz.state` goes into the existing libFuzzer lane. `tests/fuzz` is 68 KB of a 512 KB budget.
- **Rewind and run-ahead proof:** in-process on the public API, hashed with the runner's existing `sha256` and `crc32`.
- **Cost:** the CRC is 0.72 ms of a 1.0 ms save, byte-wise. Slicing-by-4 over the same polynomial is about 15 lines and needs no seed. Use it only if the layout alone is not enough.

### Expected Features

**Must have (table stakes):**
- Public save, size and load over a caller-owned buffer. Size is constant from load to unload and 0 before a load.
- An atomic, fully validated load, so a refusal changes nothing. VALIDATE-then-APPLY already exists.
- Distinct refusal classes (contested, decision 2).
- libretro serialize with `savestate = true` at `serialized`.
- A determinism proof: save and load every frame for 600 frames, and the result equals the straight run.
- `fuzz.state` with replay legs.
- A SYSTEM_RAM export with a stable, writable pointer.

**Should have (differentiators):**
- The state diet, which is the layout decision above and not a free win.
- The `deterministic` claim, backed by in-process run-ahead proof for single and second instance.
- A rewind proof with byte counts per state.
- Ir cost per save and per load.
- A reasoned refusal log line.

**Defer or refuse:**
- Runner `--state-at-frame`, `--load-state` and `--hash-state` (owner decision).
- Movie recording, and core-side rewind rings or compression. Rewind is the host's job.
- Honouring `GET_AUDIO_VIDEO_ENABLE` skips. Synth filter state and Light Phaser sprite flags need drawn pixels.
- Cross-version migration, thumbnails, the cheat API and `SET_MEMORY_MAPS`.
- Variable-size states and the `INCOMPLETE` quirk.
- A netplay claim. Context 3 needs big-endian integers, and ours are little-endian and untested over a network.
- A `GET_SAVESTATE_CONTEXT` fast path, but only if cost stays high after the diet.

### Architecture Approach

One serializer, `state_io` (`src/state.c:748`), driven by the five-mode visitor (`state.h:59`). The public API is three forwarders over it, and libretro is a thin client. Rewind and run-ahead add no core code. Four blob fixes and one header change come with the freeze:
- **IN-07:** the body CRC is chained over bytes 0 to 31, four zero bytes, and bytes 36 to the end. `fault_io` takes the frame and checks `<=`, since equality is legal.
- **IN-02:** delete `vdp_at`, which nothing reads. The pinned size drops from 40 to 32 bytes, and two hot-path stores go.
- **IN-06:** only seven (device, kind) fault pairs are ever recorded, so keep one table with `sio_check`s, and let a test prove every recorded fault passes.
- **IN-04:** APPLY in `synth_io` clears `trace_pending` and `trace_dropped`, next to the PCM zeroing that is already there.
- **api_version:** make it informational. Keep format and behaviour revision as the refusal keys.

### Critical Pitfalls

1. **Layout churn.** `state.c:108-112` demands an exact API version, so every API bump refuses every state. Prevent it with one blob freeze in P1 and an informational `api_version`.
2. **Hidden state.** The `sizeof` tripwires fire on growth only, and padding absorbs additions (bus has 4 spare bytes, psg 5, eeprom 1, vdp 1). In one probe, 8,400 forks showed no mismatch, yet deleting a field visit was caught only for `psg_latch` and `bus_data`, and never for `vdp_buffer`, `z80_q` or `sprite_zoom`. Prevent it with a RECORD coverage test and an omitted-field control per device.
3. **Battery alias.** A load restores `cart.generation`. A flush skipped at an equal generation can drop new save bytes, and a load rolls back in-game save RAM. Prevent it with a monotonic host-visible counter and a flush-after-load test.
4. **Speculative frames.** `audio_dropped` is in the blob and trace is not. Adapter caches advance on each `retro_run`, so run-ahead doubles the Light Phaser cursor speed. Prevent it by draining PCM and trace before save and load, resetting trace on apply, and documenting the adapter limit.
5. **`fuzz.state` never reaches validation.** Mutated bytes fail the size or CRC check first. Prevent it with a patch mode that reseals through `cogmaster__state_seal`, a raw mode for size and CRC refusals, and the two oracles described in P1.

Also: a validator stricter than the emulator (zero refusals in 8,400 forks, but uniform random ROM bytes are shallow, so the hostile probe must turn the display on); the libretro size walk costs about 0.16 ms per call, so cache it at load; and the pixel-buffer rebuild from `completed` fails with a non-zero cursor.

Moderate, from PITFALLS.md: endianness (copy `uint16_t` pixels in bulk bytes, because a `memcpy` of pixels breaks the big-endian lane); one shared crop function; a fork test that is heavy on be32 (CM-CI-001); a preallocated rewind ring; doc caps (CM-DOCS-001); and no state file in the tree.

## Implications for Roadmap

### One freeze, before any state can be made

Blob-affecting changes, all in P1: IN-07, IN-02, IN-06, IN-04; the pixel layout; `api_version`; refusal statuses; the battery counter; and `audio_dropped` placement. No later phase touches `src/state.c` or the format or behaviour revision.

The freeze belongs to P1's release, not P2's. Pitfalls says nobody can make a state before P2, because libretro returns size 0 and the runner writes none. That is true for libretro and the runner. P1 ships `cogmaster_state_save` as public API, though, so embedders can make states from P1, and any blob change after P1 orphans them.

### Phase 1: Format freeze and public API (release: API 15, format 18)

Rationale: each decision above is free now and costly after the release. P1 is the largest phase, so plan it as plans in this order.

1. **Layout gate (T1, T2, T3).** Output: the layout, its bytes, its CRC cost, and the recorded sample. Prevents shipping a layout that loses a visible picture.
2. **Blob changes:** IN-07, IN-02, IN-06, IN-04, the chosen layout with one shared crop function, the informational `api_version`, the battery counter, `audio_dropped` placement, and the refusal statuses. Prevents layout churn (Pitfall 1) and the stale-battery alias (Pitfall 3).
3. **Public API:** `cogmaster_state_size`, `_save` and `_load`, plus the SYSTEM_RAM accessor named after the battery precedent. Add `tests/api/v15.c` (loosen `v14.c` to `>=`), `docs/states.md`, one API line, and the `embedding.md` prune.
4. **Proof:**
   - RECORD coverage: every struct byte is visited or sits on a reviewed allowlist.
   - Fork at every frame for 600 frames on all profiles, the EEPROM board, the FM unit and the 224/240 fixtures. Run the full sweep native and a subset on be32 and wasm32.
   - An omitted-field control per device, which must fail.
   - Save, load and re-save byte-equal.
   - A flush-after-load test.
   - In-process rewind with a ring of 16 and a run-ahead loop, both on the public API.
   - Pins hold frame and audio hashes, not state bytes.
   - Prevents hidden state (Pitfall 2) and a validator stricter than the emulator (Pitfall 3).
5. **`fuzz.state`:**
   - Patch mode: a profile byte, field edits picked from `cogmaster__state_record`, then a reseal.
   - Raw mode: size 0, under 64, and `SIZE_MAX`.
   - Oracles: a refusal leaves the instance byte-identical (`memcmp`, as `fuzz_pad.c` does). An acceptance re-saves equal and runs one bounded frame.
   - Report-only until green for ten runs (DEC.51).
   - Prevents a fuzz target that never reaches validation, and an overread on raw input.
6. **Cost report:** save and load Ir and time, in a draft PR (CM-PERF-001). Prevents an unmeasured cost regression.

Every new test is listed in the CI inventory (rule 5). Each gate names the fault it prevents (rule 7).

### Phase 2: libretro serialize and SYSTEM_RAM (release: `savestate = true`, `savestate_features = serialized`)

- Wire serialize and unserialize. Cache the size at load, zero the tail on serialize, and refuse `len < size` on unserialize, reading exactly `size` bytes. This prevents refusing a padded buffer, since what RetroArch passes is unverified.
- Add a `lr_battery` case for `RETRO_MEMORY_SYSTEM_RAM` (2). Data and size come from the accessor, NULL and 0 before load, and the pointer stays equal across load. This prevents a stale pointer held by achievements or cheats.
- Test that size is constant from load to unload, equal after unserialize, after 60 frames, and after soft and power reset. This prevents size growth, which libretro forbids.
- Delete `tests/retroarch/checkpoint.c`, which tests the shim and not the adapter. Update `tests/libretro/host.c`, which asserts the size-0 stubs.
- Adopt the presentation policy from decision 5.
- In `.info`, set `savestate = "true"` and `savestate_features = "serialized"`. Extend the awk in `tests/cmake/repository.sh` so that `savestate_features` maps to a test. This prevents an unguarded claim.
- Test a host write through the SYSTEM_RAM pointer between frames, and check that it round-trips through save and load (gap 6).
- Do not touch `state.c`.

### Phase 3: Run-ahead through the host, and the deterministic claim (release: `savestate_features = deterministic`)

- Run agent checks against RetroArch, one-off and recorded as a command and an exit status. Cover run-ahead in single and second instance, rewind at `serialized`, the length passed to unserialize under rewind padding, and the effect of the `savestate_features` levels.
- Any recurring round trip goes to CI, inside the 300-line RetroArch cap (rule 7).
- Claim `deterministic` only when the P1 in-process proof and the RetroArch run both pass. This prevents a claim the core cannot back.
- Check that the PCM hash after a load under run-ahead equals the straight run, with audio drained. The libretro guide says many cores leave audio unclean after a load.
- Add a short user-facing README line (rule 5).

### Phase ordering rationale

- The format freezes before any state can be made, and before any harness can change the blob. That is why the in-process proof moves into P1 (decision 10).
- The SYSTEM_RAM accessor is public API, so it ships with API 15 in P1 (decision 11). P2 then only wires libretro.
- The layout comes before the proof, because the fork tests and the fuzz target pin the format.
- P2 before P3: `serialized` needs no more than the P1 proof, and only `deterministic` needs run-ahead evidence.
- Each phase ends in a release (rule 10), and no phase reopens the format.

The orchestrator's proposed labels stand: P1 format and API, P2 libretro and SYSTEM_RAM, P3 run-ahead. Two items move, and the reasons are above: the in-process harness and the SYSTEM_RAM accessor both move into P1.

### Research Flags

Phases needing deeper research during planning:
- **P1, the layout gate:** a measured spike is needed, though not external research. T1 and T2 are the research. Plan the layout as its first plan.
- **P2:** RetroArch's unserialize length under rewind padding, the paused-load display (T3), and the source of the rcheevos oracle (gap 4). These need agent-run checks.
- **P3:** run-ahead call order and second-instance behaviour, which rest on LOW forum sources, and the real effect of each `savestate_features` level.

Phases with standard patterns (skip research):
- **P1, the rest:** the chained CRC, API forwarders, the fork and coverage tests (modelled on the existing state tests) and `fuzz.state` (modelled on `fuzz_pad.c`).
- **P2, the libretro wiring:** the `.info` claim mapping and the memory-descriptor switch, both following existing patterns.

## Confidence Assessment

| Area | Confidence | Notes |
|---|---|---|
| Stack | HIGH on "add nothing" and the code facts. MEDIUM on costs. | Measured on one machine. The CRC and save figures match the code. |
| Features | MEDIUM | The libretro contract is HIGH. RetroArch behaviour is MEDIUM. The `savestate_features` levels are disputed. Table stakes are right, but the layout that makes them true is open. |
| Architecture | MEDIUM | The code facts are HIGH and two were re-checked. Its S4 layout fails frozen Game Gear as written. RetroArch call order is unverified. |
| Pitfalls | HIGH for file:line claims and probes. MEDIUM for libretro. LOW for forum-only points. | The hazard list is the most complete and matches the tree. |

**Overall confidence: MEDIUM.** The code plan is HIGH. The layout is open until T1 to T3 run. Anything RetroArch-specific is MEDIUM or LOW until an agent-run check settles it.

### Gaps to Address

1. **The layout is unmeasured for B, D and G,** and the prevalence of 224/240-line titles is unknown (the ledger does not record height). Handle it by recording height per fixture in T1. The core supports 224 and 240 lines, so the exact test is required either way.
2. **The spike fixtures' heights are not reported.** Handle it by having T1 assert their heights.
3. **The sample composition is not stated.** Pitfalls reports 47 of 2,400 boundaries differing and 198 with a live cursor. Architecture reports the cursor at line 193 at every 224/240 boundary. Both can be true if the sample mixes 192-line fixtures with the others. Handle it by recording the sample in T1.
4. **The rcheevos oracle is not in the tree.** Features and HOSTS-AND-INTEGRATION (line 87) describe a vendored rcheevos resolver as the oracle, but a search of the working tree finds no rcheevos source outside `runner/probe.c`'s comment and the planning documents. Handle it either by adding a pinned MIT seed with a `PROVENANCE.md` row (the pin must answer 200 from `gh api`, rule 12), or by writing the oracle from the address table in HOSTS-AND-INTEGRATION.
5. **RetroArch behaviour is unverified:** the length passed to unserialize under rewind padding, the paused-load display, run-ahead call order, and the second-instance copy (LOW, forum). Only an agent-run session settles these. The RetroArch source is GPL and stays closed (rule 1).
6. **Host writes through the SYSTEM_RAM pointer** between frames (cheats) fall outside the determinism proof. Handle it with the P2 round-trip test in section 2.
7. **Costs differ across reports,** each measured on one machine. Handle them with the CM-PERF-001 Ir gate in CI.
8. **Rule 1 check.** GPGX and Gearsystem appear in FEATURES.md and HOSTS-AND-INTEGRATION only through libretro-core-info metadata. Keep it that way, and open no GPL emulator source. SameBoy (MIT) and ares (ISC) are permissive, but check each file's licence at the pin before copying anything (PROVENANCE.md).
9. **The doc budget is nearly full.** Prune `embedding.md` before adding `docs/states.md` and the API lines.

## Sources

### Research reports (v3.0-states)
- `.planning/research/v3.0-states/STACK.md`
- `.planning/research/v3.0-states/FEATURES.md`
- `.planning/research/v3.0-states/ARCHITECTURE.md`
- `.planning/research/v3.0-states/PITFALLS.md`

### Points re-checked against the tree (read-only, 2026-11-15)
- `src/state.c:112` (api_version fixed), `:157` (audio_dropped), `:371` (battery_generation), `:473-476` (APPLY zeroes PCM), `:781-806` (crop, `lcd` fields).
- `src/state.h:37-41` (one status for every refusal).
- `src/frame.c:74-76` and `:128-146` (native GG output reads `lcd.pixels`).
- `src/vdp_render.c:297-306` (frozen LCD).
- `libretro/libretro.c:74`, `:82`, `:401` (adapter caches) and `:657-674` (serialize stubs).
- `include/cogmaster.h:36`, `:65` (`COGMASTER_STOP_FRAME`), `:198-205` (run result), `:278` (`cogmaster_get_battery`).
- `libretro/info.in:19` (`savestate = "false"`).
- `tests/cmake/repository.sh:88-89` (info_claims awk).
- `CMakePresets.json` (be32, wasm32 presets).
- `PROVENANCE.md` (exists; licence rules).
- `.planning/preparation/HOSTS-AND-INTEGRATION.md` lines 79, 87, 89, 107, 124, 139, 143.
- A grep of the working tree for rcheevos source: none found.

### Primary (HIGH confidence, cited by the reports)
- `libretro.h` at RetroArch v1.22.2, vendored (serialize, quirks, savestate contexts, AV flags).
- https://docs.libretro.com/development/cores/developing-cores/ (size rule; constant offsets help rewind).
- https://docs.libretro.com/guides/runahead/ (single and second instance; audio after load).
- https://github.com/libretro/libretro-super (`dist/info/00_example_libretro.info`, values for `savestate` and `savestate_features`).
- https://llvm.org/docs/LibFuzzer.html (checksums are fuzzer-unfriendly).

### Secondary (MEDIUM or LOW, cited by the reports)
- https://forums.libretro.com (run-ahead and rewind performance; the `savestate_features` levels; the missing save-state options thread), MEDIUM to LOW.
- https://github.com/libretro/libretro-core-info (`.info` metadata for GPGX and Gearsystem only), HIGH for values.
- https://github.com/RetroAchievements/rcheevos (MIT), HIGH for the facts it documents, but no source is in the tree.
- https://github.com/LIJI32/SameBoy (MIT) and https://github.com/ares-emulator/ares (ISC), rewind design comparison only, MEDIUM.
- https://binji.github.io/posts/binjgb-rewind, MEDIUM.

---
*Research completed: 2026-11-15*
*Ready for roadmap: yes, once decisions 1 to 13 are carried as P1 gates and decision 13 is answered by the owner*
