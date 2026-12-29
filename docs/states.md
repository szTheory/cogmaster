# Saved states

The frozen saved-state format, the calls that write and read it, and what a state does to the rest of the
instance. The functions and structs are in [embedding.md](embedding.md); battery saves are described in
[saves.md](saves.md).

## The calls

API 15 appends three calls over a caller-owned buffer and an accessor for system RAM:

- `cogmaster_state_size(const cogmaster *m)` returns the state's size in bytes: 0 from `cogmaster_create`
  until a successful `cogmaster_load`, then constant until `cogmaster_destroy`.
- `cogmaster_state_save(const cogmaster *m, void *buf, size_t capacity)` writes exactly the state size into
  `buf`, leaves the `capacity - size` tail bytes untouched and allocates nothing. It never mutates the
  instance and never flushes battery RAM, so saving every frame is side-effect free. A `capacity` below the
  size returns `COGMASTER_STATUS_ERR_BUFFER_TOO_SMALL` and writes nothing; a NULL instance or buffer returns
  `COGMASTER_STATUS_ERR_ARGUMENT`; a save before a load returns `COGMASTER_STATUS_ERR_NO_CONTENT`.
- `cogmaster_state_load(cogmaster *m, const void *buf, size_t size)` requires exactly the state size,
  validates every field and only then applies. A refused load leaves the instance byte-identical.
- `cogmaster_state_load_older(cogmaster *m, const void *buf, size_t size)` (API 27) is the same load, and
  also takes a state of this state format whose behaviour revision is `COGMASTER_STATE_OLDEST_BEHAVIOUR` or
  later. Play continues from it under the current behaviour. `cogmaster_state_load` still refuses it.
- `cogmaster_state_check(cogmaster *m, const void *buf, size_t size, uint32_t *behaviour)` (API 27) returns
  what `cogmaster_state_load_older` would, and changes nothing. A `behaviour` that is not NULL receives the
  state's behaviour revision, or 0 where `buf` holds no state header; it is written even when the call is
  refused for a NULL instance or for no content. `state_oldest_behaviour` in `cogmaster_versions` is the
  oldest revision the library loaded at run time takes; 0 there means a library with neither call.
- `cogmaster_get_system_ram(const cogmaster *m, uint8_t **data, size_t *length)` exposes the writable
  RAM the CPU sees at `$C000-$FFFF`: 8 KiB on the Master System and Game Gear, 1 KiB on the SG-1000 and
  2 KiB on the SC-3000, mirrored through `$FFFF`, or the 8 KiB cartridge RAM on a Dahjee B SG-1000 board, which replaces the
  machine's 1 KiB window and mirrors through `$C000-$FFFF`, or a Megacart's 32 KiB of cartridge RAM, the whole
  `$8000-$FFFF` window, which shadows the SC-3000's 2 KiB. Before a load it returns `COGMASTER_STATUS_ERR_NO_CONTENT` with `*data` NULL
  and `*length` 0; a NULL instance returns `COGMASTER_STATUS_ERR_ARGUMENT` with both outputs zeroed. On
  success `*length` is that window's length (8192, 2048, 1024 or 32768) and the pointer is the instance's work RAM,
  or the board's RAM on Dahjee B, a Survivors board or BASIC Level 3: the same pointer across every state load and both resets.

A state is one contiguous buffer a host owns. `cogmaster_state_size` is 0 before a load and then constant;
a state is never extended or migrated in place. A format-20 state of a test-card Master System 2 is
293604 bytes, of an SG-1000 286436, of an SC-3000 287460, of a 4 MiB Megacart 320228, the SC-3000's
size plus the board's 32 KiB of cartridge RAM, of a Card Catcher on the SG-1000 286436, the SG-1000
base because the board maps no RAM, of BASIC Level 3 320228 on the SC-3000 and 319204 on the SG-1000,
the machine base plus the board's 32 KiB, and of a Music Editor on the SC-3000 295652, the SC-3000 base
plus the board's 8 KiB window. A Terebi Oekaki on the SG-1000 is 286436, the SG-1000 base, because its
one-byte latched sample rides in the mapper register the base already saves. States saved in the
previous format are refused with a version error; battery saves are
unaffected.

## What a state is

The state format 20 begins with a 64-byte header followed by the body:

- **Header:** the magic, format version, header size, total size, behaviour revision, API version, the
  resolved profile (machine, region, TV and video mode), the cartridge ROM CRC-32, the body CRC-32, the
  frame and tick counters, the FM unit, the boot mode, the BIOS CRC-32 and six reserved zero bytes.
- **Body:** the counters, the first-fault record, the CPU, the beam and frame deadline, the video display
  processor with its 16 KiB of VRAM and the appended sprite tail, a u16 RAM length and exactly that many
  work-RAM bytes (1 KiB on the SG-1000, 2 KiB on the SC-3000, otherwise 8 KiB), the board and mapper registers, the Sega EEPROM
  chip state when that board is loaded, the cartridge RAM, the I/O ports (including the SC-3000's four 8255
  PPI bytes: the control word and the A, B and C latches), the two input records each followed by its three
  keyboard-matrix key words, the synthesiser and the PSG, the
  YM2413 block when the FM unit is attached, and last the 64-byte reserved device block: the three
  BIOS page registers (`$FFFD`-`$FFFF`), one byte each, then 61 zero bytes.

The keyboard words hold the 84 bits of the 7-by-12 matrix, bit `row * 12 + column` set meaning the key is
pressed; bits 84 to 95 are reserved. The ghost mask is derived from the keys at each frame boundary and after
a load, so it is never saved.

The cartridge-RAM field holds whatever the loaded board carries. On an SG-1000 RAM-window board that is the
8 KiB or 2 KiB window buffer, saved in the same bytes as any other cartridge RAM; on a Megacart it is the
board's 32 KiB, and the block latch travels in the board registers as a 0-255 byte that powers on at block
127 and is held by a soft reset. The state adds no board field and stays format 20.

The pixel layout is G. It saves three pixel buffers, because each one can be shown or read before the
renderer rewrites it:

- `field`: rows 0 to 192 of the 256-dot field, including the in-progress row. The renderer rewrites rows
  193 and later before the next `finish_field`, and a 192-line picture never shows them, so they are scratch,
  not state.
- `completed`: the whole completed picture at its latched height, up to 240 rows. `cogmaster_get_frame`
  reads it, so a save and load straight after a load shows the straight run's picture before any
  `cogmaster_run_frame`.
- `lcd`: the native Game Gear LCD pixels and its height and frozen flag. A native Game Gear `get_frame`
  reads `lcd.pixels`, including a frozen 240-line image, so those bytes must travel.

The cartridge image itself is media, not state; its CRC-32 in the header ties a state to the image that
made it. Padding, pointers, the allocator and the host's trace log and undrained PCM are never copied.

Cheat codes are host configuration and are not stored in the state; [the cheats guide](cheats.md#state-rewind-and-run-ahead)
states the load, reset, rewind and run-ahead contract. A load re-applies every active Pro Action Replay and
X-Terminator code to the restored work RAM, so a save taken straight after a load can differ from the loaded
state at the patched work-RAM bytes and in the body checksum; with no work-RAM code active, a save, load and
re-save is byte-identical.

## In RetroArch

The adapter caches `cogmaster_state_size` after a successful load and returns it from `retro_serialize_size`,
so the frontend allocates once and the size is the same after an unserialize, after a frame and after either
reset. `retro_serialize` writes exactly the state and zeroes the tail of a larger buffer, so two saves of one
state compare equal; it refuses a NULL buffer, a zero cached size or a buffer shorter than the state.
`retro_unserialize` refuses the same three cases and loads exactly the cached size from a longer buffer,
ignoring a padded tail a rewind host may pass. The cached size is zero before a load and after an unload.
State format 20 remains the only format: this adapter path adds no format or behaviour revision.

### The `savestate_features` level

RetroArch reads `savestate_features` as one ordinal level, not a list, and each level enables more of the
frontend's state features:

- `basic` allows neither rewind nor run-ahead.
- `serialized` allows rewind only.
- `deterministic` allows both, because a state restores everything a speculative or rewound frame needs.

The shipped core claims `deterministic`, so RetroArch enables rewind and run-ahead for it. That claim rests on
the in-process `libretro.state.runahead` test, which proves the adapter's save, speculative run, restore and
shown-frame order for one and two instances, and on a recorded RetroArch 1.22.2 session that ran save/load,
rewind at `serialized`, run-ahead in single- and second-instance modes and the level matrix. In that session
RetroArch 1.22.2 passed the cached size as `len` to `retro_unserialize` on every path; the recorded format-18
session passed `len=293510`, the slot this format's equivalent keeps even after the size change.

The level claims single-instance state, not netplay: netplay is not claimed. Its rollback context asks for big-endian integers, this core is little-endian, and no
network run has tested it; the `deterministic` level describes single-instance state and the two frontend
run-ahead modes, not concurrent or networked instances.

## Validation and refusal

The checksum is one chained CRC-32: header bytes 0 to 31, four zero bytes where the body checksum field
sits (32 to 35), then bytes 36 to the end. It reads only, so the load buffer stays `const`.

The header-only pass runs before the checksum, and checks the format and behaviour pair before the machine
and the length, so a buffer of another format (even one of a different length, such as a state saved in the
previous format) reports a version error rather than corruption or a size error, while a same-format state
of another machine reports a size error. Three distinct statuses say why a load was refused:

| Status | Value | Reported when |
|---|---|---|
| `COGMASTER_STATUS_ERR_STATE_SIZE` | 10 | the machine or the buffer length is not what this instance and format expect |
| `COGMASTER_STATUS_ERR_STATE_VERSION` | 11 | the format or header size, a behaviour revision the call does not take, or the total size, region, TV, video mode, ROM CRC-32, boot mode or BIOS CRC-32 does not match |
| `COGMASTER_STATUS_ERR_STATE_CORRUPT` | 12 | the magic, the chained checksum, a body field or the header's `api_version` (zero is impossible) is out of range, or a cross-field check fails |

`COGMASTER_STATUS_ERR_STATE_SIZE` is the machine and the length. Wrong format, wrong header size, wrong total
size, wrong behaviour revision, wrong region, TV or video mode, wrong ROM CRC-32, wrong boot mode or wrong
BIOS CRC-32 report `COGMASTER_STATUS_ERR_STATE_VERSION`; the magic, the checksum and a field outside its range
(including the fault-record pair rule and the tick and frame caps) report `COGMASTER_STATUS_ERR_STATE_CORRUPT`.

The header's `api_version` is informational. Any value from 1 to `UINT32_MAX` loads, so an API version bump
never orphans a state; only an impossible zero is refused. The refusal keys are the format and behaviour
revisions, the profile and the size.

## Battery RAM and the generation

Battery RAM travels in the state, so in-game progress can roll back to the point that was saved. The
generation counter does not: it is not in the blob. On apply it advances once only when the restored
battery span differs from the bytes it replaces. A host that compares generations therefore flushes the
restored bytes, while a rewind that restores identical bytes does not rewrite the save file every frame.
See [saves.md](saves.md) for the generation rules.

States do not survive a behaviour revision change. Battery saves do: they are raw persistent bytes with no
format or revision in them, so a behaviour revision that changes a frame or state hash does not invalidate a
save file.

## PCM and the trace log

A save is pure: undrained PCM and pending trace records belong to the host's queue, not to the instance's
state, so they are not saved. The contract is the one in [audio.md](audio.md): drain
`cogmaster_get_audio` and `cogmaster_get_audio_trace` before saving a state and after loading one. A load
discards undrained PCM and empties the trace log, so no record from the discarded timeline can reach the
host. An instance created with no trace log still refuses a drain, as it always does.

## Versions

State format 20 pairs with behaviour revision 34. Both numbers are in the header, and `cogmaster_state_load`
takes only the exact pair; a format or behaviour bump refuses older state bytes there. Record format 20 and
behaviour 34 together once, as this section does.

`COGMASTER_VERSION_MAJOR`, `COGMASTER_VERSION_MINOR` and `COGMASTER_VERSION_PATCH` are the release the header
came from. `COGMASTER_API_VERSION`, `COGMASTER_ABI_VERSION`, `COGMASTER_BEHAVIOUR_REVISION` and
`COGMASTER_STATE_FORMAT_VERSION` are the numbers the program was compiled against. At run time,
`cogmaster_get_versions` fills a `cogmaster_versions` with the library's own:

| Field | Meaning |
|---|---|
| `library_major`, `library_minor`, `library_patch` | The release. `library_major` is 0 before version 1. |
| `api` | Rises with every addition to the header; never falls. |
| `abi` | Changes only when a released signature, layout or value changes; appending to a size-tagged struct is not such a change. |
| `behaviour` | Changes when the same inputs give a different frame, audio or state hash. |
| `state` | The save-state byte layout. |
| `state_oldest_behaviour` | The oldest behaviour revision `cogmaster_state_load_older` takes; `COGMASTER_STATE_OLDEST_BEHAVIOUR` at compile time. |

`api`, `abi`, `behaviour` and `state` start at 1, so zero means absent: a field that a library older than your
header does not know stays at the zero you wrote.

- State format rises when the saved byte layout changes; behaviour revision rises when the same inputs
  produce a different frame, audio or state hash.
- API versions only append names and never invalidate a state. API 4 to 14 appended the fault constants,
  the battery query, the audio drain, the board constants and `cogmaster_cart_info`, the Sega EEPROM board,
  the axis fields, the Light Phaser, `bios` and `bios_size`, and the size-tagged struct rules. API 15 adds
  the state calls and `cogmaster_get_system_ram`; API 16 adds `COGMASTER_MACHINE_SG1000`; API 21 adds
  `COGMASTER_MACHINE_SC3000`; API 22 adds the `keys[3]` keyboard-matrix bitmap and the public key input;
  API 23 adds `COGMASTER_BOARD_MEGACART`; API 24 adds `COGMASTER_BOARD_JANGGUN`, `COGMASTER_BOARD_SEOJIN`
  and `COGMASTER_BOARD_KOREAN_188`; API 25 adds `COGMASTER_BOARD_MULTICART`; API 26 adds
  `COGMASTER_BOARD_CARDCATCHER`, `COGMASTER_BOARD_BASIC_L3`, `COGMASTER_BOARD_MUSIC_EDITOR` and
  `COGMASTER_BOARD_TEREBI`; API 27 adds `cogmaster_state_load_older`, `cogmaster_state_check`,
  `COGMASTER_STATE_OLDEST_BEHAVIOUR` and `cogmaster_versions.state_oldest_behaviour`. See
  [embedding.md](embedding.md) and
  [saves.md](saves.md), [boards.md](boards.md), [audio.md](audio.md) and [controllers.md](controllers.md)
  for what each addition means.
- Behaviour revisions 10 to 34 changed rendering, input, sound, fault recording, the SG-1000 status bits,
  the BIOS window and its page registers, and the sprite state that this format carries, and revision 29
  adds the SC-3000 machine, its PAL timing and the PAL lift for the SG-1000 family, revision 30 adds
  its keyboard matrix and the writable PPI, revision 31 adds the Megacart board, its I/O latch and
  its 32 KiB ROM window, and routes a Game Gear's `$FFFC-$FFFF` writes through the Sega mapper,
  revision 32 adds the Korean Janggun board, its four 8 KiB bank registers and its bit-reversed read
  (the Seo Jin and 188-in-1 boards share this revision), and revision 33 adds the MkII Multicart,
  its I/O latch and its 32 KiB RAM window; revision 34 adds the SG-1000 Card Catcher, the SC-3000
  BASIC Level 3 and Music Editor boards and the Terebi Oekaki board with its tablet input;
  [video](hardware/video.md),
  [controllers.md](controllers.md), [audio.md](audio.md) and this guide describe the current behaviour.

State format 10 saved battery generations; from format 18 the generation is derived on apply as above, so
the blob no longer carries it.
