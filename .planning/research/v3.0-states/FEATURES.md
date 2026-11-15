# Feature Research

**Domain:** save states, rewind, run-ahead and a RAM export for a deterministic embeddable SMS/GG core
**Researched:** 2026-11-15
**Confidence:** HIGH on the libretro contract and rcheevos (primary text read); MEDIUM on RetroArch behaviour (docs and forums; its GPL source was not opened); LOW where tagged (L).

## Feature Landscape

### Table Stakes (Users Expect These)

| Feature | Why Expected | Complexity | Notes |
|---------|--------------|------------|-------|
| Public `cogmaster_state_size/save/load`, caller-owned buffer, size constant load to unload, 0 before load | libretro: size "never larger than a previous returned value"; `retro_serialize` fails when `len < size` and ignores extra bytes (H) | LOW | Internal `cogmaster__state_*` does this; needs API 15 |
| Atomic, fully validated load: a refusal changes nothing | RetroArch only says "Failed to load state" and keeps running; crash-on-bad-state threads recur for other cores (L) | LOW-MED | VALIDATE-then-APPLY exists. Finish IN-07, IN-06, IN-02, IN-04 |
| Distinct refusal classes (size, magic/version, other content or profile, corrupt) | Internal load returns `ERR_ARGUMENT` for all; an adapter can only log a reason if the library names it | LOW | The log line is the only channel to the user |
| libretro serialize/unserialize, `savestate = true`, `savestate_features` | Info ladder: `basic`, `serialized` (rewind), `deterministic` (netplay, run-ahead) (H); RetroArch greys out run-ahead below `deterministic` (M) | LOW-MED | No `SET_SERIALIZATION_QUIRKS` needed. Claim `deterministic` only in the release whose tests prove it |
| Determinism proof | HOSTS plan: save+load every frame for 600 frames equals the straight run | MED | Add fork-at-every-frame into a fresh instance, equal state hashes on all lanes (be32, wasm32), an omitted-field control |
| `fuzz.state` with replay legs | Hostile state must not break the bounded-call rule | LOW | Mirror `fuzz_save.c`; seed with sealed mutants |
| `SYSTEM_RAM` export: 8 KB, pointer stable load to unload, still valid after unserialize, writable | rcheevos reads `SYSTEM_RAM` then `SAVE_RAM` as flat buffers when no memory map exists; SMS and GG table is 8 KB at `$C000` then 32 KB "Cartridge RAM" (H). RetroArch-handled cheats write through the pointer | LOW-MED | `cogmaster_peek` is one byte, so add a size-tagged accessor (like `cogmaster_get_battery`). Oracle: vendored rcheevos resolver |

### Differentiators (Competitive Advantage)

| Feature | Value Proposition | Complexity | Notes |
|---------|-------------------|------------|-------|
| State diet from the spike: 317 KB to about 25 KB | Pixel buffers are 291,840 B of the blob (`lcd` 46,080, `field` 122,880, `completed` 122,880), visited per dot at 240 lines (derived from `src/state.c`). At 60 saves/s: 19 MB/s versus 1.5 MB/s; a 100 MB rewind budget holds about 5 s versus about 66 s raw (derived; host compression unmeasured) | MED | Not all droppable: `lcd.pixels` is hidden state (the 240-line GG mode freezes the last picture until POWER reset, `vdp_render.c`). `field` only if nothing reads it before rewrite (Light Phaser sync, budgeted runs that stop mid-frame). `completed` decides what `get_frame` shows right after load. Decide before the API ships to avoid a second format bump |
| `deterministic` with run-ahead proven in-process, single and second instance | Single: save, run N hidden frames, load. Second: primary never loads, secondary loads on dirty input (libretro guide (M)). Proof: shown frame at t equals straight-run frame at t+N under the same future input; primary audio hash untouched | MED | Harness is test code. Second instance is two `cogmaster*` in one process, which "all state in the instance" allows |
| Rewind proof with sizing numbers | Ring of states, restore j frames back, replay input, compare hashes; print bytes per state. Constant offsets help the frontend's delta compression (developer guide, H) | LOW-MED | History and input log stay host-side |
| Ir per save and per load reported | One frame is about 2.15 M Ir (`boot_to_play`); save and load make 3 to 4 passes over about 146k pixels plus a byte-wise CRC, so cost may match a frame (estimate, unmeasured). Run-ahead pays it every frame | LOW | Report first, gate after the diet |
| Runner `--state-at-frame`, `--load-state`, `--hash-state`, exit 5 | HOSTS section 4 plans them for v3.0; fresh-process continuation for Playstead | LOW-MED | Not in the approved list; owner decision |
| Reasoned refusal log in the adapter | "state is from another core version" beats the generic message | LOW | Uses the refusal classes |

### Anti-Features (Commonly Requested, Often Problematic)

| Feature | Why Requested | Why Problematic | Alternative |
|---------|---------------|-----------------|-------------|
| Movie or input recording | TAS authors | Out of scope; needs a named consumer | Harness keeps its own input log |
| Core-side rewind ring or compression | SameBoy ships delta+RLE rewind in its library | Needs allocation and UI the project excludes; RetroArch and ares keep history host-side | Reference ring in test code |
| Honouring `GET_AUDIO_VIDEO_ENABLE` skips or `HARD_DISABLE_AUDIO` | Cheaper hidden frames | libretro.h: state after a skipped frame must be identical; synth filter state is in the blob and Light Phaser and sprite flags need drawn pixels | Ignore the hints (the core "may" skip) |
| Cross-version migration, BESS-style import | Players keep states across updates | Best-effort loads break the determinism claim | Refuse with a reason; states are per release |
| Thumbnail in the state | State browsers | About 122 KB; RetroArch takes thumbnails from the last frame (L) | Host screenshots |
| `retro_cheat_set`, Game Genie codes, `SET_MEMORY_MAPS` | Cheat users | Frontend features (PROJECT); the flat export serves rcheevos and RetroArch cheats | Keep `cheats`, `memory_descriptors` false |
| Variable-size states, `INCOMPLETE` quirk | Partial state ships sooner | `INCOMPLETE` hides rewind and netplay | Fix the field; constant size |
| Netplay claim | `deterministic` makes RetroArch offer it | Rollback context 3 needs big-endian integers (libretro.h); ours are LE and untested on a network | Docs: netplay unsupported |

## Feature Dependencies

```
IN-07/02/06/04 fixes ──> public state API (API 15) ──> fuzz.state
state-size decision ───> public state API (avoids a second format bump)
public state API ──> libretro serialize (serialized) ──> fork + every-frame tests
                 ──> rewind harness ──> run-ahead harness ──> savestate_features deterministic
accessor (API 15) ──> SYSTEM_RAM export ──> rcheevos-resolver oracle
battery generation rule ──> public state API
```

- **Battery generation:** the visitor restores `cart.generation` while saves flush on a generation change. A load can alter cart RAM yet leave the counter at or below the last flushed value, so the `.srm` goes stale. Decide: keep it host-side or bump on load.
- **API version in the header:** the header demands an exact API version, so every API bump kills every state. Check whether format version plus behaviour revision is enough.
- **Second instance:** RetroArch loads a second copy of the library file (forum account (L)), so adapter statics are per copy.

## MVP Definition

### Launch With
- [ ] State-format fixes, refusal classes, battery-generation rule
- [ ] Public API, libretro serialize with `serialized`, `fuzz.state`, fork and every-frame tests on all lanes
- [ ] `SYSTEM_RAM` accessor and export with the rcheevos oracle
- [ ] Rewind and run-ahead harness, then `deterministic` in the same release

### Add After Validation
- [ ] State diet, if the spike shows `field` and `completed` are safe to drop
- [ ] Runner state flags (owner decision)

### Future Consideration
- [ ] Fast path via `GET_SAVESTATE_CONTEXT` (skip VALIDATE for same-binary contexts) only if cost stays measured-high after the diet
- [ ] `SET_MEMORY_MAPS` with CPU addresses if RetroArch cheat search needs them (unverified)

## Competitor Feature Analysis

| Feature | Genesis Plus GX / Gearsystem | SameBoy (MIT) / ares (ISC) | Our Approach |
|---------|------------------------------|----------------------------|--------------|
| `savestate_features` | Both `deterministic` (core-info) | n/a | Same claim, test-backed on eight lanes |
| Memory export | GPGX descriptors true, Gearsystem false | SameBoy `GB_get_direct_access`: mutable pointer | Flat `SYSTEM_RAM` accessor, descriptors false |
| Rewind | Frontend | SameBoy in-library delta+RLE; ares history of whole states plus undo-load | Host-side; harness only |
| Portable states | None | SameBoy BESS footer | Refuse |

## Sources

- libretro.h (MIT, `libretro/libretro.h`; upstream https://github.com/libretro/RetroArch/blob/master/libretro-common/include/libretro.h): size rule, quirks, savestate contexts, AV flags (HIGH)
- https://docs.libretro.com/development/cores/developing-cores/ : size may only decrease, constant offsets help rewind (HIGH)
- https://github.com/libretro/libretro-core-info (`00_example_libretro.info`, GPGX and Gearsystem files) (HIGH)
- https://github.com/RetroAchievements/rcheevos (MIT; `src/libretro/rc_libretro.c`, `src/runtime/rc_consoleinfo.c` at eea6461f172d37d36b0d56568f13a505e0a9fd86) (HIGH)
- https://docs.libretro.com/guides/runahead/ , https://docs.libretro.com/guides/cheat-codes/ , https://docs.libretro.com/development/retroarch/netplay/ (MEDIUM)
- https://www.libretro.com/index.php/retroarch-1-15-0-release/ (preemptive frames), https://forums.libretro.com/t/runahead-vs-preemptive-frames/43130 , https://www.libretro.com/?p=48469 (state compression is frontend-side) (MEDIUM/LOW)
- https://github.com/LIJI32/SameBoy (`Core/save_state.h`, `rewind.h`, `gb.h`, `BESS.md`), https://github.com/ares-emulator/ares (`desktop-ui/program/rewind.cpp`, `states.cpp`), https://binji.github.io/posts/binjgb-rewind (MEDIUM)
- Crash-on-load threads (LOW): https://forums.libretro.com/t/saturn-kronos-core-crashes-on-save-state-help/33250 , https://forums.libretro.com/t/puae2021-core-crashes-when-loading-save-states/39960
- Not verified: the length RetroArch passes to `retro_unserialize` when its rewind buffer pads states; default rewind buffer size (versions differ; off by default); whether RetroArch cheat search needs CPU addresses; the RetroAchievements core-support page (fetch looped, snippet only).
