# Saves

How battery-backed cartridge RAM is exposed to a host and how the saves are tested. The calls and structs are in [embedding.md](embedding.md).

## Battery media

`cogmaster_get_battery` fills `cogmaster_battery` (`size`, `data`, `length`, `knowledge`,
`generation`). Set `size` to `sizeof(cogmaster_battery)`; a smaller tag is refused without
changing the output or instance. Larger outputs retain their unknown tail. Before load it
returns `COGMASTER_STATUS_ERR_NO_CONTENT`.

`COGMASTER_BATTERY_KNOWN` exposes exactly the classified persistent bytes from load, before
RAM is enabled. Its writable pointer and length stay fixed through frames, SOFT and POWER
resets until the next successful load or destruction. Fresh bytes are FF. `COGMASTER_BATTERY_NONE`
means known nonbattery content (including the test card); `COGMASTER_BATTERY_UNKNOWN` means
unidentified persistence; `COGMASTER_BATTERY_UNSUPPORTED` means known battery with unsupported
geometry. These three expose NULL, zero length and zero generation. Storage is guessed only when a host
asks, for the cartridges in [Unidentified cartridges](#unidentified-cartridges), and it is then reported as
`COGMASTER_BATTERY_ASSUMED`.

The uint64 generation starts at zero and increments once modulo 2^64 per CPU-mapped persistent
write, including a same-value write. Reads, mapper register writes, disabled cartridge writes,
volatile writes and direct host writes do not increment it. Both resets preserve bytes and
generation. Internal states do not include the generation: a load restores the old persistent
bytes (in-game progress can roll back) and advances the generation once only when those restored
bytes differ from the bytes they replace. A host that compares generations therefore flushes the
restored bytes, while a rewind that restores identical bytes does not rewrite the save file.
Hosts compare generations with their last successful flush snapshot;
acknowledge only after replacement succeeds. File persistence belongs to the host.

API version 7 adds `cogmaster_import_battery(m, data, length)`. With supported media,
lengths from zero through the exact span succeed: copy the supplied prefix and pad the
suffix with FF. NULL is accepted only for an empty import. Overlapping sources inside
the exposed span are supported. Import preserves generation, including repeated identical
imports. Snapshot generation after loading a save, before running. Oversized input returns
`COGMASTER_STATUS_ERR_SAVE_SIZE` before reading any source byte; NULL with a nonzero
accepted length returns `COGMASTER_STATUS_ERR_ARGUMENT`. Before load, or for known-none
media, import returns `COGMASTER_STATUS_ERR_NO_CONTENT`; unknown or unsupported persistence
returns `COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD`. Every refusal preserves all instance state.

On the 93C46 board an import takes either no bytes or exactly 128: any other length, even a
shorter prefix, returns `COGMASTER_STATUS_ERR_SAVE_SIZE` before a source byte is read, because
a prefix would split a two-byte word. Export is never padded, trimmed or converted, so a host
sees the 128 bytes in the order the chip keeps them.

The core accepts exact-size wrong-game data: raw bytes carry no identity. Hosts must bound
file reads to expected length plus one and keep save namespaces separate. For a missing
file, leave the fresh FF bytes or import NULL with length zero. Neither operation marks
the cartridge dirty.

### File persistence

A host that persists the battery writes through the same sequence the runner uses. It exclusively
creates a unique temporary beside the target, checks the complete write, flush, native synchronization
where supported and close, then replaces the target with POSIX `rename` or Windows `MoveFileExW`. It
acknowledges the generation only on success and cleans only its own failed temporary. The previous
target is never predeleted or truncated. The runner finishes the bounded frame on SIGINT or SIGTERM,
then flushes in ordinary control flow; a failed flush exits 1. A host applies its own signal and exit
policy. Native POSIX and WASI create the temporary exclusively
with `open` and replace within the same directory; WASI filesystem rights and durable storage remain
properties of the host's preopened directory. Windows uses wide Unicode paths; POSIX keeps path bytes
unchanged.

Replacement provides old-or-complete-new visibility on native local filesystems with atomic rename;
it is not a universal power-loss guarantee. On POSIX other than WASI the writer then opens the directory,
calls `fsync` and closes it, so the new name is durable; a filesystem that answers EINVAL or ENOTSUP for a
directory is accepted, as is a directory that refuses to open for reading (EACCES or EPERM) while still
taking the rename; any other error fails the flush and the generation stays unacknowledged. macOS
`fsync` does not flush the drive cache and `F_FULLFSYNC` is not used. Windows has no directory-sync
analogue; `MoveFileExW` writes through. Filesystem, device and network behavior can still limit crash
durability. Simultaneous writers to one target are unsupported.

The libretro adapter exposes this same writable pointer and exact length through
`retro_get_memory_data(RETRO_MEMORY_SAVE_RAM)` and `retro_get_memory_size` immediately
after content load, before guest RAM enable. The frontend restores raw bytes through
that pointer and owns file naming, reading and writing; direct restoration does not
increment CPU-write generation. Frames and frontend Restart preserve the span; SMS
Restart uses SOFT reset and Game Gear Restart uses POWER reset. Unload, failed reload
and deinitialization make callbacks return NULL/0. A later successful load creates
fresh FF storage; hosts must discard prior pointers even if the address is reused.
Other memory IDs, known nonbattery, unknown persistence and unsupported geometry
return NULL/0. The adapter performs no filesystem I/O.

`RETRO_MEMORY_SAVE_RAM` is the persistent battery bytes above. `RETRO_MEMORY_SYSTEM_RAM` is the writable
RAM the CPU sees at `$C000-$FFFF`, which the frontend exports for achievements and cheats: 8 KiB of work
RAM on the Master System and Game Gear, 1 KiB on the SG-1000 and 2 KiB on the SC-3000, and the 8 KiB cartridge RAM on a Dahjee B
SG-1000 board, which replaces the machine's 1 KiB window and mirrors through `$C000-$FFFF`, or the 32 KiB of
cartridge RAM on the Megacart, the MkII Multicart or BASIC Level 3, the whole `$8000-$FFFF` window, which
shadows the SC-3000's 2 KiB. It is NULL with length 0 before a load and
after an unload, a stable non-NULL pointer after a load, and a write through it is carried by a save-state
round trip. Neither is a save file; the frontend decides whether and where to write either one. A cheat is host
configuration, not a save; [the cheats guide](cheats.md) states the contract.

The `.info` declares `libretro_saves`, and `libretro.span.battery`, `.eeprom` and `.plain`
guard the claim: for the 32 KiB battery fixture, the 128-byte EEPROM fixture and a plain
cartridge, the span the module exports equals the library's battery length (32768, 128 and
NULL with zero). RetroArch decides how a differently sized `.srm` loads; only the runner
refuses a layout that is not its own.

## Unidentified cartridges

A cartridge the table does not identify, such as a homebrew game or a translation, reports
`COGMASTER_BATTERY_UNKNOWN`, and what it saves is lost when it is unloaded. A host can ask for a span for it:
set `cogmaster_media.unidentified_battery` to 1 before `cogmaster_load`. It is 0 by default, a size tag that
does not cover it reads as 0, and a value above 1 returns `COGMASTER_STATUS_ERR_PROFILE_REJECTED`. The runner
and the RetroArch core do not set it.

It covers an image the table does not identify that runs on the Sega mapper on a Master System or Game Gear.
Anywhere else it changes nothing, and the host reads the knowledge value to learn which case it has. It does
not cover an identified cartridge, another board, the SG-1000 or SC-3000, or an unidentified image of 48 KiB or
less that runs with no mapper, which has no cartridge RAM at all. An EEPROM game the table does not know gets a
span that never holds its save: no chip is emulated for it, and only the bytes it writes to `$8000` to drive
one land there.

The span is always 32 KiB, starts as FF and is reported as `COGMASTER_BATTERY_ASSUMED`, so a host that persists
only `COGMASTER_BATTERY_KNOWN` does not persist it. Treat it like a known span otherwise:

- When the generation has moved, write the file at an interval and on unload, not on each change: a game that
  uses cartridge RAM as work memory moves it on every frame. Such a game, or a state load, can make a file
  appear for a game that never saved.
- A state made without the option loads with it, and the reverse. Loading one holds the cartridge RAM as it was
  when the state was made, which can replace a save imported since. See [states.md](states.md).
- Name the file from your own content hash. The `sha1` of `cogmaster_probe` is empty for these images, and a
  changed image gets a new name, so its old save does not follow it.
- A later release may identify the image and give it a smaller span, and `cogmaster_import_battery` then
  returns `COGMASTER_STATUS_ERR_SAVE_SIZE`. Keep the original file and do not trim it: the game may have stored
  data in an upper part that the smaller RAM mirrors.

An older library has no such field: a newer host that sets it gets `COGMASTER_STATUS_ERR_STRUCT_SIZE` from
`cogmaster_load`, and can load again with the field 0.

## 93C46 EEPROM

A Game Gear cartridge on the Sega EEPROM board (`COGMASTER_BOARD_SEGA_EEPROM`, named `sega_eeprom`) carries a
93C46 serial EEPROM of 64 words of 16 bits. The 128 bytes are the cartridge RAM, so a host saves them through
the battery calls above with a span of 128. Each word is two bytes, little-endian (the low byte first), and a
fresh chip is all FF.

The board pages 16 KiB banks through `$FFFD`-`$FFFF` as the Sega board does, and the first 1 KiB stays fixed.
In `$FFFC`, bit 3 opens a window at exactly `$8000` and bit 7 resets the chip: chip select falls, a command in
progress is dropped and writes are locked again. Through the open window a write drives data in from bit 0, the
clock from bit 1 and chip select from bit 2, applied in that order, and a read returns the bits last written
with the low two cleared, bit 1 set and Data Out in bit 0. A byte is taken on a rising clock edge with chip
select high. The chip powers up write-disabled: WRITE, ERASE, WRAL and ERAL do nothing until EWEN, and again
after EWDS; READ always works and continues from word 63 to word 0 while the clock runs. Ready is immediate:
Data Out is high at all times except while a READ shifts data, so a game that polls for ready sees it on its
first look. There is no busy time.

The generation counter moves once per completed command that changed a byte, when chip select falls, never
per clock edge and never per WRAL byte, and not for a command that wrote the value already stored. This is a
rule of its own next to the same-value rule for battery RAM above. Importing a save does not move it.

The wiring and the chip model follow the Microchip 93C46 data sheet and the MAME `sega8_eeprom` board. They are
not verified on real hardware.

## Testing saves

The EEPROM board has its own cases: `eeprom.*` drive the chip bit by bit and the board through the bus, `fuzz.regress.eeprom`
(and the nightly libFuzzer entry) clock it with hostile streams, and `runner.save.continuation.eeprom` continues the owned fixture's
128-byte save across two fresh processes. `runner.save.continuation.normal`, `.term` and `.int` verify fresh-process numeric
continuation, missing and exact-size wrong-save controls, full save bytes and unchanged
oversize rejection; see [conformance](conformance.md). `libretro.battery.sms2` and
`.gg` restore the real classified battery fixture through the frontend's SAVE_RAM
pointer, continue 7 to 8, Restart to 9, unload/reload and restore again. They check
pre-enable and post-frame span stability, fresh FF bytes, invalidation, unknown and
no-content NULL/0 controls. `battery.continuation` independently checks both SOFT
and POWER resets with real media on SMS2 and GG: pointer, size, all bytes and generation
are unchanged, direct host writes and API imports are generation-neutral, and the
next guest write increments generation once. `battery.excluded` covers known-none,
unknown and unsupported geometry at the public battery-query boundary; mapper tests
keep volatile RAM separate. In-process tests load the production module and do not
count toward the hosted RetroArch code budget. They do not establish the hosted
save-file claim; the hosted RetroArch restart steps do. Interoperability with another emulator's save file is claimed only
for layouts that cogmaster wrote or that were measured once with released binaries
(2026-11-11, under the pinned RetroArch with the null drivers). Released Gearsystem
(option `EEPROM 93C46`) wrote the owned EEPROM fixture's save as 128 bytes starting `34 12`,
the little-endian word order cogmaster uses. Released Genesis Plus GX wrote the owned
battery fixture's save as a 3-byte file `a5 5a 01`, the first bytes cogmaster holds, not
the 32768-byte span; what it leaves beyond them is not measured. Nothing else is claimed.

Recurring save tests force create, short-write, flush, sync, close, replacement and directory-sync failures
for both first creation and overwrite. They check the old bytes, dirty retry, exclusive same-directory
temporary cleanup and preservation of unrelated temporaries. Signal and abrupt-interruption runners are
test-only builds; the installed runner has no fault injection. One such build is stopped at its first flush
with the temporary complete and the target not yet replaced: the previous save stays byte for byte and the
next run goes on from it.
