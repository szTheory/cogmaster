---
phase: 22-the-sg-1000-machine
reviewed: 2026-12-11T07:39:12Z
depth: standard
files_reviewed: 56
files_reviewed_list:
  - PROVENANCE.md
  - README.md
  - THIRD-PARTY-NOTICES.md
  - docs/boards.md
  - docs/embedding.md
  - docs/hardware/video.md
  - docs/runner.md
  - docs/states.md
  - include/cogmaster.h
  - libretro/cogmaster_libretro.info.in
  - libretro/libretro.c
  - libretro/options.h
  - runner/args.c
  - runner/main.c
  - runner/probe.c
  - src/boot.c
  - src/bus.c
  - src/cart.c
  - src/instance.c
  - src/internal.h
  - src/io.c
  - src/psg.c
  - src/state.c
  - src/state.h
  - src/vdp.c
  - src/vdp_legacy.c
  - src/vdp_render.c
  - tests/abi/tests.cmake
  - tests/api/v15.c
  - tests/api/v16.c
  - tests/audio/test_psg.c
  - tests/bios/test_bios.c
  - tests/built/expected.txt
  - tests/bus/test_bus.c
  - tests/bus/test_sg.c
  - tests/bus/tests.cmake
  - tests/cart/test_cartdb.c
  - tests/cmake/hashes.cmake
  - tests/cmake/pin_subset.cmake
  - tests/core/state_size.h
  - tests/core/test_core.c
  - tests/core/test_state.c
  - tests/core/test_state_proof.c
  - tests/fixtures/legacy.c
  - tests/fixtures/tests.cmake
  - tests/inventory/ci.txt
  - tests/inventory/wasm32.txt
  - tests/libretro/host.c
  - tests/policy/repository-checks.txt
  - tests/roms/manifest.txt
  - tests/roms/src/legacy_modes.asm
  - tests/roms/src/sg_modes.asm
  - tests/roms/src/sg_modes.link
  - tests/runner/tests.cmake
  - tests/vdp/test_background.c
  - tests/vdp/test_legacy.c
findings:
  critical: 1
  warning: 5
  info: 6
  total: 12
status: issues_found
---

# Phase 22: Code Review Report

**Reviewed:** 2026-12-11T07:39:12Z
**Depth:** standard
**Files Reviewed:** 56
**Status:** issues_found

## Summary

The SG-1000 machine/profile, TMS9918A model, state format 19 and content routing are
largely coherent, and the SMS/Game Gear paths were checked branch by branch: the
`machine != GG` gates were narrowed correctly, `ram_mask`/`ram_length` equal the old
constants on SMS/GG, `legacy_masks` and `!tms` guards leave SMS2/GG output unchanged, and
the SA1 state format/version constants and size pin (+66 bytes) agree.

Two areas are not clean:

1. **The SG-1000 PSG state bound is wrong.** State format 19 validates the discrete
   chip's noise counter to 128, but the implementation (correctly) reloads it from tone 2's
   period, which is 0..1023 (and 0x400 for period 0). A legitimate SG state that uses
   noise mode 3 with a large or zero tone-2 period is refused as corrupt on load, so
   RetroArch save/load, rewind and run-ahead fail for those games.
2. **The new machine is not excluded from three host-level guards.** libretro's `FM = On`
   and `Boot = BIOS` options and the runner's `--boot bios` path still treat "not Game
   Gear" as "can take these", so SG content is refused (libretro: the content fails to
   load) by an unrelated global option. State validation also still accepts several
   values the SG-1000 hardware cannot produce.

Documentation was not fully updated: `cogmaster_get_system_ram` still claims 8 KiB
everywhere, and `docs/embedding.md` still says a machine mismatch is a version error.

## Critical Issues

### CR-01: SG-1000 noise counter is validated at 128; the chip reaches 1024

**File:** `src/state.c:558` (writer `src/psg.c:113-126`)

**Issue:** `psg_io` validates the noise rate counter as

```c
uint16_t max = i < 3u ? (tms ? 0x400u : 1023u) : (tms ? 128u : 64u);
```

For the discrete SN76489AN (SG-1000), `psg_step` reloads `counter[3]` from tone 2's
period when the noise control is mode 3 (the normal "hiss" setting):

```c
reload = p->period[2] != 0u ? p->period[2] : PSG_PERIOD_ZERO_DISCRETE; /* 0x400 */
```

Tone period 2 is 0..1023 and period 0 reloads 0x400, so a live SG chip can hold
`counter[3]` anywhere in 0..1024. Saving such a state succeeds, but loading it fails
`VALIDATE` (`x > 128`) with `COGMASTER_STATUS_ERR_STATE_CORRUPT`. Because RetroArch's
rewind/run-ahead use `retro_serialize`/`retro_unserialize`, SG software that uses noise
mode 3 with tone 2 = 0 (the most common setting) cannot rewind or use run-ahead at all.
The existing PSG rejection tests use an SMS target (`tests/audio/test_psg.c:468-517`), so
this is not covered.

**Fix:**

```c
uint16_t max = i < 3u ? (tms ? 0x400u : 1023u) : (tms ? 0x400u : 64u);
```

and update the comment ("the noise rate counter ... up to 1024 on the discrete one, when
mode 3 reloads from tone 2, including 0 -> $400"). Add an SG-target state round-trip to
`refuse_chip_fields`/`test_state_continue` with noise mode 3 and tone 2 = 0 and 1023.

## Warnings

### WR-01: libretro `FM = On` makes SG-1000 content fail to load

**File:** `libretro/libretro.c:820-823`

**Issue:** The adapter forces `media.fm = COGMASTER_FM_ON` whenever the option is `on`,
but only exempts the Game Gear:

```c
if (lr_option("cogmaster_fm", "on") && media.machine != COGMASTER_MACHINE_GG)
    media.fm = COGMASTER_FM_ON;
```

`cogmaster_load` refuses `FM_ON` with `COGMASTER_MACHINE_SG1000`
(`src/instance.c:234-238`). With a global `cogmaster_fm = on` setting, every `.sg`/`.sc`
load therefore returns `false` from `retro_load_game` instead of falling back to the SG's
PSG only. (`options.h` even documents "On is Automatic for Game Gear content", which is
the intended degradation.)

**Fix:**

```c
if (lr_option("cogmaster_fm", "on") &&
    media.machine != COGMASTER_MACHINE_GG && media.machine != COGMASTER_MACHINE_SG1000)
    media.fm = COGMASTER_FM_ON;
```

### WR-02: libretro `Boot = BIOS` attaches a Master System BIOS to SG-1000 content

**File:** `libretro/libretro.c:746-749`

**Issue:** `lr_bios` bails out only for the Game Gear:

```c
if (media->machine == COGMASTER_MACHINE_GG) { ... return; }
```

For SG content it reads `bios_U/J/E.sms` from the system directory and sets
`media->bios`; `cogmaster_load` then refuses any BIOS on the SG-1000, so
`retro_load_game` returns `false` whenever a BIOS file happens to be present and the boot
option is `bios`. The Game Gear path deliberately degrades to fast boot; SG should too.

**Fix:** use the same early return for `COGMASTER_MACHINE_SG1000` and extend the log line
to "a Game Gear or SG-1000 has no BIOS support in this release; using fast boot".

### WR-03: runner `--boot bios` with SG-1000 content reads a BIOS, then refuses with the wrong message

**File:** `runner/main.c:638-643`

**Issue:** `bios_load` special-cases only the Game Gear. For `.sg` content (or
`--machine sg1000`) under `auto`, it reads the BIOS file and only then
`cogmaster_load` rejects the profile, printing
"unsupported: no such console was made for this machine, region and FM setting". That is
misleading: the console exists, it simply has no BIOS. `docs/runner.md:104-108` likewise
lists only the Game Gear case. Either refuse early with an SG-specific message (matching
the GG wording) or fall back to fast boot; do not let the generic profile message stand.

**Fix:**

```c
if (opt->machine == COGMASTER_MACHINE_GG || opt->machine == COGMASTER_MACHINE_SG1000 ||
    (opt->machine == COGMASTER_MACHINE_AUTO &&
     (cogmaster__auto_machine(opt->file, image, image_size) == COGMASTER_MACHINE_GG ||
      cogmaster__auto_machine(opt->file, image, image_size) == COGMASTER_MACHINE_SG1000))) {
    fprintf(stderr, "cogmaster-run: unsupported: a BIOS cannot start this cartridge\n");
    return COGMASTER__EXIT_REFUSED;
}
```

(and add the SG to the refusal list in `docs/runner.md`).

### WR-04: state validation accepts SG-1000 values the hardware cannot produce

**File:** `src/state.c:455-474`, `src/state.c:819-820`, `src/state.c:848-851`

**Issue:** The state loader is deliberately strict about impossible states ("a re-sealed
hostile state cannot name another pair"), but the SG-1000's new fixed points are not
enforced:

- `io_mem_ctrl` is accepted over 0..0xFF (`state.c:459`). On the SG-1000 `$3E` is not
  decoded (`src/io.c:489-491`), so only the hand-off value `0xAB` is reachable. A
  resealed state with bit 4 set turns work RAM off (`cogmaster__bus_decode`), making the
  SG's own RAM read as undriven; bit 6 turns the cartridge off.
- `io_ctrl` is accepted over 0..0xFF (`state.c:460`). On the SG-1000 `$3F` is not decoded;
  only the reset value `0xFF` is reachable, yet a state can change pad direction/echo bits.
- `vdp_height`/`completed_height` are accepted as 224/240 (`state.c:287-288`,
  `848-850`). The TMS9918A is 192-line only; loading 224/240 renders 32/48 backdrop rows
  and reports that geometry through `cogmaster_get_info`/`cogmaster_get_frame`.
- The TMS register masks are not re-applied on load: `vdp_reg` accepts 0..0xFF
  (`state.c:289-294`), so a state can set bits the chip cannot store (R0 bits 2-7, R1
  bit 2, R8-R10 non-zero). R0 bit 4 plus `vdp_line_pending` = 1 can then assert a
  permanent `/INT` on an SG state even though the SG has no line interrupt and no event
  ever clears it.
- `io_glasses`/`io_glasses_frame` are only pinned to zero for the Game Gear
  (`state.c:473`); the SG has no glasses latch (`src/io.c:201`), so both should be zero
  there too.

None of these crash or overflow (the field buffers are 240 rows), but they let a resealed
hostile state name a machine the core never produces, and the memory-control one changes
guest-visible behavior.

**Fix:** add SG-specific cross-field checks in `io_io`/`vdp_io`/`state_io`:

```c
cogmaster__sio_check(io, m->machine != COGMASTER_MACHINE_SG1000 || p->mem_ctrl == 0xABu);
cogmaster__sio_check(io, m->machine != COGMASTER_MACHINE_SG1000 || p->io_ctrl == 0xFFu);
cogmaster__sio_check(io, m->machine != COGMASTER_MACHINE_SG1000 || (eye == 0u && eye_frame == 0u));
cogmaster__sio_check(io, m->machine != COGMASTER_MACHINE_SG1000 || height == 192u);
cogmaster__sio_check(io, m->machine != COGMASTER_MACHINE_SG1000 || completed == 192u);
/* and validate the TMS register image: R0 & ~0x03, R1 & 0x04, R2 & 0xF0,
   R4 & 0xF8, R5 & 0x80, R6 & 0xF8, R8-R10 must all be zero on SG. */
```

### WR-05: libretro lets the filename extension override a positive probe/DB machine guess

**File:** `libretro/libretro.c:788-792`

**Issue:** The adapter starts from `media.machine = cart.machine_guess` and then
unconditionally overrides it for `.sg`/`.sc`:

```c
media.machine = cart.machine_guess;
if (lr_has_extension(game->path, ".sg") || lr_has_extension(game->path, ".sc"))
    media.machine = COGMASTER_MACHINE_SG1000;
```

The runner's documented precedence (`docs/runner.md:70`) is the opposite: probe hash
metadata/header facts first, then the filename fallback. A file named `.sg` whose SHA-1
matches an SMS row (or that carries a TMS SEGA header naming SMS/GG) therefore runs as
SMS in `cogmaster-run` and as SG in RetroArch. A header/DB identity is stronger evidence
than a rename; the two hosts should agree.

**Fix:**

```c
if (media.machine == COGMASTER_MACHINE_AUTO &&
    (lr_has_extension(game->path, ".sg") || lr_has_extension(game->path, ".sc")))
    media.machine = COGMASTER_MACHINE_SG1000;
```

(`media.machine` is 0/AUTO for headerless content, which is the only case the extension
should decide.)

## Info

### IN-01: `cogmaster_get_system_ram` is documented as 8 KiB on every machine

**File:** `docs/states.md:20-23`, `include/cogmaster.h:292-294`, `docs/runner.md:426`

**Issue:** These still say the accessor exposes "the writable 8 KiB of work RAM" and that
`*length` is 8192. For the SG-1000 it now returns 1024 (`src/instance.c:441`,
`tests/api/v16.c:91`), and the public header is the contract hosts compile against.
`docs/runner.md:426` also describes the `--diagnose` `ram` field as 8 KiB at
`$C000..$DFFF`, which is wrong for SG.

**Fix:** state "8 KiB on the Master System and Game Gear, 1 KiB on the SG-1000, mirrored
through `$FFFF`" in the header, `states.md` and the runner doc; note the length comes from
`cogmaster_get_system_ram`, not the constant.

### IN-02: `docs/embedding.md` state-status table contradicts the new header order

**File:** `docs/embedding.md:402`, `:406-407`, `:468-469`

**Issue:** `ERR_STATE_SIZE` is documented as "a length other than the instance's state
size", and `ERR_STATE_VERSION` as including "profile"; the code now returns
`ERR_STATE_SIZE` for a machine mismatch (`src/state.c:994-997`), matching
`docs/states.md:100`. The `ERR_PROFILE_REJECTED` row omits the SG-1000 refusals (PAL, FM
on, BIOS, GG video), the `cogmaster_info` table has no SG column, and the "Every public
name" list omits `COGMASTER_MACHINE_SG1000` (and already omitted `COGMASTER_MACHINE_SMS1`).

**Fix:** align the table with `states.md` ("machine or length" -> SIZE; remove "profile"
from VERSION), add SG to the profile-refusal row, extend the info table, and add
`COGMASTER_MACHINE_SG1000` to the names list.

### IN-03: stale comment says `ram_length` has no instance member

**File:** `src/state.c:362-364`

**Issue:** "The length is derived from the profile at load, so it has no instance
member" — but `struct cogmaster` now has `ram_mask` and `ram_length`
(`src/internal.h:393-394`), and the writer reads `m->ram_length`. The comment misleads a
future editor into thinking the field is not in the struct.

**Fix:** "The length is fixed by the machine at load and saved in the body; the visitor
compares the saved value against the instance's and the loop uses the instance's."

### IN-04: generated SG-1000 board reasons still say the machine is not emulated

**File:** `src/cartdb.inc:7-13` (surfaced by `src/cart.c:338`)

**Issue:** The slot reasons for Card Catcher, Castle, Dahjee types, Level 3, Othello and
Terebi Oekaki still read "SG-1000 board; the SG-1000 is not emulated". The machine now
runs; only those special boards are unsupported. These strings reach users through
`cogmaster_cart_info.unsupported_reason` / the runner refusal line, and contradict
`docs/boards.md:108-109`.

**Fix:** change the reason in `tools/cartdb.c` (e.g., "SG-1000 expansion board; not
emulated") and regenerate `src/cartdb.inc`; the generated-table round-trip test will
cover it.

### IN-05: libretro FM option help omits the SG-1000

**File:** `libretro/options.h:49-52`

**Issue:** "On is Automatic for Game Gear content" should also cover the SG-1000 once
WR-01 is fixed; otherwise the help text promises a behavior the option does not have for
SG content.

**Fix:** "On is Automatic for Game Gear and SG-1000 content."

### IN-06: PSG state tests never round-trip an SG-1000 state

**File:** `tests/audio/test_psg.c:468-517`

**Issue:** `refuse_chip_fields`, `continue_between_frames` and `continue_mid_frame` all use
`export_sms()` targets, so the SG-specific state bounds (including CR-01) are only
exercised by the test-card SG round trip in `tests/core/test_state.c`, which has no noise.
`tests/api/v16.c` also never saves/loads a state.

**Fix:** parameterise `refuse_chip_fields` over SMS and SG, configure noise mode 3 with
tone 2 = 0 and 1023 on the SG instance, and assert a save/load round trip (and that
`counter[3]` = 1024 loads).

---

_Reviewed: 2026-12-11T07:39:12Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
