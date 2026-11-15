# Architecture Patterns: states, rewind, run-ahead, SYSTEM_RAM (v3.0)

**Domain:** deterministic SMS/GG core; public state API over an existing visitor. **Researched:** 2026-11-15.
**Confidence:** HIGH for code facts (read, plus a throwaway harness in the session scratchpad; repo untouched). MEDIUM for
RetroArch call order and `.info` semantics (HOSTS-AND-INTEGRATION section 1; not re-verified, a web search found no
source for the `savestate_features` key).

## Recommended Architecture

One serializer: `state_io` (src/state.c:748) driven by the five-mode visitor (state.h:59). The public API is three thin
forwarders over `cogmaster__state_{size,save,load}` (state.h:31-41, tests keep the internal names). libretro is a thin
client of the public API. Rewind and run-ahead add no core code: they are frontend features (PROJECT.md Out of Scope), proven
by a test mini-frontend. The visitor already gives the three required properties: size is a SIZE pass (state.c:832), the
buffer is the caller's, and load is size check, CRC, VALIDATE (writes nothing), APPLY (cannot fail), then `bus_decode`
(state.c:892-928).

**Measured** (cc -O2, NOP ROM, any profile): state 317,618 B in 170,907 fields. Pixel buffers (`lcd` 46,080 + `field`
122,880 + `completed` 122,880 = 291,840 B) are **91.9% of bytes and 85.4% of fields** (not 94%). Save 890 us, load 1,125 us,
one frame about 300 us, so a run-ahead save plus load costs about 7 frames today.

## Component Boundaries

| Component | New/Mod | Where | Change |
|---|---|---|---|
| State API | NEW | cogmaster.h:14-17, :265-280 | `size_t cogmaster_state_size(const cogmaster*)` (0 before load, constant until next load), `cogmaster_state_save(m, buf, capacity)`, `cogmaster_state_load(m, buf, size)`. No struct, no new status: ERR_ARGUMENT for a bad call or any refusal (state.h:37-41), ERR_NO_CONTENT, ERR_BUFFER_TOO_SMALL. API 15, state format 18. |
| Memory export | NEW | header, instance.c | `cogmaster_get_memory(m, COGMASTER_MEMORY_SYSTEM_RAM, &out)` shaped like `cogmaster_battery` (:36): pointer to `m->ram` (internal.h:428), stable create to destroy and across loads (`ram_io` writes in place, state.c:329); length from the call so SG-1000 can differ. Needed anyway for cheat writes (only one-byte `cogmaster_peek` exists). |
| libretro serialize | MOD | libretro.c:657-674 | size, serialize, unserialize forward; exact length on load. Do not reset `stereo`/`last_eye`/cursors on unserialize (run-ahead loads every frame and would starve the 3-D hysteresis; presentation only). |
| libretro memory | MOD | libretro.c:846-865 | `lr_battery` becomes a switch on RETRO_MEMORY_SAVE_RAM / SYSTEM_RAM (2). |
| `.info` | MOD | info.in:19 | `savestate`, `savestate_features`; claim-to-test map at tests/cmake/repository.sh:89, self-test tests/libretro/tests.cmake:347. |
| Tests | NEW/MOD | tests/api/v15.c (loosen v14.c:11-21 to `>=`), tests/fuzz/fuzz_state.c (register tests/fuzz/tests.cmake:63,:103), tests/libretro/host.c:869-873 (asserts the old size-0 stubs) | |
| Docs | NEW/MOD | docs/states.md; prune docs/embedding.md:45-62 (about 2 KB headroom); docs/audio.md:139-157 | |

## The four fixes and one coupling (exact edits)

| Item | Edit |
|---|---|
| IN-07 | `body_crc` (state.c:827) becomes a chained CRC over bytes [0,32), four zero bytes, [36,size) using the continuation form of `cogmaster__crc32` (internal.h:708); `seal` (:859) and load (:904) use it. `fault_io` (:169, called :752) takes `time` and checks `!present \|\| fault_frame <= time.frame`. **Use `<=`**: `cogmaster_run_frame` calls `gun_sync` after `bus_run_frame` has incremented `frame` (frame.c:62-64, bus.c:103), and that path can record the video-mode fault (vdp_render.c:213), so equality is legal. |
| IN-02 | Delete `vdp_at`: internal.h:83, writes bus.c:41,:298,:315, visitor state.c:228,:238, pin state.c:60 (40 to 32). Test uses to drop: tests/bus/test_bus.c:462-496, test_state.c:321,:802, test_bios.c:1124 (re-pin its counts). Nothing reads it; two hot-path stores go. |
| IN-06 | Only seven (device, kind) pairs are ever recorded: RAM/CART x UNMAPPED_READ (bus.c:185, RAM iff addr >= $C000), RAM/CART x UNMAPPED_WRITE (bus.c:255,:260, io.c:197,:210), MAPPER x MAPPER_RANGE (mapper.c:39, mapper_ext.c:34), CPU x ED_UNDEFINED (bus.c:353), VDP x UNSUPPORTED_VIDEO_MODE (vdp_render.c:214, addr <= 15). Kind 3 ROM_WRITE has no call site. `width` is always 8, line <= frame_lines-1, dot <= 341. One table plus `sio_check`s in `fault_io`; a test proves every fault a run records passes. |
| IN-04 | In the APPLY branch of `synth_io` (state.c:473-476, which already zeroes `pcm_frames`) add `trace_pending = trace_dropped = 0`; one sentence in docs/audio.md. |
| api_version | state.c:112 `fixed()`s the API number, so **every future API bump refuses all saved states**. Make it informational (range 0..UINT32_MAX); refusal keys stay format (:108) and behaviour revision (:111). |

Versions: format 17 to 18 once, carrying all of the above and the spike layout; behaviour stays 19 (no frame or audio
hash moves, proved by base-versus-head compare as in v2.1/v2.2). State pins re-baseline once.

## Spike: dropping the pixel buffers

Facts (code, then 27 frames per mode in the harness):
- **192-line pictures:** `finish_field` has just run at every boundary (vdp.c:227), cursor is (0,0) and `field` equals `completed.pixels` row for row (vdp_render.c:282-297). `lcd` is a crop of `completed` unless `lcd.frozen` (native GG after a 240-line frame).
- **224/240-line pictures:** the fixed frame ends at line 192:607, mid-picture. Cursor is line 193 at every boundary (`render_to` fires at t=512, vdp.c:195). Rows 0..192 of `field` are unique, already-rendered data and the only pixels that change later output.
- **Re-rendering cannot regenerate them:** rendering sets status flags $20/$40 (vdp_render.c:255-267), scans sprites, records faults, so a replay alters emulated state.
- `completed` is read only by `get_frame` (frame.c:104); after load plus `run_frame` it is rewritten in every mode, so it need not be saved for rewind or run-ahead.

| Variant | Bytes | Fields | Save / load | Exact for |
|---|---|---|---|---|
| Today | 317,618 | 170,907 | 890 / 1,125 us | everything |
| **S4**: keep `field` rows 0..192; on load `completed := field`, `lcd := crop`, frozen LCD to backdrop | 124,594 (-61%) | 74,395 | 424 / 476 us | rewind and run-ahead in all modes; `get_frame` right after load in 192-line modes |
| S1: drop all three | 25,778 (-92%) | 24,987 | 97 / 111 us | only cursor (0,0): in 224/240 modes every run-ahead frame loses its top 193 rows |

**Recommend S4 in the format-18 bump**; keep S1 as a later option if 224/240 titles prove absent (the ledger does not record
height). Tighten `render_line` to {0,193} and `render_x` to 0 (state.c:781-783 allows up to height) only after a corpus sweep
shows no recorded boundary breaks it. Exit test: save at every frame for 600 frames on 192, 224 and 240-line fixtures, load
into a fresh instance, frame and audio hashes equal the straight run. Fewer fields also cut the 60 s record-sweep tier
(tests/core/tests.cmake) and `BUF`/`MAX_FIELDS` (test_state.c:14-15).

## Data Flow

Save: SIZE, WRITE, seal. Load: exact size, CRC, VALIDATE, APPLY, `bus_decode`, derive `completed`/`lcd`. Optional: cache the
size at `cogmaster_load` (a SIZE pass is 48 us on S4, about 10% of a load).

## Patterns to Follow

- **Forwarders, not a second path:** public names call the internal visitor so the record sweep, fork tests and fuzz share one code path.
- **Fixed size:** libretro forbids a size larger than an earlier one (libretro.h:7699-7704); keep it constant.
- **Harness as mini-frontend:** dlopen host (tests/libretro/host.c style, outside the 300-line RetroArch cap): rewind ring of 64 states stepped back k frames and replayed; run-ahead 1 loop (save, run, load, re-save must be byte-equal) with the trace log on.

## Anti-Patterns to Avoid

- **Regenerating pixels by re-rendering:** side effects, above.
- **A second, smaller state for run-ahead via GET_SAVESTATE_CONTEXT:** experimental (libretro.h:2430), two formats to fuzz.
- **Strict `fault_frame < frame`:** refuses legal states (IN-07 row).

## Scalability Considerations

| Concern | Desktop | Handheld/wasm (later) |
|---|---|---|
| Run-ahead 1, per displayed frame | today about 2.0 ms of state work, S4 0.9, S1 0.2 | S1 or S4 needed; today's blob is 7 frames of work |
| Rewind memory | delta of a changing 98 KB picture per frame under S4; RAM-only deltas under S1 | S1 |

## Build Order

1. **Spike (hours, numbers above)** first: it fixes the layout, `BUF`, `MAX_FIELDS` and test timeouts once.
2. **Phase "State format and API" (release: API 15, format 18).** Plan 1: IN-04, IN-02, IN-07, IN-06, api_version, S4 layout, one bump, tests re-pinned. Plan 2: public API, `get_memory`, v15.c, docs/states.md and the embedding prune. Plan 3: fork tests (every frame, all profiles, EEPROM board, FM unit, 224/240 fixture) and `fuzz.state` (model fuzz_pad.c: profile byte, edits chosen by `state_record` index, reseal; refusal leaves the instance byte-identical; acceptance re-saves identically and a frame runs within bound; report-only per DEC.51).
3. **Phase "libretro states, rewind, run-ahead" (release).** Adapter serialize and SYSTEM_RAM, `.info` claims only after `fuzz.state` exists and the harness passes, then the harness and a README line.

## Unverified

RetroArch's paused-load display and exact run-ahead call order; the `savestate_features` key; prevalence of 224/240-line titles.

## Sources

src/state.c, state.h, internal.h, bus.c, frame.c, vdp.c, vdp_render.c, libretro/libretro.c and libretro.h (vendored), `.planning/preparation/ARCHITECTURE.md` section 7, HOSTS-AND-INTEGRATION section 1, SEED-002, NEXT-MILESTONE; measurements from a scratchpad build of the library at HEAD.
