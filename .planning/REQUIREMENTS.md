# Requirements: cogmaster v3.0 States and rewind

**Defined:** 2026-11-15
**Core Value:** Master System and Game Gear games behave as they do on the console, identically on every platform, from a small MIT-licensed C library that any host can embed.

## v3.0 Requirements

Requirements for this milestone. Each maps to one roadmap phase. Scope approved by the owner on 2026-11-15 (recommendation:
`.planning/research/NEXT-MILESTONE.md`, refreshed by `.planning/research/v3.0-states/SUMMARY.md`): states, rewind, run-ahead and the
`SYSTEM_RAM` export. No movie format, no runner state flags (deferred by the owner), no freeze of the layout before the layout gate
has run. Every blob-affecting change lands in the first phase, so no later phase touches `src/state.c` or the format revision.

### State format and public API

- [x] **STATE-03**: The saved pixel layout is chosen by a recorded matrix, not by estimate: for each candidate layout, a state saved at every frame for 600 frames and loaded into a fresh instance gives frame and audio hashes equal to the straight run on 192-line pictures, on 224- and 240-line pictures saved mid-picture, on native Game Gear with the LCD frozen after a 240-line frame (with the display on and turned off after the load), with the Light Phaser aim moving, and for `get_frame` straight after a load; the layouts that must fail (all pixel buffers dropped, rows rebuilt without the LCD) are shown failing, and the chosen layout's size and per-state cost are recorded
- [x] **STATE-04**: The state checksum covers the header with the checksum field read as zero, so a changed `frame` or `ticks` is refused, and a saved fault frame later than the saved frame is refused while equal is accepted; each tamper has a negative control
- [x] **STATE-05**: The saved `bus.vdp_at` is removed because nothing reads it, and a saved fault record is validated in full against the table of fault pairs the core records; a test proves every fault the core can record passes the validator and every other pair is refused
- [x] **STATE-06**: A state load clears the pending and dropped trace records, so the per-source monotonic rule in `docs/audio.md` holds after a load; the documentation states that a host drains PCM and trace before saving and after loading, and a fork test with a draining host equals the straight run
- [x] **STATE-07**: The state header's `api_version` is informational (an API bump no longer refuses every saved state), a state is refused only by its format revision, behaviour revision, profile or size, and a refusal reports a distinct status for each class (wrong size, wrong version or profile, corrupt) so a host can say why
- [x] **STATE-08**: A state load never makes a host skip a needed battery flush: the generation a host compares only grows across loads, a test saves, plays, loads and flushes and gets the new save bytes, and `docs/saves.md` says what a load does to battery RAM
- [x] **STATE-09**: A host can size, save and load a state through the public API (`cogmaster_state_size`, `cogmaster_state_save`, `cogmaster_state_load`, API 15) over a caller-owned buffer with no allocation, the size is zero before a load and constant from load to unload, a refused load leaves the instance byte-identical, and `tests/api/v15.c`, `docs/states.md` and the terse header agree; the docs stay inside their byte caps (the over-full `docs/embedding.md` is pruned first)
- [x] **STATE-10**: A host can reach the 8 KiB system RAM through a stable, writable pointer from the public API (named after `cogmaster_get_battery`), which is null and zero before a load, equal across state loads and resets, and covered by a test that a host write between frames survives a save and a load
- [x] **STATE-11**: Determinism is proved by forking: a save and load at every frame for 600 frames equals the straight run on every profile, the EEPROM board, the FM unit and the 224- and 240-line fixtures, with the full sweep native and a named subset on the big-endian and wasm32 lanes, and a state loaded, re-saved and compared is byte-equal
- [x] **STATE-12**: Hidden state cannot hide: a test shows every byte of every saved struct is visited or on a reviewed allowlist (padding included), and an omitted-field control per device must fail the fork test, so the size tripwires' blind spot is closed
- [x] **STATE-13**: A rewind ring of 16 states and a run-ahead loop (single instance and a second instance) run in process on the public API and give frame and audio hashes equal to the straight run; the bytes and instructions per save and per load are recorded from a hosted read of the instruction gate in a draft pull request opened before the phase is complete, and no new allow line is added
- [x] **STATE-14**: A `fuzz.state` target reaches the validator: a patch mode edits chosen fields and reseals the checksum, a raw mode covers sizes zero, under 64 and the maximum, a refusal leaves the instance byte-identical, an accepted state re-saves equal and runs one bounded frame, and replay legs run in `ci`; the target is report-only until it has been green for ten runs
- [x] **STATE-15**: State format 18 and the matching behaviour revision are recorded together once, every shipped frame and audio pin is unchanged (the base-versus-head hashes comparison is equal for every pin), and the state refusal sweep refuses a format 17 state with the new status

### Libretro host

- [x] **HOST-01**: The libretro core serializes and unserializes: the size is cached at load, is constant from load to unload and equal after an unserialize, after 60 frames and after a soft and a power reset, the tail of a larger buffer is zeroed on save, a buffer shorter than the size is refused, and the in-process host test and the size-zero stubs are replaced by tests of the real behaviour
- [x] **HOST-02**: The libretro core exports the system RAM as `RETRO_MEMORY_SYSTEM_RAM` from the same accessor, null and zero before a load, with the pointer equal across a load, and a host write between frames round-trips through serialize and unserialize
- [x] **HOST-03**: The core info file claims `savestate = "true"` and `savestate_features = "serialized"`, the repository check that ties each claim to a test maps `savestate_features` as well (a claim with no test fails), and the README says in one line that save states work
- [x] **HOST-04**: The adapter's presentation caches (the 3-D eye view and the Light Phaser cursor) are left alone by an unserialize, the documentation says run-ahead advances the Light Phaser cursor once per speculative frame, and the tests compare frame and audio hashes only
- [x] **HOST-05**: A real RetroArch, run by the agent, saves and loads a state, rewinds at `serialized`, and runs ahead in single and second-instance modes with frame and audio equal to the straight run, and the run settles the length RetroArch passes to unserialize and the effect of each `savestate_features` level; each is recorded as a command and an exit status, and any recurring round trip stays inside the 300-line RetroArch budget
- [x] **HOST-06**: The core info file claims `savestate_features = "deterministic"` only after the in-process proof (STATE-11, STATE-13) and the RetroArch run (HOST-05) both pass, and the documentation says netplay is not claimed

### Debt and tooling

- [x] **TUNE-18**: The false comment about saved-state offsets in `src/internal.h` and `src/state.c` is corrected, and the legacy overflow record the loader wrongly accepts is refused with a test and a negative control
- [x] **TUNE-19**: The assembler and tool download scripts time out instead of hanging, with a test that a stalled download fails within the bound and a permanent failure still fails
- [x] **TUNE-20**: `release.firmware_scan` no longer reads a static library of exactly 262,656 bytes as firmware, with a test that a real 262,656-byte firmware image is still refused

## Future Requirements

Deferred, tracked but not in the current roadmap.

### States and hosts

- **STATE-16**: Runner state flags (`--state-at-frame`, `--load-state`, `--hash-state`, exit 5 for a rejected state), when a consumer such as Playstead continuation is named
- **STATE-17**: Input movies with lag frames, only with a named consumer; BK2 import needs an inflate seed and zip-bomb caps
- **HOST-07**: A `GET_SAVESTATE_CONTEXT` fast path, only if the cost stays high after the layout gate

### Ledger, judges and machines

- **LEDG-06**: A catalog `video` column for the 50 Game Gear entries MAME runs in Master System mode
- **LEDG-07**: Per-alias `supported` and a reason for `partial` entries
- **PAD-08**: The pad, Light Phaser and BIOS judges and the scan thresholds on the owner's hardware
- **MODE-09**: Text and multicolour modes, only if the diagnose shows 5 or more rows landing on them
- **SG-01**: The SG-1000 and SG-1000 II machine as a thin profile (v3.1)

## Out of Scope

Explicitly excluded. Documented to prevent scope creep.

| Feature | Reason |
|---------|--------|
| Core-side rewind rings, state compression or thumbnails | Rewind is the host's job; the core supplies exact save and load |
| Cross-version state migration or BESS import | Every behaviour revision refuses older states by design; no consumer |
| Honouring `GET_AUDIO_VIDEO_ENABLE` skips | The synth filter state and Light Phaser sprite flags need drawn pixels, so a skip breaks state equality |
| `SET_MEMORY_MAPS` and a cheat API | `SYSTEM_RAM` serves achievements; cheat writes need a decision of their own |
| Variable-size states and the `INCOMPLETE` quirk | libretro forbids size growth after load; the size stays constant |
| A netplay claim | Context 3 needs big-endian integers, and the core's are little-endian and untested over a network |
| Freezing the state layout beyond format 18 | The format is internal until a consumer needs a stable file; each behaviour revision still refuses older states |

## Traceability

Which phases cover which requirements. Updated during roadmap creation.

| Requirement | Phase | Status |
|-------------|-------|--------|
| STATE-03 | Phase 18 | Complete |
| STATE-04 | Phase 18 | Complete |
| STATE-05 | Phase 18 | Complete |
| STATE-06 | Phase 18 | Complete |
| STATE-07 | Phase 18 | Complete |
| STATE-08 | Phase 18 | Complete |
| STATE-09 | Phase 18 | Complete |
| STATE-10 | Phase 18 | Complete |
| STATE-11 | Phase 18 | Complete |
| STATE-12 | Phase 18 | Complete |
| STATE-13 | Phase 18 | Complete |
| STATE-14 | Phase 18 | Complete |
| STATE-15 | Phase 18 | Complete |
| HOST-01 | Phase 19 | Complete |
| HOST-02 | Phase 19 | Complete |
| HOST-03 | Phase 19 | Complete |
| HOST-04 | Phase 19 | Complete |
| HOST-05 | Phase 20 | Complete |
| HOST-06 | Phase 20 | Complete |
| TUNE-18 | Phase 18 | Complete |
| TUNE-19 | Phase 18 | Complete |
| TUNE-20 | Phase 18 | Complete |

**Coverage:**
- v3.0 requirements: 22 total
- Mapped to phases: 22 (Phase 18: 16, Phase 19: 4, Phase 20: 2)
- Unmapped: 0

---
*Requirements defined: 2026-11-15*
*Last updated: 2026-11-15 after roadmap creation (phases 18 to 20)*
