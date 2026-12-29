# Boards and probing

How an image is probed and which cartridge board it gets. The calls and structs are in [embedding.md](embedding.md).

## Probing an image

`cogmaster_probe(image, n, out)` reads an image the way `load` does, without an instance: it fills a
`cogmaster_cart_info` and returns the status `load` would give for the image alone. Appended fields distinguish
`COGMASTER_PERSISTENCE_UNKNOWN`, `COGMASTER_PERSISTENCE_NONE` and `COGMASTER_PERSISTENCE_BATTERY`.
`persistent_size` is the declared extent, independent of mapper decoding. `persistence_geometry` is
`COGMASTER_GEOMETRY_NONE`, `COGMASTER_GEOMETRY_SUPPORTED` or `COGMASTER_GEOMETRY_UNSUPPORTED`.
Unknown/unsupported geometry provides no persistent span. `identified` means a whole-body SHA-1 match;
`public_identity` distinguishes public CC0 identities from owned fixture facts. `sha1` is a zero-terminated
identity string, empty on a miss. `title` is always empty: titles live in `tests/compat/catalog.tsv`, not in the
core. A database hit sets `board_source` to `COGMASTER_BOARD_SOURCE_DB`. A database row may be unsupported by
design: the probe returns `COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD` with `board` 0, the row's slot id in
`unsupported_id` and `<slot>: <reason>` in `unsupported_reason`. `video_mode` carries a verified GG SMS-mode fact, and SMS video on the 4 MiB Megacart.
Old 52-byte output tags leave the appended fields untouched. AUTO machine/region use table/header facts
before defaults; explicit choices win, and an exact 2 or 4 MiB body is decided by its size before the header
and the SC-3000 signature. These facts are independent of compatibility-ledger membership.
The probe reads only the `n` bytes
at `image`, never changes them, and gives the same answer for the same bytes. It returns
`COGMASTER_STATUS_ERR_ARGUMENT` for a NULL `image` or `out`, `COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE` outside the
load bounds, including a body over 1 MiB that is not exactly 2 or 4 MiB after any copier header (with only `image_size` filled), and `COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD` with `board` 0 and
every other field filled when no supported board fits.

| Field | Meaning |
|---|---|
| `image_size` | `n` |
| `body_offset` | 512 after a copier header, else 0 |
| `header_at` | where the ROM header was found: `0x7FF0`, `0x3FF0`, `0x1FF0`, or 0 for none |
| `checksum`, `checksum_ok` | the header's checksum, and 1 when it matches the sum over the range its size code names |
| `product_code`, `version` | the product number (decimal) and the version nibble |
| `region_code`, `rom_size_code` | the header's region and size nibbles |
| `machine_guess`, `region_guess` | the machine and region the region code names (`COGMASTER_MACHINE_*`, `COGMASTER_REGION_*`), or 0; an exact 4 MiB body sets `COGMASTER_MACHINE_SC3000` and region 0 |
| `board` | `COGMASTER_BOARD_ROM_ONLY` (1), `COGMASTER_BOARD_SEGA` (2), `COGMASTER_BOARD_CODEMASTERS` (3), `COGMASTER_BOARD_KOREAN` (4), `COGMASTER_BOARD_KOREAN_NB` (5), `COGMASTER_BOARD_HICOM` (6), `COGMASTER_BOARD_ZEMINA` (7), `COGMASTER_BOARD_NEMESIS` (8), `COGMASTER_BOARD_4PAK` (9), `COGMASTER_BOARD_SEGA_EEPROM` (10), `COGMASTER_BOARD_MEGACART` (11), COGMASTER_BOARD_JANGGUN (12), COGMASTER_BOARD_SEOJIN (13), COGMASTER_BOARD_KOREAN_188 (14), COGMASTER_BOARD_MULTICART (15), COGMASTER_BOARD_CARDCATCHER (16), COGMASTER_BOARD_BASIC_L3 (17), COGMASTER_BOARD_MUSIC_EDITOR (18) or COGMASTER_BOARD_TEREBI (19); 0 for none |
| `board_source` | what chose the board: `COGMASTER_BOARD_SOURCE_DB` (1, the table), `COGMASTER_BOARD_SOURCE_HEADER` (2), `COGMASTER_BOARD_SOURCE_HEURISTIC` (3, the scan) or `COGMASTER_BOARD_SOURCE_DEFAULT` (4, a size rule or no sign of another board); 0 when no board was chosen |
| `board_candidate` | the board the scan pointed at, 0 for none; named even when the scan refused |
| `scan_sega`, `scan_candidate`, `scan_runner_up` | store sites counted for the Sega registers, for the leading family and for the runner-up; 0 when the scan did not run |

Every header field is 0 when no header was found. The board is chosen in this order, and `board_source` says which
step decided:

1. When the size is 512 bytes past a multiple of 16 KiB, the first 512 bytes are a copier's header and are skipped.
2. The whole-image SHA-1 is looked up in the table (`board_source` database).
3. The body length, measured after any copier header, is checked against the SC-3000's two exact sizes: exactly
   4 MiB is the Megacart, exactly 2 MiB is the MkII Multicart, and any other body over 1 MiB is refused by size
   (default). The length alone decides, before any header or signature is consulted.
4. A Codemasters header at `$7FE0` (page count, BCD date, checksum and its complement, `$7FEF` zero) gives the
   Codemasters board (header).
5. An 8 KiB image whose header names the Game Gear is refused, and so is any 8 KiB image loaded as a Game Gear
   (default).
6. A valid ROM header at `$7FF0`, `$3FF0` or `$1FF0` (the magic, a region code of 3 to 7, a matching checksum and a
   checksum range inside the image) settles it: no mapper up to 48 KiB, else the Sega mapper (header). A header
   with a wrong checksum counts for nothing here.
7. When no table row or header named a machine, a headerless body carrying the Terebi Oekaki's seven ASCII
   bytes `annakmn` at `$13B3` is the Terebi board (default); otherwise the SC-3000 signatures decide:
   `SC-3000 BASIC Level 3 ver 1.0` at `$6A20` is BASIC Level 3, and `PIANO` or `music` at `$0841` is the
   Music Editor (default).
8. An image of at most 48 KiB has no mapper (default).
9. Otherwise the first 32 KiB are scanned (heuristic, or default when nothing points elsewhere).

The scan counts `LD (nn),A` store sites at instruction boundaries, so a `$32` that is an operand does not count.
It sorts the targets into families: Sega `$FFFC`-`$FFFF`, Korean `$A000`, Zemina and Nemesis `$0001`-`$0003`,
4 PAK `$3FFE`, `$7FFF` and `$BFFF`, Janggun `$6000`, Seo Jin `$FFF0`, and 188-in-1 `$2000`-`$3FFF` (the 4 PAK
addresses are checked first). A family wins with at least three
sites, at least twice the Sega count plus two, at least twice the runner-up's count plus two, and a size that fits
its board (Korean, 4 PAK and Seo Jin in whole 16 KiB pages; Zemina and 188-in-1 in whole 8 KiB banks, Zemina also
over 64 KiB). A Game
Gear region in the header, valid or not, never selects one of them. A 128 KiB Zemina image with `$00 $00 $00` at
the start and `DI; IM 1` (`F3 ED 56`) at `$1E000` is Nemesis. Janggun is found by the scan on its `$6000` store
sites and 188-in-1 on its `$2000`-`$3FFF` sites; both run. Seo Jin's `$FFF0` family only decides an unregistered body whose store sites are stored in ordinary
form: a real Seo Jin dump is byte-inverted on disk (the board reads every byte with bit 7 inverted), so its
`LD ($FFF0),A` bytes do not appear as `$32 $F0 $FF` and the table hash identifies the image first. The Sega mapper
wins when its count is at least twice the leader's plus two. Anything in between, a tie included, is refused with
the leader in `board_candidate`: a doubtful image never plays. With no store sites at all the image gets the Sega
mapper.

The SG-1000 Card Catcher (`COGMASTER_BOARD_CARDCATCHER`, 16) has no signature and no catalogue image
row, so its owned fixture's hash is the only route to the board: a real MyCard dump is not identified
and keeps the ROM-only fallback. A later signature would need a sourced rule. The board is a
passthrough with `$0000`-`$7FFF` from the card and `$8000`-`$BFFF` reading `$FF`, with no register
(MAME `src/devices/bus/sega8/ccatch.cpp` at pin `1d7a454ed79e`, BSD-3-Clause).

The boards:

- **No mapper.** The image at `$0000`, padded with `$FF` up to `$BFFF`. Writes to it change nothing.
- **Sega.** Writes to `$FFFD`, `$FFFE` and `$FFFF` select the 16 KiB bank in `$0000`, `$4000` and `$8000`; the
  first 1 KiB stays on bank 0. Bit 3 of `$FFFC` maps 16 KiB of cartridge RAM at `$8000` (bit 2 picks which of
  two banks); bits 1-0 add `$18`, `$10` or `$08` to later bank writes. Every register write also lands in work
  RAM, so `$DFFC`-`$DFFF` read them back. Fast boot leaves the banks at 0, 1 and 2.
- **Codemasters.** Writes to `$0000`, `$4000` and `$8000` select the bank in those slots; they start at 0, 1 and
  0. Bit 7 of the `$4000` write maps 8 KiB of cartridge RAM at `$A000`-`$BFFF`.
- **Korean.** A write to exactly `$A000` selects the 16 KiB bank of `$8000`-`$BFFF` (the value modulo the bank
  count); `$0000`-`$7FFF` stay on banks 0 and 1, and the banks start at 0, 1 and 2. Any other write below `$C000`
  changes nothing.
- **Korean no-bank.** No register: the image sits at `$0000` in 8 KiB banks 0 to 5, so a 32 KiB image shows its first
  16 KiB again at `$8000`. Writes change nothing.
- **Hi-Com.** A write to `$FFFF` selects the 32 KiB bank of `$0000`-`$7FFF`; the bank starts at 0, and `$8000`-`$BFFF`
  always show the first 16 KiB of the image.

- **Zemina.** Writes to exactly `$0000`, `$0001`, `$0002` and `$0003` select the 8 KiB bank of `$8000`, `$A000`,
  `$4000` and `$6000` (the value modulo twice the 16 KiB bank count); `$0000`-`$3FFF` stay fixed, and the banks start
  at 0 to 5 in order. Any other write below `$C000` changes nothing.
- **Nemesis.** The Zemina board with the last 8 KiB bank of the image at `$0000` after power-on.
- **4 PAK.** Three registers pick 16 KiB banks, each modulo the bank count: `$3FFE` for `$0000`-`$3FFF`, `$7FFF` for
  `$4000`-`$7FFF` and `$BFFF` for `$8000`-`$BFFF`, where bits 5 and 4 of the `$3FFE` value are added to the `$BFFF`
  value. Every slot starts on bank 0. The Sega registers at `$FFFD`-`$FFFF` also page it, as MAME does.
- **Janggun** (`COGMASTER_BOARD_JANGGUN`, 12). Six 8 KiB banks in `$0000`-`$BFFF`, paged by four registers: a write to
  exactly `$4000` selects the bank of `$4000`-`$5FFF`, `$6000` that of `$6000`-`$7FFF`, `$8000` that of
  `$8000`-`$9FFF` and `$A000` that of `$A000`-`$BFFF`; `$0000`-`$3FFF` stay on banks 0 and 1, and the banks start at
  0 to 5. The raw bank byte's low six bits are the bank number; when bit 7 is set every byte read comes back with its
  eight bits reversed (sprite flipping for free), so bit 6 is not wired. MAME tests the byte against `$80` and masks
  the bank to six bits (MAME src/devices/bus/sega8/rom.cpp, `sega8_janggun_device`, pin `1d7a454ed79e`, BSD-3-Clause);
  SMS Power's note says bit 6 reverses instead; ares implements no reverse and corroborates only the four writes
  (ares/ms/cartridge/board/janggun.cpp, pin `9408cb43d494`, ISC). MAME's `$FFFD`-`$FFFF` 16 KiB pair registers are not
  modelled.
- **Seo Jin** (`COGMASTER_BOARD_SEOJIN`, 13). A write to exactly `$FFF0` is the game select, and its low four bits are
  the game number: the first 1 KiB of `$0000`-`$3FFF` comes from the selected game's 32 KiB block, and every other
  16 KiB page is `(game << 1) | bank[slot]` modulo the page count. Writes to `$FFFD`, `$FFFE` and `$FFFF` page the
  16 KiB bank of `$0000`-`$3FFF`, `$4000`-`$7FFF` and `$8000`-`$BFFF`; power-on selects game 0 and banks 0, 1 and 2.
  The board takes these four writes only while the cartridge is enabled (`$3E` bit 6 clear), or on a Game Gear,
  where `$3E` does not gate the cartridge. With the cartridge disabled `$FFF0` is plain work RAM, and an enabled
  full-size BIOS pages its own banks through `$FFFD`-`$FFFF`.
  Every byte read has bit 7 inverted, so an ordinary image runs only through a bit-7-inverted bootstrap that undoes
  the inversion as it copies the program to work RAM. The rule is single-source MAME (MAME src/devices/bus/sega8/rom.cpp,
  `sega8_seojin_device`, pin `1d7a454ed79e`, BSD-3-Clause): ares has no Seo Jin board (ares board list at
  `9408cb43d494`, ISC), so the fixture fails if the inversion is dropped rather than relying on a second source.
  The list's 16 KiB RAM is the Japanese cartridge slot's external-RAM window, which no modelled machine enables;
  the board maps no cartridge RAM, and its catalogue row declares none.
- **188-in-1** (`COGMASTER_BOARD_KOREAN_188`, 14). One 8 KiB base register: a write whose `(addr & $6000) == $2000`
  sets it, which decodes `$2000`-`$3FFF` and `$A000`-`$BFFF`; `$0000`-`$3FFF` stay static, and `$4000`-`$BFFF` show
  four consecutive banks of the base exclusive-or `$1F` reduced modulo twice the page count. The scan and the owned
  fixture exercise only the `$2000`-`$3FFF` half, because a `$A000` store would raise the Korean family's count and
  muddy the board guess. MAME computes the exclusive-or at read time and ares pre-exclusive-ors at write time, so
  every written value agrees and only the untouched power-on differs: ares powers up at bank 0, MAME and this board
  at bank 31 on a 1 MiB image (MAME src/devices/bus/sega8/rom.cpp, `sega8_korean_188_device`, pin `1d7a454ed79e`,
  BSD-3-Clause; ares ares/ms/cartridge/board/k188in1.cpp, pin `9408cb43d494`, ISC). The menu entries 6 and 13 fail
  in both siblings and the cause is undiagnosed in both; it is recorded as undiagnosed, never as a property of the
  board, and the owned fixture's menu frame is pinned so a later change cannot silently move it.

The SC-3000's 4 MiB Megacart banks in 32 KiB steps and is described under the SG-1000 RAM-window section below.

The nine boards from Korean to the 188-in-1 above reduce every bank onto the image, so a bank number past the end
wraps rather than reads past the padding. Eight read through the same six 8 KiB windows; Seo Jin reads three 16 KiB
pages with the first 1 KiB from the selected game's block. They do not all bank in 8 KiB steps: Zemina, Nemesis,
Janggun and the 188-in-1 select 8 KiB banks; Korean pages one 16 KiB bank at `$8000`-`$BFFF`, Hi-Com one 32 KiB
bank at `$0000`-`$7FFF`, and 4 PAK and Seo Jin 16 KiB slots; Korean no-bank has no register at all. A bank register
write past the end of an image whose page count is not a power of two records a `mapper_range` fault, except in
Janggun and the 188-in-1, whose registers store the raw byte and are reduced onto the image without that check.
Korean no-bank and Hi-Com are
found by their hash only: nothing in the image names them; 188-in-1 is found by the scan on its `$2000`-`$3FFF`
store sites. A real Seo Jin image is found by its hash first too, because it is byte-inverted on disk and the scan
cannot see its store sites; an unregistered body whose store sites are stored in ordinary form is decided by the
`$FFF0` scan family. Zemina, Nemesis, 4 PAK, Janggun, Seo Jin and 188-in-1 load from their table rows or the scan
with no setting. The seven Game Gear cartridges with a 93C46 save chip load on the Sega EEPROM board the same way,
with a 128-byte save; the chip is described in [saves.md](saves.md).

The image is padded with `$FF` to whole 16 KiB banks, and a bank number past the end selects the bank number
modulo the bank count. Cartridge RAM starts zeroed at load, is kept by both resets and is part of the saved state.

## SG-1000 RAM-window boards

An SG-1000 cartridge otherwise runs on the ROM-only board and answers no writes. Four sourced boards add
cartridge RAM through a window in the cartridge's map; the machine's own 1 KiB of work RAM at `$C000` stays
unless a board replaces it:

- **The Castle.** 8 KiB of board RAM at `$8000`-`$9FFF`.
- **Othello.** 2 KiB at `$8000`-`$9FFF`, mirrored through that span.
- **Dahjee A.** 8 KiB at `$2000`-`$3FFF`; the machine's own 1 KiB stays at `$C000`.
- **Dahjee B.** 8 KiB over `$C000`-`$FFFF`, which replaces the machine's 1 KiB mirror.

The board is chosen hash-first: a whole-image SHA-1 in the table selects its slot, and a registered image is
never probed. With no hash match the documented probes decide: The Castle by the ten ASCII bytes `ASCII 1986` at
body `$1CC3`; Dahjee A by `$2000`-`$3FFF` reading all `$FF` and more than ten absolute stores into that span;
Dahjee B by at least 64 absolute stores into `$D000`-`$F000` in the first 32 KiB, each at an instruction
boundary. A store is `LD (nn),A` (`$32`), `LD (nn),HL` (`$22`) or an ED-prefixed `LD (nn),rr`; a store through
a pointer (`LD (HL),r`) is not counted. Two or more matches are refused with
`COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD`; a doubtful image never plays. These counts are a heuristic, not a
guarantee: a body carrying enough instruction-shaped data can still select a board, and a genuine Dahjee image
that fills its window only through a pointer keeps the machine's 1 KiB mirror. The all-`$FF` fill and the
ten-byte signature make the Castle and Dahjee A probes far harder to spoof than the Dahjee B count. All four
report `COGMASTER_BOARD_ROM_ONLY`, and the machine stays `COGMASTER_MACHINE_SG1000`, so the public board list, the
API and the state layout do not change.

The SC-3000's 2 KiB work RAM and PAL SG-1000 are modelled, PAL at 313 lines and 50.1589737 Hz. Its
three `othello`-slot rows (BASIC Level 2) declare a 2 KiB window and keep the Othello board above; its
BASIC Level III rows now run on the BASIC Level 3 board and its Music Editor rows on the Music Editor
board, both described below. The Terebi Oekaki is an SG-1000 board, also described below. Sources:
preparation SMS-CARTRIDGES-AND-PERIPHERALS section 2.2 and MAME's `src/devices/bus/sega8/rom.cpp` at
the pin in PROVENANCE.

An SC-3000 image is identified by its catalog hash, an exact 2 or 4 MiB body, a valid ROM header,
then the two SC-3000 signatures, in that order: a 4 MiB body is the Megacart and a 2 MiB body is
the MkII Multicart, while any other body over 1 MiB is refused by size. The size rule
outranks the header for those two lengths, so a 4 MiB image whose first block holds an SMS or Game
Gear header still runs as the Megacart. An I/O write to any port in `$E0-$FF` latches the raw byte in a
74LS373; the block is `(D4-D0) | (D6 << 5) | (D7 << 6)` with D5 unused, so D6 is A20 and D7 selects one of
two EPROM halves over 128 32 KiB blocks. Power-on and a power reset select block 127 at offset `$3F8000`, a
soft reset holds the latch, and a memory write below `$C000` never latches a block. The latch is a decoded
cartridge register: it records no fault and is not counted as an unmapped port. The board carries
`COGMASTER_PERSISTENCE_NONE` with a declared extent of 32768 bytes and `COGMASTER_GEOMETRY_NONE`. Sources:
preparation SMS-CARTRIDGES-AND-PERIPHERALS section 2.2's Megacart row, which carries the vendor page's
"32KB of RAM from `$8000` to `$FFFF`", and MAME's `src/devices/bus/sega8/rom.cpp` at the pin in PROVENANCE.
A Megacart is
accepted on the SC-3000 profile only; every other profile refuses it with
`COGMASTER_STATUS_ERR_PROFILE_REJECTED`. The SG-1000, SG-1000 II and Mark III `/WR` + `/MREQ`
inference is not claimed. The signature can select the machine for an unregistered headerless image
that merely holds those bytes.

The 2 MiB MkII Multicart (`COGMASTER_BOARD_MULTICART`, 15) is the same 74LS373 latch over 64 32 KiB
blocks across two EPROM halves: a write to any port in `$E0-$FF` loads it. D7 is the latch enable
rather than an address bit, so a byte with D7 clear selects block 63 whatever D0-D6 say; with D7 set
the block is `(D & 0x1F) | (D & 0x40 ? 0x20 : 0)`, D4-D0 being A15-A19 and D6 selecting the EPROM
half, while D5 is not connected. Power-on selects block 63, the top 32 KiB of the second EPROM where
the boot menu lives, and a console soft reset holds the latch because the 74LS373 has no reset line;
only the cart's own reset switch forces the block, which the core does not model. Its 32 KiB of SRAM
answers the whole `$8000`-`$FFFF` window as two 16 KiB halves that are not mirrors, shadowing the
console's 2 KiB, with the same `COGMASTER_PERSISTENCE_NONE` / 32768-byte declaration as the Megacart.
A hash-miss 2 MiB body is the Multicart too, because owners burn their own EPROMs. Sources: MAME's
`src/devices/bus/sega8/rom.cpp` at the pin in PROVENANCE (BSD-3-Clause), corroborated bit for bit by
the board designer's `SC3000Multicart_User_Manual_v1_01c.pdf` V1.01 pp.15-16 control-byte table and
its two worked examples; ares has no Multicart board and MEKA was not opened. The board is accepted
on the SC-3000 profile only.

## SC-3000 BASIC Level 3

The BASIC Level 3 cartridge (`COGMASTER_BOARD_BASIC_L3`, 17) is ROM at `$0000`-`$7FFF` with 32 KiB of
cartridge RAM answering `$8000`-`$FFFF`: the lower 16 KiB through the cartridge path and the upper 16 KiB in
place of the console's own 2 KiB, so `$8000` and `$C000` are independent and `$C800` is not a mirror of
`$C000`. `cogmaster_get_system_ram` returns the board's 32 KiB. The board is found by the 29 ASCII bytes
`SC-3000 BASIC Level 3 ver 1.0` at body `$6A20`, or by a table row. MAME's own comment is a question and is
recorded as its guess: "BASIC Level III cart featured 32K of oncart RAM, mapped at 0x8000-0xffff?"; its read
and write comments still say 8K while the code masks 32 KiB. Source: MAME's `src/devices/bus/sega8/rom.cpp`
at the pin in PROVENANCE (BSD-3-Clause).

## SC-3000 Music Editor

The Music Editor (`COGMASTER_BOARD_MUSIC_EDITOR`, 18) maps 8 KiB of read/write RAM at `$8000`-`$9FFF` with
the ROM above it, and the ROM is a modulo mirror (`m_rom[offset % m_rom_size]`): a 32 KiB body mirrors its
first 16 KiB at `$8000`-`$BFFF`, so `$A000`-`$BFFF` reads offsets `$2000`-`$3FFF` (the second 8 KiB of that
first 16 KiB). The 2 KiB MAME places at `$C000`-`$C3FF` is deliberately not installed,
because MAME's own source asks "or should it simply go to the 2K of SC3000 RAM???": the console's own 2 KiB
keeps `$C000`-`$FFFF`. This is a deliberate deviation, a third shape that is neither the full two-window
board nor the ROM-only fallback: the 8 KiB window alone, because MAME's own question marks where the second
window belongs. The board is found by `PIANO` or `music` at body `$0841`, or by a table row. Source:
MAME's `src/devices/bus/sega8/rom.cpp` at the pin in PROVENANCE (BSD-3-Clause).

The SC-3000's 8255 PPI at `$DC`-`$DF` is writable: a write to port C selects one of eight keyboard
rows and ports A and B return its twelve columns, with row 7 returning the two gamepads instead. The
matrix, the ghosting model and the sources are in [hardware/keyboard.md](hardware/keyboard.md).

## SG-1000 Terebi Oekaki

The Terebi Oekaki drawing tablet (`COGMASTER_BOARD_TEREBI`, 19) is an SG-1000 board: ROM at
`$0000`-`$7FFF` through the 16 KiB page mirror, with the pen and the latched sample in the upper
half. A write to `$6000` selects and latches an axis: bit 0 clear latches the Y sample
(`y - 1` clamped to 0..191, then `+ $20`), and bit 0 set latches the X sample (`x - 1` clamped to
4..251). `$8000` reads the pen port only, 0 while touching and 1 while up, and `$A000` reads the
latched sample. The core's aim is the Light Phaser's 1-based field coordinates, so the tablet needs no
input field of its own: the pen is the phaser's trigger (`p1` bit 4) and the axes are its absolute aim,
which both hosts already supply. The board is found by the 7 ASCII bytes `annakmn` at body `$13B3`, or
by a table row.

Two MAME disagreements are recorded, not smoothed over. MAME's address-table comment describes a
BUSY bit 7 at `$8000` and "return 0 when the pen is up" at `$A000`, but the code the core copies does
neither: `$8000` returns the pen port value alone, and `$A000` returns the latched sample
unconditionally. A write to `$A000` is a no-op, because MAME records its effect as unknown. The latched
sample lives in the mapper's one-byte `ctrl` register, saved unconditionally, so the state format does
not move. Because the Light Phaser is refused on the SC-3000 profile, the tablet is drivable on the
SG-1000 only, which is correct: it is an SG-1000 board. Source: MAME's
`src/devices/bus/sega8/rom.cpp` at the pin in PROVENANCE (BSD-3-Clause). ares implements none of these
four boards: its cartridge board list at pin `9408cb43d494` (ISC) has no Card Catcher, BASIC Level 3,
Music Editor or Terebi Oekaki device.

## Unsupported by design

A table row can name a cartridge this core does not run. The probe returns the unsupported-board status with
`board` 0, the slot's number in `unsupported_id` and `<slot>: <reason>` in `unsupported_reason`, and the runner
turns that status into exit 77. The slots and their reasons as the table states them:

- **Master Gear:** a converter, not a game.
- **X-Terminator:** a cheat device.
- **Sega Graphic Board:** a peripheral that is not emulated; its one dump is refused, where it once read as a plain pad.

Every SG-1000 board slot the list names now runs: the four RAM-window boards, the Card Catcher, the `level3`
(BASIC Level 3) slot and the Terebi Oekaki, so no SG-1000 slot stays unsupported.

## API history

The appended `cogmaster_run_result.lagged` is one when no decoded controller read occurred in that frame.
Legacy 12-byte callers receive only their original fields. The runner submits input before each frame and
receives this result. Host peeks never earn lag credit.
API version 8 appends `cogmaster_run_result.display_enabled`: the VDP display-enable latch
observed at the end of this run call, zero for the test card. It is a sampled observation;
it does not prove that every line was enabled. Older 12-byte and 16-byte callers keep their layouts.

The libretro adapter polls input once before each frame; D-pad/B/A map to the six pad bits, except that on a
Sports Pad or Paddle port the D-pad, left stick and
mouse become axis deltas. Port-1 Start maps to SMS Pause or native
GG Start, and Select drives SMS Reset. Pad/none and button descriptors are sent
to the frontend. Missing callbacks and none devices submit released levels.
Their reconnection follows the same Pause arming rule as the library. Port 2 never supplies console
controls. RetroArch Restart calls SOFT on SMS and POWER on GG; Select changes only the supported physical
Reset level and cannot restart the CPU. Both restart kinds preserve cartridge RAM.
The current versions are the ones in the header. API 15 appends the saved-state calls and
`cogmaster_get_system_ram`; API 16 appends the SG-1000 machine constant, `COGMASTER_MACHINE_SG1000`;
API 17 appends the cheat registration surface, `cogmaster_cheat`, `cogmaster_cheat_add` and
`cogmaster_cheat_clear`. API 18 grows `cogmaster_cheat` to 16 bytes with a `kind` field and appends
`COGMASTER_CHEAT_KIND_GAME_GENIE` and `COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY`.
API 19 appends `COGMASTER_CHEAT_KIND_X_TERMINATOR`, a work-RAM write.
API 20 appends `bios_size` to `cogmaster_info`. API 21 appends `COGMASTER_MACHINE_SC3000`; API 22
appends the `keys[3]` keyboard-matrix bitmap to `cogmaster_input`; API 23 appends `COGMASTER_BOARD_MEGACART`;
API 24 appends `COGMASTER_BOARD_JANGGUN`, `COGMASTER_BOARD_SEOJIN` and `COGMASTER_BOARD_KOREAN_188`;
API 25 appends `COGMASTER_BOARD_MULTICART`. API 26 appends `COGMASTER_BOARD_CARDCATCHER`,
`COGMASTER_BOARD_BASIC_L3`, `COGMASTER_BOARD_MUSIC_EDITOR` and `COGMASTER_BOARD_TEREBI`. API 27 appends
`cogmaster_state_load_older`, `cogmaster_state_check`, `COGMASTER_STATE_OLDEST_BEHAVIOUR` and
`cogmaster_versions.state_oldest_behaviour`. API 28 appends `cogmaster_media.unidentified_battery` and
`COGMASTER_BATTERY_ASSUMED` ([saves.md](saves.md#unidentified-cartridges)).
`retro_serialize` calls `cogmaster_state_save`, and `retro_unserialize` calls `cogmaster_state_load_older`, or
the strict `cogmaster_state_load` during rollback netplay, over the size `cogmaster_state_size` reports.
`cogmaster_get_system_ram` backs the `RETRO_MEMORY_SYSTEM_RAM` descriptor. [states.md](states.md) carries the
frozen behaviour, the format-20 and behaviour-35 pair and the refusal statuses, and [saves.md](saves.md), [boards.md](boards.md),
[audio.md](audio.md) and [controllers.md](controllers.md) describe the behaviour each earlier addition
names. Both state loads refuse another format. `cogmaster_state_load` also refuses another behaviour
revision, and `cogmaster_state_load_older` takes those from the floor up
([Updates and old states](states.md#updates-and-old-states)). Battery saves are raw bytes and survive a
revision change.

## Machine profiles

`fm` picks the YM2413 FM unit: AUTO attaches it only for a Japanese Master System, OFF never, ON on any Master
System; a value above ON, or ON with a Game Gear, returns `COGMASTER_STATUS_ERR_PROFILE_REJECTED`. A size tag
from before `fm` reads AUTO. See [audio](audio.md).

`video_mode` defaults to native GG on a Game Gear and SMS on either Master System.
Explicit GG video requires a Game Gear. Explicit SMS video on a Game Gear retains
the handheld machine and port decode, uses immediate SMS colours, and exposes the
full SMS field with NTSC PAR 8:7. Physical LCD resampling belongs to the host.
`cogmaster_info.video_mode` reports the resolved value. Media tags from before
this extension (40 bytes on 64-bit, 24 on 32-bit) read video mode as AUTO,
including the old tail padding. Zero the reserved media word on 64-bit systems.

Native GG crops (48,24,160,144) at 192 lines and (48,40,160,144) at 224 lines.
The selected 240-line LCD model holds the last native image and its descriptor
until POWER reset; SOFT reset retains the freeze. FULL_FIELD continues to expose
the current field independently. Both the held image and palette latch are state.
GG controller reads decode C0/C1 and DC/DD; native Start is active low at port 00.
In explicit SMS video mode Start instead raises the edge-detected Pause NMI.

`machine` selects the profile: `COGMASTER_MACHINE_AUTO` (the default, a Master
System II), `COGMASTER_MACHINE_SMS2`, `COGMASTER_MACHINE_GG` (2), or
`COGMASTER_MACHINE_SMS1` (3, the 315-5124 VDP), or
`COGMASTER_MACHINE_SG1000` (4, the TMS9918A), or `COGMASTER_MACHINE_SC3000`
(5, the same TMS9918A with 2 KiB of work RAM, no BIOS, no `$3E`/`$3F` and the SG-1000 family's PAL
rule). SMS1 uses the console boot and
port rules with address masks described in [video](hardware/video.md). The
SG-1000 family has no BIOS or FM unit: a BIOS, FM on or Game Gear video on
either returns `COGMASTER_STATUS_ERR_PROFILE_REJECTED`. The SC-3000's 8255 PPI
answers row 7, the gamepad row, so both pads read at `$DC`-`$DF` (see
[keyboard](hardware/keyboard.md)); the part is writable, so a control word
selects the row and each port's direction, and the row latch is saved with the
machine. Its 8x12 keyboard matrix is modelled, and a 4 MiB Megacart or a 2 MiB MkII Multicart
image runs there with its
32 KiB block latch; its 32 KiB of cartridge RAM answers the whole `$8000`-`$FFFF` window, shadowing the
console's 2 KiB.
`region` selects the console's region:
`COGMASTER_REGION_AUTO` (the default, export), `COGMASTER_REGION_EXPORT` or `COGMASTER_REGION_JAPAN`. `tv` selects
the video standard: `COGMASTER_TV_AUTO` (the default, NTSC), `COGMASTER_TV_NTSC` or `COGMASTER_TV_PAL`. No Game
Gear and no Japanese console was made for PAL, so `COGMASTER_TV_PAL` with either returns
`COGMASTER_STATUS_ERR_PROFILE_REJECTED`; an SG-1000 or SC-3000 takes PAL on export only, at 313 lines
and 50.1589737 Hz.

The libretro adapter reports the completed field geometry and notifies changes during
`retro_run`, continuing delivery if the frontend rejects the notification. Conversion
storage is fixed at load for 256×240. Game Gear defaults to the native 160×144 LCD
crop with 6:5 pixels (4:3 display); the square-pixel option gives 10:9.
The full-field option reveals normally hidden VDP content using the selected pixel
aspect without changing native emulation or its hashes. These options take effect
on the next frame. Machine, region/timing and Game Gear mode options require content
reload. The adapter drains `cogmaster_get_audio`
every frame before the video work and keeps no pacing state of its own.

