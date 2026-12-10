# Pitfalls Research

**Domain:** save states, rewind, run-ahead and a memory export added to an existing deterministic emulator core (cogmaster v3.0)
**Researched:** 2026-11-15
**Confidence:** HIGH for claims with file:line (read in the repo), MEDIUM for libretro header and docs, LOW for forum-only points (marked)

Phase labels (a proposal): **P1** format review (IN-07, IN-02, IN-06, IN-04), field-buffer spike, `cogmaster_state_*` API 15, `fuzz.state`; **P2** libretro serialize and `SYSTEM_RAM`; **P3** rewind and run-ahead harness, `.info` claim. "Probe" is a throwaway program built outside the repo from `src/` (one Mac, -O2, indicative); nothing was committed or run in CI.

## Critical Pitfalls

### 1. Layout churn once states are creatable
**Goes wrong:** players make states and the next release orphans them. `header_io` demands equal format, behaviour revision and API version (`src/state.c:108-112`); API 15 refuses everything made at 14 and v3.1 bumps the API again with no layout change.
**Avoid:** every blob-affecting item (IN-07, IN-02, IN-06, IN-04, the spike) lands and releases in P1, before P2 lets anyone create a state (`libretro/libretro.c:657-674` return 0 and false; the runner writes none). P2 and P3 touch neither `state.c` nor the revision. Owner call on new evidence: make `api_version` informational, not an equality.
**Warning:** a P2 or P3 plan that edits `state.c` or bumps the behaviour revision. **Phase:** roadmap order.

### 2. Hidden state the tripwires cannot see
**Goes wrong:** the `sizeof` tripwires (`state.c:58-84`) fire on growth only and padding absorbs small additions. Probe: `cogmaster__bus` has 4 spare bytes, `psg` 5, `eeprom` 1, `vdp` 1. Top-level scalars of `struct cogmaster` (`render_line`, `fm_next`, `input_read`) have none.
**Avoid:** (a) coverage test: RECORD mode stores each visited field's instance address; every byte of `struct cogmaster` is visited or on a reviewed allowlist (derived: `mem_slow`, `table_device`, `fm_mask`, `completed.par_*`, stats, trace, BIOS image, pointers). (b) Fork at every frame into a fresh instance, run both one frame, compare blob, audio and frame; add a same-instance rollback. (c) One omitted-field control per device (XFER-070) that must fail. Probe: 8,400 forks found 0 mismatches, yet deleting one visit in a scratch copy of `state.c` was caught for `psg_latch` (GG and FM profiles; 1 of 240 on SMS) and `bus_data` (SMS1 only) and never for `vdp_buffer`, `z80_q`, `sprite_zoom`: a fork test sees only what its programs exercise.
**Warning:** green forks from programs that never read the VDP data port. **Phase:** P1; re-run in P3.

### 3. A validator stricter than the emulator
**Goes wrong:** a state the core itself saved is refused, which is lost progress. VALIDATE is about 700 lines (`state.c:103-815`) and IN-06 adds more.
**Avoid:** assert "every saved state loads and re-saves byte-identical" in the fork test and give `tests/fuzz/fuzz_run.c` the same oracle after each frame of a hostile ROM. Probe: 0 refusals in 8,400 forks. Uniform random ROM bytes are shallow (display never on in 6,000 frames); a 30-byte Z80 stub looping 16 (port, value) pairs from a seeded table, then HALT, with an IM 1 handler, had it on in 95 percent of 2,400. **Phase:** P1.

### 4. `fuzz.state` that never passes the front door
**Goes wrong:** a mutated input dies at the exact-size check (`state.c:901`) or the CRC (`state.c:908`), so VALIDATE is never reached; 317 KB regression files break the 512 KiB `tests/fuzz` budget.
**Avoid:** two modes. Patch mode: the input is (offset, bytes) edits over a baseline regenerated at start, then `cogmaster__state_seal`; regressions are tens of bytes. Raw mode: a buffer of exactly the input length into load (size 0, under 64, SIZE_MAX) so ASan sees an overread. Oracles: accepted means re-save equals input and two frames return in bound; refused means whole-struct `memcmp` against a snapshot (`test_state.c:1178`). Report-only until green 10 runs (DEC.51, XFER-049). Build seeds at run time: a state holds game RAM, VRAM and save bytes, so none is committed. **Phase:** P1.

### 5. Battery generation aliases across a state load
**Goes wrong:** `battery_generation` is in the blob (`state.c:371`) and the runner skips a flush when `generation == acknowledged` (`runner/save.c:289`). Flush at 12, load a state saved at 10, write differently up to 12: the new bytes never reach disk. A load also restores old save RAM, so in-game progress rolls back; RetroArch has a "Don't Overwrite SaveRAM on Loading Save State" setting (docs.libretro.com; its mechanism through the memory pointer is unverified).
**Avoid:** keep the host-visible generation monotonic over loads (do not restore it, or add a non-saved load epoch); test save at g, write, flush, load, write differently, flush, file equals live RAM; state the rollback in `docs/saves.md`. **Phase:** P1 semantics, P2 libretro test.

### 6. Speculative frames and rolled-back time
**Goes wrong:** (a) `audio_dropped` is saved (`state.c:157`) yet counts PCM the host never took, and a load discards undrained PCM (`state.c:473-476`); probe: without draining, every fork differed from a straight run at `audio_dropped`, with draining 0 of 2,400. (b) Trace records are not state, so unserialize keeps the discarded timeline's (IN-04); clearing on apply also drops earlier undrained frames. (c) Adapter statics are not rolled back: `stereo`, `last_eye` (`libretro.c:74,547`) and the Light Phaser `phaser_cursor` (`:82,401`) advance on every `retro_run`, so run-ahead doubles the cursor speed.
**Avoid:** harness drains PCM and trace after every frame, speculative ones included, before save, and compares counters. Clear trace on apply. Keep adapter presentation state minimal and document the cursor limit. **Phase:** P1 (IN-04), P2 (adapter), P3 (harness).

### 7. The libretro serialization contract
**Goes wrong:** the size must never grow between load and unload and is 0 without content (`libretro.h`, `retro_serialize_size` note; docs.libretro.com developing-cores). `cogmaster__state_size` walks the whole visitor per call (0.16 ms by probe). Load needs the exact size (`state.c:901`) but docs say oversize buffers are ignored, so passing `len` through refuses a padded buffer (what RetroArch passes is unverified; its GPL source stays closed). `tests/retroarch/checkpoint.c` shims all three entry points for the hosted lane (`docs/hosted.md:40-41`); left in place it tests the shim, not the adapter.
**Avoid:** cache the size at load; refuse `len < size`, pass exactly `size`, zero the tail on serialize; size-equality test after load, 60 frames, soft and power reset, unserialize. Delete the shim in P2. Declare no quirk (each would be false). Stage the `.info`: `savestate = "true"` with `serialized` in P2, `deterministic` only when P3 is green (level names are forum-sourced, LOW); delete `core_info.cache` after an `.info` change. **Phase:** P2; claim in P3.

### 8. Cost, and a spike that assumes `field` is derivable
**Goes wrong:** a state is 317,618 bytes, 94 percent pixel buffers. Probe: save 0.92 ms, load 1.11 ms, a trivial frame 0.29 ms. Rebuilding `field` from `completed` fails when the cursor is non-zero: the frame ends at the frame-interrupt tick (`bus.c:15-23`, `vdp.c:227-228`), mid-picture in 224 and 240 line modes (probe: `render_line` 193; 198 of 2,400 boundaries had a live cursor, 47 had `field != completed`). `lcd.pixels` persists while frozen (`vdp_render.c:297-306`).
**Avoid:** key any dropped section on instance constants (`native_gg`), never a blob value (VALIDATE would overread); keep the size constant. Bulk-copy byte arrays only: pixels are `uint16_t`, so `memcpy` breaks the big-endian lane. Report save and load in the Ir gate via an early draft PR (CM-PERF-001). **Phase:** P1.

### 9. Refusal UX: every failure is `ERR_ARGUMENT`
**Goes wrong:** size, CRC, version and profile mismatches share one status (`state.c:901-919`); a player cannot tell "older core" from corruption, and revisions move about once per phase.
**Avoid:** API 15 appends distinct statuses (version, profile, corrupt, size) from a header-only first pass, plus an inspect call; libretro logs one line with the reason (`lr_log`); docs say states do not survive a behaviour change, battery saves do. **Phase:** P1 API, P2 log.

## Moderate Pitfalls

| Pitfall | Prevention | Phase |
|---|---|---|
| Endianness, pointers, padding (blob is field-wise little-endian, `state.c:23-25`, clean today) | Pin the body CRC of a test-card and a generated-program state on all eight lanes; pointer width differs on be32 and wasm32 | P1 |
| Buffer read twice (VALIDATE, APPLY) | Document: it must not change during the call | P1 |
| Crop derived in APPLY (`state.c:789-796`) and `finish_field` (`vdp_render.c:285-291`) | One shared function | P1 |
| Fork test too heavy for be32 (CM-CI-001) | Full sweep native, subset on be32 and wasm32; time in a draft PR; rows in `tests/inventory/ci.txt` | P1, P3 |
| `SYSTEM_RAM` pointer into `m->ram`; cheat writes need an accessor (CM-GSD-001) | Size 0 unless loaded; pointer equal across `state_load`, content equals the blob | P2 |
| Rewind memory growth | Preallocated ring; allocator call count flat over 10N frames on worst-case content (`fuzz_run.c` counter) | P3 |
| Doc caps nearly full (CM-DOCS-001) | New `docs/states.md`; header terse | P1 |
| A state file in the tree (RAM, VRAM, SRAM bytes) | Hygiene refuses the state magic outside the manifest (compare as hex, XFER-076) | P1 |
| Accepted hostile state runs long | Load each time field at its bound, run one frame, check the stop reason | P1 |

## "Looks Done But Isn't"
- [ ] `savestate_features` claimed: P3 green, size test passes, no shim left
- [ ] fuzz.state green: both modes reach VALIDATE (coverage counter)
- [ ] fork test passes: every device has an omitted-field control that fails

## Pitfall-to-Phase Mapping

| Pitfall | Phase | Verification |
|---|---|---|
| 1, 2, 3, 4, 8, 9 | P1 | coverage test, fork test, `fuzz.regress.state`, status test |
| 5 | P1, P2 | flush-after-load test |
| 7 and `SYSTEM_RAM` | P2 | libretro host size test |
| 6 | P1, P2, P3 | run-ahead and rewind equal a straight run, counters included |

## Sources
- `libretro/libretro.h` (MIT) serialize notes and `retro_savestate_context`; docs.libretro.com developing-cores, run-ahead guide ("many cores do not leave audio in a clean state after loading state"), XMB menu map, PCSX ReARMed; forums.libretro.com missing-save-load-state thread (LOW)
- Repo: `src/state.c`, `src/state.h`, `src/internal.h`, `libretro/libretro.c`, `runner/save.c`, `docs/hosted.md`, `.planning/LESSONS.md`

---
*Pitfalls research for: states, rewind, run-ahead on a deterministic core*
*Researched: 2026-11-15*
