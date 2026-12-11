# Phase 22: The SG-1000 machine - Context

**Gathered:** 2026-12-10
**Status:** Ready for planning

<domain>
## Phase Boundary

An SG-1000 cartridge runs as the SG-1000 machine through the library, the runner and the libretro core: a machine
kind that expresses a TMS9918A computer, 1 KiB of work RAM at `$C000` mirrored through `$FFFF`, the TMS VDP port map
and power-on state, the TMS palette and backdrop, the discrete SN76489AN, content detection for `.sg` and `.sc`, and
an owned fixture judged by a closed-form oracle. No shipped frame or audio pin moves. The public surface becomes API
16, behaviour revision 20 and state format 19. Text and multicolour modes, the RAM-window boards, the ledger, the
MAME nightly lane, PAL SG-1000 and the SC-3000 keyboard stay out.

</domain>

<decisions>
## Implementation Decisions

### Machine kind, API 16 and state format 19
- Add `COGMASTER_MACHINE_SG1000 4u` after `SMS1 3u`; never renumber the existing values. The public constant is the whole public machine surface SGM-07 requires. — **Reversibility:** one-way — a published API value cannot be reused for another machine.
- API 16 is additive: bump `COGMASTER_API_VERSION` to 16, relax the API-15 equality pins to `>=`, add `tests/api/v16.c` pinning 16/20/19 and using the new constant, and register `abi.api_v16`. — **Reversibility:** one-way — a published API number is permanent.
- Add an internal profile discriminator (a `tms`/`legacy_masks` field) and audit every `machine != GG` shortcut that currently means SMS: SG gets `video_mode = VIDEO_SMS`, `fm_unit = 0`, no BIOS, no `$3E`, no mapper hand-off, no Pause NMI, and PAL/FM/BIOS combinations are refused at load. SMS/GG derivations stay byte-for-byte. — **Reversibility:** costly — the audit touches many call sites.
- State format 19 with behaviour revision 20: the machine is already a header byte; add a body u16 `ram_length` (1024 or 8192) immediately before the RAM bytes, save and load exactly `ram_length` bytes, and append a 64-byte zero-filled reserved device block at the very end so no existing offset moves. VALIDATE cross-checks `ram_length` against the machine. — **Reversibility:** one-way — the format is frozen once released.
- Keep the exact format+behaviour pair refusal (the decided memo): a format-18/behaviour-19 state is refused with the version status, no migration. Add the release-note and `docs/states.md` sentence ("states saved before v0.19.0 are refused; battery saves are unaffected") and a `BREAKING CHANGE:` commit footer. Re-derive the format-19 test-card size pin from a run, never arithmetically. — **Reversibility:** one-way — a released format is a public contract.
- `cogmaster_get_system_ram` reports `ram_length` (1024 on SG, 8192 otherwise), not the compile-time maximum. — **Reversibility:** costly — hosts read the length.

### TMS9918A VDP
- SG port decode: `$80-$BF` with A0 selecting data/control (so `$BE/$BF` work), no `$40/$41`, no `$3E/$3F`; an absent-port read returns open bus `$FF`; the SG branch precedes the Japan/GG branch. Writes to `$3E/$3F` and `$DC-$DF` latch nothing; reads of `$DC-$DF` answer the two controller ports. — **Reversibility:** costly — port decode is shared by every path.
- Power-on registers are all zero on SG: gate the SMS `R2=$0E`/`R10=$FF` reset, leaving Graphics I, display off, backdrop black, all tables at `$0000`, IE0 clear. — **Reversibility:** costly — behaviour-visible.
- A distinct TMS 16-colour RGB444 palette, sourced from MAME's BSD-3 `tms9928a.cpp` at the pin with its notice, and a backdrop that is always `palette[R7 & 15]` in both display states. The SMS legacy table is untouched. Verify the table's channel order with a unit test of known colours; the advisors' shorthand lists disagreed on nibble order, so derive it from the source, not from prose. — **Reversibility:** costly — every SG pixel depends on it.
- MAME's TMS register masks apply on SG; control code 3 is a register write, not a CRAM write; R8-R10 do not exist; R0 bits 2 and 3 are ignored. — **Reversibility:** costly.
- SG raises the frame interrupt at the end of line 192 / start of line 193 and uses that tick as its bus origin; SMS/GG keep `192/607`. The exact sub-line tick is a documented model. No line interrupt, no V/H counters, no Pause NMI on SG. — **Reversibility:** costly — timing is behaviour.
- Reuse the v2.2 Graphics I/II renderer unchanged and gate palette, backdrop, power-on, masks, interrupts and port decode on the SG profile. Apply the Graphics II table masks on SG through a separate `legacy_masks` (SMS1 or SG), not `vdp_masks`, because `vdp_masks` also flips the bus pull-up and mode-4 masks. — **Reversibility:** costly.

### SN76489AN
- One `psg.c` with per-profile constants, not a second implementation: 15-bit LFSR, white taps `$0003` (bit 0 XOR bit 1 into bit 14), reset seed `$4000`, period 0 reloads `$400`, period 1 toggles every step. The integrated SMS/GG path stays byte-identical. — **Reversibility:** costly — audio is behaviour.
- Fixed silent power-on state on SG (tone/noise registers 0, attenuation `$F`, latch 3, counters 0), documented as a model; do not invent a seed. No output inversion (documented model). — **Reversibility:** costly.
- SG state validation bounds: LFSR at most `0x7FFF` and tone counter at most `0x400`; SMS/GG bounds unchanged. — **Reversibility:** costly.
- Do not use MAME's `sn76489a` device or its SG-1000 output as an oracle: its constructor is mis-parameterized. Use MAME's `sn76489` row and a closed-form test for the LFSR, reset, taps, period 0 and the power-on snapshot. — **Reversibility:** reversible — test-only.

### Memory map, detection and loader/probe
- Keep the 8 KiB RAM buffer as the maximum; add per-instance `ram_mask` (`0x3FF` on SG, `0x1FFF` otherwise) and `ram_length`, and replace the three `COGMASTER__RAM_SIZE - 1u` masks with the stored mask. `$C000/$C400/.../$FC00` alias by the mask. — **Reversibility:** costly — every bus access.
- On SG, `$C000-$FFFF` is all RAM: `$FFF8-$FFFF` writes do not reach the Sega mapper or the 3-D glasses, `mem_slow` stays 0, and the SMS fast-boot `$AB`/`SP=$DFF0` convention is gated off. — **Reversibility:** costly.
- Content detection: the library hash path maps a machine-0/slot-0 cartdb fact to SG and ROM_ONLY; the 22 board-specific slots still refuse until Phase 24. The runner and libretro route `.sg`/`.sc` by extension and the probe's machine guess. `.sc` runs as SG; the SC-3000's 2 KiB and keyboard stay out of scope and are documented. — **Reversibility:** costly.
- Keep the MAME copier-header rule (strip 512 only when `n % 16384 == 512`) and document that a 24/40 KiB SG body with a 512-byte prefix is not stripped; the Phase 24 ledger will show whether it matters. Do not widen the global rule in this phase. — **Reversibility:** reversible.
- Public naming: `COGMASTER_MACHINE_SG1000`, runner `--machine sg1000`, probe `machine_guess=sg1000`, libretro `valid_extensions` adds `sg|sc` and the option list adds `sg1000`. — **Reversibility:** costly — user-facing names.

### Fixtures, oracles and pins
- Build a new headerless 32 KiB `sg_modes.asm` `.sg` from the shared legacy scene (the same generated Graphics I and Graphics II pictures), with G1/G2 variants and no `TMR SEGA` header so `auto` must decide by `.sg`. — **Reversibility:** reversible — a new fixture.
- Extend `tests/fixtures/legacy.c` with `PROFILE_SG`, an independent TMS palette table and hand-computed literals; assert the SG digest differs from SMS2 and GG as a control. — **Reversibility:** reversible.
- Pin the SG rows in the hashes file and the built-image digests; prove every shipped frame and audio pin unchanged base versus head with the subset compare (`comm -23` empty) and the fixed audio pins byte-identical. — **Reversibility:** reversible.
- Add an SG state round trip (machine, `ram_length`, a written 1 KiB pattern, mirror checks) and a refusal of a saved SG state on SMS; per-path tests for library, runner and libretro. — **Reversibility:** reversible.

### Decided autonomously
- [Machine] Q: "Enum value or a new public struct field?" → Selected: "Append enum value 4, no struct field" — additive and ABI-safe.
- [Machine] Q: "Constant name?" → Selected: "COGMASTER_MACHINE_SG1000" — explicit and matches the machine name.
- [State] Q: "Store or derive the RAM length?" → Selected: "Derive a body u16 from the profile and cross-check it" — no struct or allowlist churn, and it is still in the blob.
- [State] Q: "Where does the reserved block go?" → Selected: "64 zero bytes at the tail" — append-only, offsets stable.
- [VDP] Q: "Does SG use the SMS legacy palette?" → Selected: "No, a distinct TMS RGB444 table" — the Sega table is a darker approximation.
- [VDP] Q: "Backdrop source?" → Selected: "palette[R7 & 15] in both display states" — matches MAME.
- [VDP] Q: "Graphics II masks on SG?" → Selected: "Yes, via a separate legacy_masks field" — vdp_masks also changes the bus pull-up.
- [PSG] Q: "One implementation or two?" → Selected: "One psg.c with per-profile constants" — four data points, no duplicated protocol.
- [PSG] Q: "Power-on registers?" → Selected: "Fixed silent state, documented as a model" — DEC.42's rule.
- [Detection] Q: "Which cartdb rows become SG?" → Selected: "machine-0/slot-0 only; board slots refuse until Phase 24" — no generated-table change.
- [Fixture] Q: "New `.sg` or reuse the `.sms` image?" → Selected: "A new headerless `.sg`" — SGM-01 must prove `.sg` detection.
- [Copier header] Q: "Widen the 512-byte strip rule?" → Selected: "No; document the 24/40 KiB gap" — avoids SMS false positives.

### Claude's Discretion
The planner may choose module boundaries and test names within the stated placements; the palette table and the
frame-origin tick must be derived from the cited sources and recorded as models, not guessed.

</decisions>

<code_context>
## Existing Code Insights

### Reusable Assets
- The v2.2 Graphics I/II renderer (`src/vdp_legacy.c`, `src/vdp_render.c`'s LEGACY dispatch) is reused unchanged; only palette, backdrop, power-on, masks, interrupts and port decode are gated.
- The 8 KiB RAM buffer and its mask-based mirroring already exist; a per-instance mask is the smallest change.
- `tests/fixtures/legacy.c` computes pictures in the tile-index domain and already drives dot-by-dot compares; extend it with `PROFILE_SG`.
- WLA-DX and `fixtures_legacy_image()` already build variants from one source; add `.sg` outputs.
- The API-version pin pattern from API 15 (`tests/api/v15.c`, `abi.api_v15`) is the template for v16.

### Established Patterns
- Profile behaviour is derived from the machine enum; SMS/GG output must stay byte-identical, proven by the subset compare.
- State is one field list driving SIZE/WRITE/VALIDATE/APPLY/RECORD, with `_Static_assert` tripwires and a RECORD/coverage proof.
- Fixtures are owned assembly with a CMake-derived closed-form oracle; oracles never read `src/`.
- Exact-string pins (`valid_extensions`, probe forms, API versions) fail loudly and must be updated deliberately.

### Integration Points
- `src/internal.h` (profile, RAM size, PSG state), `src/instance.c` (machine switch, system-RAM accessor), `src/bus.c` (port decode, RAM mask, frame origin), `src/io.c` (open bus, `$3E/$3F`), `src/vdp.c`, `src/vdp_legacy.c`, `src/vdp_render.c`, `src/psg.c`, `src/state.c`, `src/cart.c`, `src/cartdb.c`.
- `runner/args.c`, `runner/probe.c`, `runner/main.c`; `libretro/libretro.c`, `libretro/options.h`, the `.info` template.
- `tests/api/v15.c` and `tests/api/v16.c`, `tests/abi/tests.cmake`, `tests/inventory/*`, `tests/bus/*`, `tests/vdp/*`, `tests/audio/test_psg.c`, `tests/core/test_state.c`, `tests/core/test_state_proof.c`, `tests/fixtures/*`, `tests/cmake/hashes.cmake`, `tests/built/expected.txt`.

</code_context>

<specifics>
## Specific Ideas

- SG port map from MAME `sg1000.cpp`: PSG `$40-$7F`, TMS9918A at `$80-$81` mirrored `$3E` (so `$80-$BF`, A0 selects), controllers `$DC-$DF`; everything else open bus.
- TMS palette and register masks from MAME `tms9928a.cpp` at pin `1d7a454ed79e`; the frame interrupt at the end of line 192 / start of line 193.
- Discrete PSG from MAME `sn76496.cpp`: 15-bit, `$0003`, `$4000`, period 0 `$400`; MAME's `sn76489a` row is anomalous and is not the oracle.
- The owned fixture draws the same generated G1/G2 scene as `legacy_modes.asm`, with every palette nibble visited, and the oracle asserts SG differs from SMS2 and GG.

</specifics>

<deferred>
## Deferred Ideas

- TMS text and multicolour modes (Phase 23).
- The 22 board-specific SG cartdb slots, the ledger rows, the MAME nightly lane and the docs (Phase 24).
- SC-3000's 2 KiB RAM and SK-1100 keyboard, PAL SG-1000 and the Megacart mappers (unsourced; out of scope).
- Widening the copier-header strip to 24/40 KiB SG bodies (document the gap now; revisit with ledger evidence).
- The `$E0`/`$E1` sprite-Y threshold and first/last fifth-index model questions the fixture may settle (gate any change).

</deferred>
