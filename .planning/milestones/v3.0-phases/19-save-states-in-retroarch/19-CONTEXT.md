# Phase 19: Save states in RetroArch - Context

**Gathered:** 2026-12-10
**Status:** Ready for planning

<domain>
## Phase Boundary

Wire the libretro adapter to the Phase 18 public API so a player can save, load and rewind in RetroArch: serialize and
unserialize through `cogmaster_state_size/save/load`, a size cached at load that never changes from load to unload,
`RETRO_MEMORY_SYSTEM_RAM` exported from `cogmaster_get_system_ram`, `.info` claims backed by tests, and the
presentation caches left alone by a load. The adapter is a thin client: no core state code, no format revision, no
behaviour revision change. `tests/retroarch/checkpoint.c` (a shim test) goes. The real RetroArch run and the
`deterministic` claim are phase 20.

</domain>

<decisions>
## Implementation Decisions

### Serialize and unserialize (HOST-01)
- Add one adapter-local `serialize_size`, set from `cogmaster_state_size` after a successful load and zeroed at
  unload; `retro_serialize_size` returns it, so the frontend allocates once and the size is equal after an
  unserialize, after 60 frames and after soft and power resets. Never hardcode 293,510; the size depends on the
  loaded profile and board.
- `retro_serialize` refuses a NULL buffer, a zero cached size or `len < size`; on success it writes exactly the
  state and zeroes `data[size..len)`, so two saves of the same state compare equal. `retro_unserialize` refuses the
  same three conditions; a longer buffer is accepted (RetroArch may pass a padded rewind buffer) and exactly
  `serialize_size` bytes are loaded, ignoring the tail. — **Reversibility:** costly — the length policy is the
  frontend contract and a wrong refusal breaks rewind for every host.
- Do not call `SET_SERIALIZATION_QUIRKS`. No quirk applies; a zero call would only restate the default, and an
  assertion that it was called would prevent no fault.
- The round-trip test runs a straight 60 frames recording per-frame frame and PCM hashes, reloads, saves mid-run,
  loads, and compares the continuation. Profiles: `xrgb8888`, `rgb565` and the Game Gear module.

### SYSTEM_RAM and claims (HOST-02, HOST-03)
- One adapter helper returns the pointer and length only when loaded and the accessor returns OK; both
  `retro_get_memory_data` and `retro_get_memory_size` test `RETRO_MEMORY_SYSTEM_RAM` first and fall through to the
  battery descriptor. Before a load the result is NULL and 0; the pointer is the inline `m->ram`, so it is equal
  across a load, an unload and a reload. Never cache the pointer. — **Reversibility:** costly — an achievements host
  holds this pointer across frames.
- The host-write round trip: after load, assert length 8192, run one frame, write a non-trivial sentinel at RAM
  offset 0x1F00, serialize, overwrite the sentinel in the host view with zeros, unserialize, and assert the sentinel,
  pointer and length return. Also assert size 0 and serialize false before load and after unload.
- `.info` gets `savestate = "true"` and `savestate_features = "serialized"`. The `info_claims` check maps
  `savestate` to `libretro.state.roundtrip` and `savestate_features=serialized` to `libretro.state.system_ram`, keyed
  by `key=value` so a later `deterministic` value cannot ride on the serialized test. One test backs one claim; a
  negative control fails on a claim with no test. — **Reversibility:** costly — a published capability claim.
- README says in one line that save states work and removes save states from the not-supported list.
  `docs/embedding.md` names the memory descriptor and the state calls; `docs/saves.md` distinguishes SYSTEM_RAM from
  a save file; `docs/states.md` gets an "In RetroArch" paragraph; `docs/hosted.md` stops saying the core refuses save
  states. Stay inside the 12 KB README and 38,912-byte doc caps.

### Presentation caches and tests (HOST-04)
- An unserialize leaves `stereo`, `last_eye`, the 3-D hysteresis, `phaser_cursor`, `phaser_aim` and `aim_rect`
  exactly as they were; no reset, no cursor recompute. Resetting them per speculative frame would starve the
  four-frame 3-D hysteresis and make run-ahead teleport the cursor. — **Reversibility:** costly — run-ahead
  composition depends on it.
- `docs/controllers.md` owns the sentence: the cursor starts at content load, resets at reset and unload, an
  unserialize leaves it where it was, and run-ahead advances the cursor and crosshair once per speculative frame, so
  N speculative frames move it N+1 times per shown frame.
- Adapter tests compare the delivered frame hash and the audio hash only; never compare cache fields or raw state
  bytes (the core proof already owns bytes).
- Delete `tests/retroarch/checkpoint.c`, its module target, the `libretro.host.replay` inventory rows and the CI step
  that runs it; lower the measured test floors in `quality.json` in the same commit. Replace the size-zero stubs in
  `tests/libretro/host.c` with the real tests.
- Prove the core is untouched with `git diff --exit-code origin/main...HEAD -- src/state.c include/cogmaster.h`
  (exit 0; the format and behaviour macros live in the header).

### Decided autonomously
- [Serialize] Q: "Call `SET_SERIALIZATION_QUIRKS`?" -> Selected: "No" (reversible — no quirk applies and a zero call
  restates the default).
- [Serialize] Q: "Unserialize a longer buffer?" -> Selected: "Accept it and load exactly the state size" (reversible —
  the frontend may pad a rewind buffer; the state length is fixed).
- [Claims] Q: "Map both `.info` keys to one test?" -> Selected: "One test per claim" (reversible — an unguarded claim
  is the fault the check prevents).
- [Docs] Q: "Where does the run-ahead cursor sentence live?" -> Selected: "docs/controllers.md" (reversible — the
  file already owns the adapter cursor rule and has room under the cap).

</decisions>

<code_context>
## Existing Code Insights

### Reusable Assets
- `libretro/libretro.c` already has the three stub functions, `loaded`, `lr_unload` and the battery memory descriptor.
- `cogmaster_state_size/save/load` and `cogmaster_get_system_ram` are API 15, tested in phase 18.
- `tests/libretro/host.c` already has frame and audio hash helpers; `runner/sha256.c` is linked.
- `tests/cmake/repository.sh` has the `info_claims` awk and a self-test fixture.

### Established Patterns
- The adapter drains audio every frame and never enables trace, so a serialize between frames sees empty queues; the
  Phase 18 load clears them again.
- `.info` claims are one key per line, each mapped to a registered test; the inventory is exact-match and sorted.
- Adapter tests run as portable cases with no fixture where the test card suffices.

### Integration Points
- `libretro/libretro.c`, `libretro/cogmaster_libretro.info.in`, `tests/libretro/{host.c,tests.cmake}`,
  `tests/cmake/repository.sh`, `tests/inventory/ci.txt`, `quality.json`, `README.md`, `docs/{embedding,saves,states,controllers,hosted}.md`.
- `tests/retroarch/checkpoint.c` and its CMake target and inventory rows are removed.

</code_context>

<specifics>
## Specific Ideas

- The size is cached per successful load; the adapter never hardcodes the 293,510-byte test-card value.
- A failed serialize leaves the caller buffer unchanged; zero the tail only after a successful save.
- The base-versus-head proof is a command and an exit status, not a committed log.

</specifics>

<deferred>
## Deferred Ideas

- The real RetroArch run, the `savestate_features` level meanings and the `deterministic` claim are phase 20.
- A `GET_SAVESTATE_CONTEXT` fast path stays deferred (HOST-07) unless phase 20's cost read demands it.
- No netplay claim.

</deferred>
