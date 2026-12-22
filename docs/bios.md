# Starting through a BIOS

cogmaster starts a game the way the console's BIOS would have left it, with no BIOS code run. That is the default,
and it is what you want almost always. If you have a Master System or Game Gear BIOS dump of your own, the runner and
the libretro core can run it instead and let it start the cartridge. cogmaster ships no BIOS and fetches none; the
public digests of known dumps live in [ASSET_POLICY.md](../ASSET_POLICY.md) and are not repeated here.

## What you bring

A Master System image of 8,192, 131,072 or 262,144 bytes, or a Game Gear image of 1,024 bytes, which you own. A BIOS
boots with no cartridge at all: the runner and the libretro core accept `--boot bios --bios FILE` with no content, and
the BIOS runs on its own. The 131,072 and 262,144-byte images are the built-in-game images: Alex Kidd on the 128 KiB
image and Sonic on the 256 KiB one, named only to identify the images. The 16,384-byte store-display image is still not
run; when the runner recognises it, it says so and refuses it. Each image belongs to one machine: a Game Gear accepts
only the 1,024-byte image and refuses the 8, 128 and 256 KiB sizes, and a Master System refuses 1,024 bytes. The 8 KiB
images of the public table are Master System 1 class (they belong to the SMS1 and Japanese machines), so give a real
dump with `--machine sms1`; the Master System II video chip differs, and a BIOS tuned to the first one can draw
differently on it.

## The runner

```sh
bin/cogmaster-run --boot bios --bios FILE --frames 600 --hash game.sms
```

The run needs no cartridge file: give `--boot bios --bios FILE` with no game file and the BIOS runs alone; on the
Game Gear, add `--machine gg`, because with no game file the default `auto` selects a Master System II and refuses
the 1,024-byte image. `--boot fast` is the default and equals leaving the option out. `--bios FILE` is allowed only with `--boot bios`,
each option once, in any order, with every other option except `--probe` and `--expect`. Frame N of a BIOS run is not
frame N of a fast run, because the BIOS runs first, so an `--input` script written for fast boot misaligns.

| Option | Meaning |
|---|---|
| `--boot NAME` | `fast` (the default) starts the cartridge as the BIOS would have left the console, with no BIOS. `bios` starts from the BIOS named by `--bios`, runs it, and then starts the cartridge when there is one. Give it once. It is a usage error with `--probe` or `--expect`. A BIOS run starts with the BIOS's own time, so frame N of a BIOS run is not frame N of a fast run, and an `--input` script written for fast boot misaligns. Most real BIOS images check the cartridge's header, so a cartridge that runs under `fast` can lock up under `bios`. |
| `--bios FILE` | The BIOS dump to start from: 8,192, 131,072 or 262,144 bytes from a Master System, or 1,024 bytes from a Game Gear. Give it once, only with `--boot bios` (with `--boot fast` or alone it is a usage error, so adding a path never changes a hash). The runner reads at most 262,145 bytes of it. It prints one line on standard error: `BIOS recognised: NAME` when the file's SHA-1 and size are a known dump, else `BIOS not recognised (sha1 DIGEST); running it as given`. A dump of an accepted size that is not recognised still runs, so a patched dump works. Recognition names the file; it selects no machine, region or FM sound. The path and the bytes are never printed. |

| Exit | Meaning here |
|---|---|
| 2 | The command line is wrong: a repeated, empty or unknown value, or `--bios` without `--boot bios`. Nothing is read. |
| 77 | The BIOS is refused: no `--bios`, no file at that path, a file whose size does not belong to the resolved machine (a Game Gear takes only 1,024 bytes, a Master System 8,192, 131,072 or 262,144), or a size the core refuses. |
| 1 | A file could not be read: a `--bios` directory, an unreadable file or a missing cartridge. |

Every message is fixed text; none prints the path or a byte of the file. A BIOS run prints one line on standard
error: `BIOS recognised: NAME` when the file is a known dump, otherwise `BIOS not recognised (sha1 DIGEST); running
it as given`. A dump of the right size that is not in the table, a patched one for example, still boots. Recognition
only names the file: it picks no machine, region or FM sound. [runner.md](runner.md) lists the options.

## RetroArch

Put the file in RetroArch's system folder, under one of four names, and set the core option **Boot (reload
content)** to **BIOS from the system folder**; it takes effect when the content loads.

| File | Used for |
|---|---|
| `bios_J.sms` | Region **Japan NTSC** |
| `bios_E.sms` | TV **PAL** (the **Export PAL** setting of the region option) |
| `bios_U.sms` | Everything else, including **Automatic** on a game with no Japanese mark |
| `bios.gg` | The **Game Gear**, whose image is 1,024 bytes |

The name is chosen by the resolved machine, region and TV and by nothing else: no other name, no subfolder, no search
of the current folder, no fallback from one file to another and no fallback from one machine's name to another. The
Game Gear reads `bios.gg`; the three Master System names never serve a Game Gear and `bios.gg` never serves a Master
System. The path is never built from the game's file name or from an option string. A European user who has only
`bios_E.sms` and leaves the TV at the default NTSC gets the fast boot and one warning; set the region to PAL. A Game
Gear with a usable `bios.gg` starts its cartridge through that 1,024-byte BIOS, which shows the license screen, writes
`$3E` with bit 3 set and hands off to the cartridge; the BIOS answers `$0000`-`$03FF` until then. With no content,
the machine, region, video mode and FM options resolve the profile the BIOS runs on exactly as they do for a
cartridge. On a no-content load, when a loaded BIOS meets an option its machine cannot take (a Game Gear video
mode on a Master System, or PAL on a Game Gear), the region, TV, video mode and FM return to automatic and the
BIOS still boots in the machine's own video mode; the machine option stands and the load does not fail over an
option; a content load keeps the refusal.

Every refusal, an absent folder or file or a file whose size does not belong to the resolved machine, gives the
ordinary fast boot and one warning in RetroArch's log that names the file and never the folder; a Game Gear with no
usable `bios.gg` gets the fast boot and one warning, while a Game Gear with a usable file boots through it; a load
never fails because of a BIOS. A file merely sitting in the folder changes nothing until you choose the option. The
core's information file lists the four files as optional firmware. Each such row is a claim, and `libretro.host.bios`
tests it.

## What locks up, and why

A real BIOS checks the cartridge's header (the `TMR SEGA` mark and, on some consoles, the checksum and the
region) before it starts the game. Some Japanese, Korean and wrong-header games that run under fast boot fail that check and sit at the BIOS
screen for good. That is the BIOS doing what it did on the console, not a fault in the emulator, and it is why fast
boot is the default.

On the Game Gear with no cartridge, the BIOS finds no `TMR SEGA` header, leaves the display off and locks up. That is
the console's behaviour, not a defect: there is no boot logo without a cartridge, and the run stays bounded.

A BIOS-boot Reset button does not reach the CPU, and the address `$0066` belongs to the BIOS's own handler until
the BIOS has switched the cartridge on. A soft reset from the library starts the CPU again at address 0 and keeps
RAM, video memory and colour memory.

## Who answers a read

Port `$3E` switches the BIOS (bit 3), the cartridge (bit 6), the card slot (bit 5) and the expansion slot (bit 7); a
set bit switches the part off. The BIOS answers only while it is on, over a window that follows its size: an 8 KiB
image answers `$0000`-`$1FFF`; a 1 KiB Game Gear image answers `$0000`-`$03FF`; a 128 or 256 KiB image answers
`$0000`-`$BFFF`, with `$0000`-`$03FF` fixed to bank 0 and `$0400`-`$3FFF`, `$4000`-`$7FFF` and `$8000`-`$BFFF`
selected by the page registers `$FFFD`, `$FFFE` and `$FFFF` (SMS-SYSTEM section 6).

On a full-size image the three page registers power-on and both resets restore 0, 1 and 2, masked to the image's 8
or 16 pages, and a write is masked the same way. They apply only while the BIOS is enabled, the image is full-size
and the cartridge is off, so a cartridge's own mapper writes are unchanged. A cartridge never writes them; the
built-in game runs from BIOS space and pages its own code (SMS-SYSTEM section 6).

| Machine | Cartridge and BIOS both on, `$0000`-`$1FFF` for an 8 KiB image, `$0000`-`$BFFF` for a full-size image | Only one on | Neither on |
|---|---|---|---|
| Master System (SMS1, any region) | the cartridge wins | the one that is on | nothing drives the bus |
| Master System II (SMS2) | the two ANDed | the one that is on | nothing drives the bus |

The Game Gear follows its own split, keyed on `$3E` bit 3 alone (SMS-SYSTEM section 3). With bit 3 clear the 1 KiB
BIOS answers `$0000`-`$03FF` and the cartridge the rest; with it set the cartridge fills the first 1 KiB too. Bits 5,
6 and 7 do not gate the cartridge area on the Game Gear. A Game Gear game starts through a 1,024-byte Game Gear BIOS,
which sets bit 3 as part of its hand-off: the documented hand-off value is `$A8`, which has bit 3 set.

The Japanese console is whichever of the two you pick; the region never changes the rule. A real BIOS never leaves
both on: it copies itself to RAM, switches itself off and then the cartridge on. The case is reachable only by a
hostile or test image, and the core handles it within its usual bounds. These rows are models, not measurements:

- **BIOS on alone, `$2000`-`$BFFF`:** for an 8 KiB image, nothing drives the bus there. A 128 or 256 KiB image drives
  those addresses through its page registers. This is a model choice; the reference emulators disagree about the 8 KiB
  case (one mirrors the 8 KiB, one reads zeros) and nothing real depends on it.
- **An empty card or expansion slot:** when it is enabled and empty (bit 5 or bit 7 clear) and a BIOS is attached, a
  read returns `$FF` on every model, with no fault, because a real BIOS probes the card, then the cartridge, then the
  expansion slot and would otherwise be the first fault of every run. An enabled empty cartridge slot returns `$FF` as
  well. With both bits set, or with no BIOS, a card or expansion read is a fault as ever. This is a model row.
- **`$E0` at power-on:** expansion, cartridge and card off, RAM, BIOS and I/O on. It is derived from "BIOS visible,
  cartridge hidden", not measured.
- **`$DFF0` and the 0, 0, 1, 2 paging** of the fast-boot hand-off are conventions with indirect evidence: exact for
  a cartridge up to 48 KiB, an approximation after a checksum run over 64 KiB or more.

## What the tests can show

No dump is in the repository, so the tests run a self-authored BIOS-shaped image of 8,192 bytes and a synthetic paged
image at 128 and 256 KiB. The 8 KiB image writes the VDP register table and executes `di; im 1`. That table is sourced
from the Master System BIOS 1.3 `VDP_ResetData`
table for the Master System profiles; the same table and `di; im 1` are applied to the Game Gear by analogy and
pinned by test, and no Game Gear BIOS source is claimed. The video registers and the interrupt mode are thus
reproduced from the public hand-off facts as well as the window, the `$3E` walk and the mapper hand-off. The fast
boot takes the table from `src/boot.c`; the owned image writes the same table from those public facts, and the
comparator fails if either side drifts. It still cannot show what Sega's BIOS leaves
beyond those facts: the logo tiles, work RAM above `$C000`, the rest of the Z80 register file, the sound
chip's attenuation or the beam's phase. Treat a game that depends on any of those as untested under a BIOS.

The checks are named `bios.*` for the core, `runner.bios.*` for the runner, `host.bios` for the file reader and
the digest table, `libretro.host.bios` for the RetroArch option and `policy.firmware_*` for the scans that keep dumps
out of the tree and the release archives. A BIOS run of the self-authored image is also compared across the eight
platform lanes with the other device rows. A synthetic BIOS that draws a known picture, reads the pad and emits a
PSG tone is run with no cartridge at all, in both hosts. Entering Snail Maze by holding Up+1+2 on port 1 is a
non-gate verdict: it is an input event, not a boot fact.

The Game Gear gets its own pair: a self-authored 1 KiB BIOS and a 32 KiB cartridge, both built from MIT sources and
neither committed. With the cartridge present the BIOS draws a license screen, writes `$3E` with bit 3 set and hands
off; the cartridge's first frame through the BIOS is pinned and differs from its fast-boot frame. With no cartridge
the same BIOS leaves the display off, and that static lock-up is a separate case pinned on its own. Every picture is
the fixture's own, and no Game Gear BIOS source is claimed.
