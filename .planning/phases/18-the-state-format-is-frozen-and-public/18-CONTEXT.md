# Phase 18: The state format is frozen and public - Context

**Gathered:** 2026-12-09
**Status:** Ready for planning

<domain>
## Phase Boundary

Freeze the saved-state format once and expose it: API 15 gets `cogmaster_state_size`, `cogmaster_state_save`,
`cogmaster_state_load` over a caller-owned buffer with no allocation, plus a stable writable pointer to the 8 KiB
system RAM. Every blob-affecting fix lands here, in state format 18, before any host can make a state. The phase
also proves determinism by forking, byte coverage, an in-process rewind ring and run-ahead loop, and `fuzz.state`;
it carries the TUNE-18/19/20 debt riders. No later phase touches `src/state.c`, the format revision or the
behaviour revision. Libretro wiring is phase 19; the real RetroArch run and the `deterministic` claim are phase 20.

</domain>

<decisions>
## Implementation Decisions

### Pixel layout (STATE-03, STATE-15)
- Freeze layout G: keep `field` rows 0 to 192, the full `completed` picture, and `lcd.pixels`. It is the smallest
  layout exact in every required case, including `get_frame` straight after a load in 224- and 240-line modes and
  on native Game Gear with the frozen LCD. — **Reversibility:** one-way — the public `cogmaster_state_save` ships
  in this release, so a later layout change orphans every state a host has made.
- `get_frame` after a load is the deciding case: `src/frame.c` reads `m->completed` (and `m->lcd.pixels` on native
  Game Gear), so layout D fails it. G saves both, so load applies them and defines nothing.
- `field` rows 193 onward are dropped: `render_to(vdp.height)` rewrites them before the next `finish_field`, and a
  192-line picture never shows them. Expected size is about 293,546 B after the `bus.vdp_at` removal; the plan
  measures and pins the exact value, never the derived one.
- One shared crop function: extend `cogmaster__crop` in `src/frame.c` to take the picture height, declare it in
  `src/internal.h`, and call it from `frame.c`, `state.c`, `vdp_render.c` and `vdp.c`.
- T1/T2 matrix: candidate layouts B, S1, S4, D, G and E, saved at every frame for 600 frames and loaded into a
  fresh instance, compared with the straight run on 192-line SMS and GG, 224- and 240-line SMS, native GG at 224
  and 240 lines with the LCD frozen, the Light Phaser with a moving aim, and `get_frame` before any `run_frame`;
  repeat with `COGMASTER_FRAME_FULL_FIELD` and with the display cleared after the load. S1 and S4 are controls and
  must be shown failing. Record height and cursor at every boundary.
- T3 (paused-load display in RetroArch) moves to phase 20's agent-run session; G passes the required cases without
  it, and it is recorded there as a command and exit status.

### Blob and validation (STATE-04 to STATE-08, STATE-15, TUNE-18)
- One chained CRC covers bytes 0 to 31, four zero bytes for the checksum field, and bytes 36 to the end; the
  helper never mutates, so the load buffer stays `const`. A changed `frame` or `ticks` is refused. — **Reversibility:**
  one-way — the checksum definition is part of the frozen format.
- Remove saved `bus.vdp_at` entirely (field, stores, visit, check) and re-pin `sizeof(bus)` from 40 to 32. No other
  saved field is reader-less. — **Reversibility:** one-way — it changes the frozen blob layout.
- One static table of the seven recordable (device, kind) fault pairs; the loader accepts a fault only when
  `present == 0` or the pair is in the table with `width == 8` and `frame <=` the saved frame. A test proves every
  recordable fault passes and every other pair is refused; the legacy overflow record is refused (TUNE-18). —
  **Reversibility:** one-way — it narrows what the frozen format accepts.
- APPLY clears `trace_pending` and `trace_dropped` beside the existing PCM zeroing. `docs/audio.md` states that a
  host drains `cogmaster_get_audio` and `cogmaster_get_audio_trace` before saving and after loading, and that a
  load discards undrained PCM and empties the trace log. — **Reversibility:** costly — the contract is documented
  and tested, so changing it later needs a docs and test sweep.
- `api_version` becomes informational (range-checked only). Refusal keys are format revision, behaviour revision,
  profile and size; `api_version` never refuses. — **Reversibility:** one-way — the header semantics freeze.
- Distinct refusal statuses, appended to `cogmaster_status`: `COGMASTER_STATUS_ERR_STATE_SIZE` (10),
  `COGMASTER_STATUS_ERR_STATE_VERSION` (11), `COGMASTER_STATUS_ERR_STATE_CORRUPT` (12). Wrong size reports SIZE;
  format, behaviour, header size, total size, profile, ROM CRC, BIOS CRC or boot mismatch reports VERSION; magic,
  body CRC or a field out of range reports CORRUPT. The header-only pass runs before the CRC so a format-17 buffer
  of the same size reports VERSION. A refused load leaves the instance byte-identical. — **Reversibility:** one-way
  — status values are append-only public contract.
- Remove `battery_generation` from the blob. On APPLY, advance the generation only when the restored battery span
  differs from the bytes it replaces, so a host that compares generations flushes the restored bytes, while a
  rewind that restores identical bytes does not rewrite the save file every frame. `docs/saves.md` stops claiming
  states include the generation and says what a load does to battery RAM. — **Reversibility:** one-way — the
  generation rule is part of the frozen behaviour.
- Keep `audio_dropped` in the blob, where it is today.
- Bump `COGMASTER_STATE_FORMAT_VERSION` 17 to 18 once; keep `COGMASTER_BEHAVIOUR_REVISION` 19 because no frame or
  audio pin moves. Record format 18 with behaviour revision 19 together once, in `docs/states.md` and the release
  notes. The refusal sweep patches a same-size buffer's format byte to 17 and expects VERSION.
- TUNE-18: correct the saved-state offset comment in `src/internal.h` and `src/state.c` (the three sprite fields are
  appended after `vram`, but each slot gained `attr` before `cram`/`vram`, so later offsets moved at format 17), and
  tighten the legacy overflow check to `legacy ? count == 4 && overflow == scanned : count == 8 && scanned >= 9`,
  with an accepted-neighbour negative control. — **Reversibility:** one-way — it changes which states load.

### Public API (STATE-09, STATE-10)
- `size_t cogmaster_state_size(const cogmaster *m)`; `cogmaster_status cogmaster_state_save(const cogmaster *m,
  void *buf, size_t capacity)`; `cogmaster_status cogmaster_state_load(cogmaster *m, const void *buf, size_t size)`.
  Size is 0 before a load and constant from a successful load to destroy; save writes exactly the state size into
  the caller buffer, leaves the tail untouched and allocates nothing; load requires exactly the state size,
  validates everything and then applies. — **Reversibility:** one-way — the signatures are public API 15.
- `cogmaster_status cogmaster_get_system_ram(const cogmaster *m, uint8_t **data, size_t *length)` after the
  `cogmaster_get_battery` shape. Before a load it returns `ERR_NO_CONTENT` with `*data = NULL` and `*length = 0`;
  a NULL instance returns `ERR_ARGUMENT` with both outputs zeroed; on success `length` is 8192 and the writable
  pointer is `m->ram`, equal across state loads and both resets. — **Reversibility:** one-way — public API 15.
- API 15 bump with `tests/api/v15.c` naming every added symbol, `abi.api_v15` registered in the abi, ci, nofp and
  wasm32 inventories; loosen only the four version-number asserts in `tests/api/v14.c` to `>=`, keeping every
  `offsetof` and `sizeof` pin exact. — **Reversibility:** one-way — the API version is public.
- New `docs/states.md` carries the behaviour prose; the header stays terse. Prune `docs/embedding.md` first: the
  release-archive/pkg-config block and the version changelog compress to a pointer. Keep the names list that
  `docs.api_names` scans, and add `states.md` to that check's document list.

### Proof, rewind, run-ahead, fuzz (STATE-11 to STATE-14)
- Fork proof: one `core.state.fork` test saves at every frame for 600 frames, loads into a fresh instance, runs one
  frame plus `get_frame`, and compares frame and drained-PCM hashes with the straight run. Full sweep natively over
  every profile, the EEPROM board, the FM unit and the 192/224/240 fixtures; a named five-case subset when
  `CMAKE_CROSSCOMPILING` is set (be32 and wasm32). One test name, no self-skip; the scenario list is chosen at
  configure time.
- RECORD coverage: add an internal `addr` to `struct cogmaster__state_field` and thread it through the typed
  helpers; `core.state.coverage` requires every byte of `sizeof(struct cogmaster)` to be covered by a recorded
  interval or a reviewed allowlist (padding, pointers, stats, trace, BIOS, derived flags), with non-empty, in-struct,
  disjoint intervals and a synthetic-hole self-test. Omitted-field controls per device must fail the fork test; the
  plan picks the least machinery (the existing `edited()` source-copy precedent or a compile-time omit switch) and
  names the risk on MSVC and wasm.
- `core.state.resave_equal`: save, load, re-save is byte-equal on every profile and board.
- `battery.flush_after_load`: save, play, load, write different save RAM, flush; RAM and disk are equal and the
  generation only grows. A 600-load no-op rewind leaves the save file unchanged.
- `core.state.rewind`: 16 preallocated states, step back 1 to 16, replay, compare frame and PCM hashes, and assert
  the allocator-call count is flat across the loop.
- `core.state.runahead`: single-instance and second-instance paths, each shown frame equal to the straight run,
  audio drained every iteration, one bounded frame per step with an asserted stop reason.
- `fuzz.state`: patch mode edits fields found through `cogmaster__state_record` and reseals through
  `cogmaster__state_seal`; raw mode covers sizes 0, 1 to 63 and the maximum; oracles are a refusal leaving the
  instance byte-identical, and an acceptance re-saving equal and running one bounded frame. `fuzz.regress.state`
  runs in ci and wasm32, `fuzz.libfuzzer.state` in the fuzz lane, report-only for the first ten green runs.
- Cost read: an early draft pull request records bytes, time and instructions per save and per load from the hosted
  instruction gate, with no new allow line. The fix for a regression is the pixel-block helper, not reopening the
  layout.
- Endianness: pixels keep the per-element little-endian `cogmaster__sio_u16` encoding; add one
  `cogmaster__sio_u16_block` helper so RECORD emits one entry per buffer and VALIDATE checks each element. Never
  `memcpy` a `uint16_t` array into the blob.

### Debt riders (TUNE-19, TUNE-20)
- TUNE-19: bound every download at 20 s connect, 30 s no progress and 120 s wall per attempt, keep three attempts,
  and make the retry count one constant. Prefer delegating the WLA-DX tarball to `scripts/fetch-pin.sh` so one
  fake-curl test covers both paths; if the Windows or macOS configure prerequisite fails, keep `file(DOWNLOAD)` with
  `TIMEOUT` and `INACTIVITY_TIMEOUT` and prove it with a local stalled listener.
- TUNE-20: skip the copier size+NUL rule when the first eight bytes are the `ar` magic `!<arch>\n`; digest tables
  still apply to the whole file. A 262,656-byte `ar` library is accepted with zero hits, and a real 262,656-byte
  image without the magic is still refused by name.

### Sibling lessons adopted (hypotheses, reproduced by this phase's tests)
- Keep the visitor and byte-wise little-endian codec; never dump the instance (already the design).
- A CRC-valid hostile state must still be bounded: ticks are already capped at 2^62 and every field is
  range-checked; the fault-frame and cross-field checks complete the bound. Assert a refusal changes zero bytes.
- State size is a per-format constant; the size query is 0 before load and never grows.
- Keep API, format, behaviour and package versions separate; format 18 pairs with behaviour 19.
- Save is pure: `const` instance, no allocation, no flush, no mutation; saving every frame must not change a hash.
- Hidden in-flight state is the real failure class: fork at every frame, compare PCM as well as pictures, poison
  the fresh instance, and require every omission mutant to die.
- Battery generation: never serialise it; bump only when the restored span changed (adopted above).
- Run-ahead and rewind amplify side effects outside the instance; phase 19 keeps adapter caches out of the load
  path and phase 20 proves the host behaviour.
- Fuzz through the real load path with a CRC-resealing mutator; report-only until green.
- Gate cost with measured instruction counts, not wall time.

### Decided autonomously
- [Layout] Q: "Keep field rows 193 onward?" -> Selected: "Drop them" (reversible technical — the renderer rewrites
  them before the next finish and a 192-line picture never reads them; the fork test catches a mistake).
- [Docs] Q: "Where does the behaviour prose live?" -> Selected: "docs/states.md, pruned from embedding.md"
  (reversible — docs only, inside the existing byte cap).
- [Proof] Q: "Rewind ring size?" -> Selected: "16 states, preallocated" (reversible — a ring size is harness code).
- [TUNE-19] Q: "Timeout values?" -> Selected: "20 s connect, 30 s no progress, 120 s wall, 3 attempts"
  (reversible — tuning constants with a test).
- [TUNE-20] Q: "How to skip a static library?" -> Selected: "ar magic check before the size+NUL rule"
  (reversible — a scan heuristic with both sides pinned).

</decisions>

<code_context>
## Existing Code Insights

### Reusable Assets
- One five-mode visitor (`src/state.h`) drives SIZE, WRITE, VALIDATE, APPLY and RECORD over one field list; the
  public functions are thin forwarders over `cogmaster__state_size/save/load`.
- `cogmaster__crc32`, `cogmaster__state_seal` and the typed `cogmaster__sio_*` helpers already exist.
- `cogmaster_get_battery` is the shape precedent for the system-RAM accessor; `m->ram` is an inline 8,192-byte
  array, so its pointer is stable from create to destroy.
- The runner's `sha256` and `crc32` helpers are linkable by a test, as the FM tests already do.
- `fuzz_pad.c` has the refusal/acceptance oracle pattern; `edited()` in `tests/compat/whole_list.cmake` is the
  source-copy precedent.

### Established Patterns
- Validate then apply; a refusal changes nothing. Every multi-byte value is written one byte at a time,
  least significant first.
- State tripwires pin `sizeof` of each sub-struct; padding absorbs additions, which is why RECORD coverage and the
  omission controls are needed.
- Version macros live in `include/cogmaster.h`; `tests/api/vNN.c` plus `abi.api_vNN` inventory rows pin each bump.
- Every new test is listed in `tests/inventory/`; timeouts are twice a measured hosted lane with the run URL.

### Integration Points
- `src/state.c` is the only blob file; `src/instance.c` holds the public accessors.
- `tests/core/test_state.c` and `tests/core/tests.cmake` hold the existing state tests; the proof may live in a new
  `tests/core/test_state_proof.c`.
- `tests/fuzz/tests.cmake` registers targets; `tests/inventory/{ci,wasm32,fuzz}.txt` list them.
- `docs/embedding.md` is at 37,204 B against a 38,912 B cap; prune before adding `docs/states.md`.
- `.github/workflows/ci.yml` holds the instruction gate used for the cost read.

</code_context>

<specifics>
## Specific Ideas

- The layout decision is recorded as G, overriding the research's "D unless T3" rule because STATE-03 makes
  `get_frame` straight after a load a required equality case. Do not re-litigate it in planning.
- The exact size is measured and pinned in the plan; the derived 293,546 B is an expectation, not a constant.
- `core.state.fork` is one test name whose scenario list is full natively and the named subset under
  `CMAKE_CROSSCOMPILING`; no DISABLED test and no self-skip.

</specifics>

<deferred>
## Deferred Ideas

- Runner state flags (`--state-at-frame`, `--load-state`, `--hash-state`, exit 5) stay deferred by the owner
  (STATE-16).
- The paused-load RetroArch check (T3) and the `savestate_features` level meanings move to phase 20.
- A `GET_SAVESTATE_CONTEXT` fast path only if the cost read shows a high save/load cost after the freeze
  (HOST-07).
- Libretro serialize, the `SYSTEM_RAM` descriptor and the presentation-cache policy are phase 19.

</deferred>
