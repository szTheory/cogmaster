# Technology Stack: v3.0 States and rewind

**Project:** cogmaster (MIT C17 Sega Master System and Game Gear core)
**Researched:** 2026-11-15 (new capabilities only)

**Verdict: add nothing.** No dependency, no seed, no PROVENANCE row. The state visitor, `cogmaster__crc32`, the libFuzzer lane
and the vendored `libretro.h` already cover it. The one lever to pull first is the spike on the pixel buffers (below).

## Recommended Stack (reuse map)

| Need | Use | Version | Why |
|---|---|---|---|
| Public state API | `cogmaster_state_size`, `_save`, `_load`, thin over `src/state.c` | API 15 | Load already validates in full, then applies; save writes into the caller's buffer, no allocation. Follow the header's `cogmaster_status` and `size_t *out` style. |
| Integrity (IN-07) | `cogmaster__crc32(crc, p, n)` chained: header bytes 0-31, four zero bytes, then byte 36 to the end | none | The function takes a running value, so three calls replace one. No new code. |
| libretro header | Vendored `libretro/libretro.h`, RetroArch tag v1.22.2 | v1.22.2 | Still the newest stable (gh API, published 2025-11-20; buildbot lists it last). It defines `SET_SERIALIZATION_QUIRKS` 44, `MEMORY_SYSTEM_RAM` 2, `GET_SAVESTATE_CONTEXT` 72, `GET_AUDIO_VIDEO_ENABLE` 47. Do not re-vendor. |
| SYSTEM_RAM | `cogmaster_get_ram(m, &out)` mirroring `cogmaster_get_battery` (size, `uint8_t *data`, `length`) | API 15 | `m->ram` is an inline 8,192-byte array, so the pointer is stable from create to destroy. `cogmaster_peek` is one byte and read-only; cheats and achievements need the pointer. |
| Fuzzing | `tests/fuzz/fuzz_state.c`; add `state` to the `foreach` in `tests/fuzz/tests.cmake`; `fuzz.libfuzzer.state` and `fuzz.regress.state` in the inventories | existing libFuzzer preset | `replay.c` already runs each target on pull-request lanes. `tests/fuzz` is 68 KB of 512 KB. |
| Rewind and run-ahead proof | In-process C test on the public API, hashing with the runner's `sha256`/`crc32` | none | No libretro, window or device code. |

## Measured here (scratch copy of `src/`, Apple M5 Pro, clang 21 -O2, own fixtures; repo untouched)

| | State | run_frame | save | load |
|---|---|---|---|---|
| Today | 317,618 B (318,340 FM; 350,386 with 32 KB battery) | 0.23 to 0.54 ms | 1.0 to 1.1 ms | 1.2 to 1.3 ms |
| Pixel buffers out of the blob | 25,778 B (26,500; 58,546) | same | 0.095 ms (battery 0.22) | 0.10 ms (battery 0.27) |

- The CRC alone is 0.72 ms (byte-wise table, about 440 MB/s), 70 percent of a save. `field`, `completed.pixels` and `lcd.pixels` are 291,840 B, 92 percent of the blob.
- Run-ahead of 1 frame in single-instance mode costs two frames, a save and a load per shown frame: about 3.2 ms today, about 1.2 ms after the spike. Rewind cost scales with state size (libretro forum, MEDIUM). Handhelds and the emulated be32 and wasm32 lanes feel it most, so land the spike before the harness.
- **Spike pre-result, positive but not final.** With the three pixel loops removed, nine fixtures (`boot_to_play` SMS and GG, `fm_sweep_jp`, `battery`, `glasses`, `eeprom` GG, `hello`, `light_phaser` with a moving aim), saved at frames 3, 137 and 300 and loaded into a fresh instance, gave identical pictures for 120 frames and an identical remaining state. The phase must still test: Game Gear native with the display turned off after a load (the frozen LCD image is `lcd.pixels`; keep it, 46 KB, if that differs) and `cogmaster_get_frame` straight after a load (blank until the next frame). The Light Phaser sensor reads `field` only for dots emitted this frame, and did not diverge.
- If the spike fails, slicing-by-4 over the same CRC polynomial is about 15 lines and needs no seed. Measure first.

## libretro integration (facts and sources)

- `retro_serialize_size`: 0 without support; never larger than an earlier value between `load_game` and `unload_game`; a larger buffer in `retro_serialize` is allowed and the extra ignored [libretro developing-cores docs]. Compute once at load, return 0 when unloaded.
- `retro_unserialize`: refuse `len` below the size and pass the core exactly `size` bytes. Whether a frontend ever passes more could not be checked without RetroArch source (GPL, not opened); the in-process host test and one agent-run RetroArch session settle it.
- `SET_SERIALIZATION_QUIRKS`: "Should be set in either `retro_init` or `retro_load_game`, but not both" [`libretro.h` L1682]. Call it once in `retro_load_game` with 0 and assert that in the host test. No flag applies: not INCOMPLETE (omitted pixels are output; the harness proves it), not ENDIAN or PLATFORM_DEPENDENT (little-endian byte-wise, equal on every lane), not SINGLE_SESSION, not VARIABLE_SIZE.
- `.info`: `savestate = "true"` and `savestate_features = "deterministic"`. Values are basic, serialized (rewind), deterministic (netplay, run-ahead) [libretro-super example `.info`]; RetroArch hides rewind below serialized and run-ahead and netplay below deterministic [forum, maintainer post, MEDIUM]. Gap: the `info_claims` awk in `tests/cmake/repository.sh` reads only `key = "true"` lines, so `savestate_features` is unguarded; extend it to map to the harness test in a few lines (checks use 887 of 973 allowed lines).
- `RETRO_MEMORY_SYSTEM_RAM` (2): data and size return the 8 KB; NULL and 0 when unloaded, as `tests/libretro/battery.h` already checks for SAVE_RAM. Keep `memory_descriptors = "false"`; rcheevos then reads SYSTEM_RAM and SAVE_RAM as flat buffers (`HOSTS-AND-INTEGRATION.md` section 2). Defer `VIDEO_RAM`.
- Ignore `GET_AUDIO_VIDEO_ENABLE` and `GET_SAVESTATE_CONTEXT`. `libretro.h` says skipped video or audio must leave "saving and loading state" unaffected [L3244, L3264]; here the field and the synthesiser are state, so always render fully. The context flags would permit skipping validation; do not.
- Run-ahead: single-instance mode runs extra frames "with audio and video disabled" plus save and load in RAM; second-instance mode avoids the buzz of cores that leave audio unclean after a load [runahead guide]. `synth_io` APPLY already zeroes ring and queue; IN-04 adds `trace_pending` and `trace_dropped`. Test the PCM hash after a load against a straight run.
- Adapter caches a load does not roll back: `stereo`, `last_eye`, `eye_pic` (3-D view) and `phaser_aim`. Run-ahead calls `retro_run` twice per shown frame, so the 3-D hold window shortens. Presentation only: reset in `retro_unserialize` or document it.

## Tests and budgets

| Item | Use |
|---|---|
| Rewind | Ring of at most 16 static state buffers; step back k, replay, compare frame and audio hashes with the straight run; a fork test at every frame for 600 frames. Bounded memory on be32 and wasm32. |
| Run-ahead | Loop run hidden, save, run shown, load. After each loop the state equals the straight run at k; with constant input the shown frame equals the reference at k+1. |
| `fuzz.state` | Seeds are valid states per profile. Input is a profile byte plus field edits picked from `cogmaster__state_record`, then `cogmaster__state_seal` (a CRC defeats raw mutation; LLVM lists checksums as fuzzer-unfriendly), plus a raw branch for size and CRC refusals. Oracles: a refusal leaves the instance byte-identical (`memcmp`, as `fuzz_pad.c` does); an acceptance gives `save(load(x)) == x` and one bounded frame. |
| Pins | Pin post-load frame and audio hashes (equal to the straight-run pins), never state bytes: the layout is not frozen. |
| Budgets | `cogmaster.h` 9,951 of 24,576 B. Doc cap 38,912 B: `embedding.md` is 37,204 and `runner.md` 37,491, so add `docs/states.md` and one line for API 15. `tests/api/v15.c` must name every new `COGMASTER*` symbol. Libretro zip 101 of 198 KB. |

## Alternatives Considered

| Category | Recommended | Alternative | Why not |
|---|---|---|---|
| Compression | none | zlib, LZ4, zstd | A dependency for a 25 KB blob. |
| Cost of a save | Drop pixel buffers | Keep them, speed up the CRC | Keeps 92 percent of the bytes. |
| Rewind | Host's job | Ring inside the core | Rewind UI is out of scope. |
| Run-ahead path | One validated path | Skip CRC and validation in same-binary contexts | Breaks "validated in full" to save 0.1 ms. |

## Installation

None. One new fuzz source, one new doc, new test sources.

## What NOT to add

`libretro-common` helpers (rzip, endianness), any compressor, `SET_MEMORY_MAPS`, `VIDEO_RAM`, netplay (context 3), a movie format, SIMD or hardware CRC, a state-byte pin, floating point, threads, or any allocation in save or load.

## Sources

- https://docs.libretro.com/development/cores/developing-cores/ (HIGH)
- https://github.com/libretro/RetroArch/blob/v1.22.2/libretro-common/include/libretro.h, vendored and pinned (HIGH)
- https://docs.libretro.com/guides/runahead/ (HIGH)
- https://raw.githubusercontent.com/libretro/libretro-super/master/dist/info/00_example_libretro.info (HIGH for values)
- https://forums.libretro.com/t/missing-save-load-state-options-with-latest-git-code/41188 (MEDIUM)
- https://forums.libretro.com/t/question-about-performance-impact-of-rewind/32062 (MEDIUM)
- https://docs.libretro.com/development/retroarch/network-control-interface/ (HIGH; `SAVE_STATE`, `LOAD_STATE`, `REWIND`, `READ_CORE_MEMORY` could drive one agent-run RetroArch check; not tried)
- https://llvm.org/docs/LibFuzzer.html (HIGH)
- RetroAchievements core-support page: fetch failed; rcheevos facts come from the repo's pinned notes (MEDIUM)
- Measurements: scratch build, not committed (HIGH here, MEDIUM in general)
