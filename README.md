# cogmaster

A Sega Master System and Game Gear emulator core in C: a small library, a headless runner (`cogmaster-run`) and a
libretro core for RetroArch. One core covers the Mark III, both Master System revisions, the Japanese FM unit,
the Game Gear and the SG-1000/SC-3000.

**Status.** Runs cartridges for the Master System, Game Gear, SG-1000 and SC-3000 with sound in RetroArch. Save
states work in RetroArch: save, load, rewind and run-ahead through the frontend. The runner has no window or speaker;
it reports picture and audio hashes that are the same on every platform. It makes no promise about any single game:
the core has checked results for hundreds of cartridges and publishes them, failures included, and a title with no
checked result is listed unknown; the checks are narrow (a game boots, a frame matches, a value appears), never
"playable" or "completable". Counts and rows are in
[docs/compatibility.md](docs/compatibility.md). Not supported: the cartridge boards
the page lists as unsupported. Mark III software is the Japanese Master System: its Japan cartridges are listed under
Master System.

The core option `FM sound unit` turns the YM2413 FM unit off or on. With no content, the built-in test card still
runs unless the Boot option is `BIOS`, which boots the named BIOS instead.

## Install in RetroArch (macOS, Apple Silicon)

Paste this line into Terminal. It downloads the core and the release's checksum list, checks the core against
it, and only then puts the core and its information file into RetroArch's folders:

```sh
mkdir -p ~/Library/Application\ Support/RetroArch && cd "$(mktemp -d)" && curl -fsSL -O https://github.com/szTheory/cogmaster/releases/latest/download/cogmaster-libretro-macos-arm64.zip -O https://github.com/szTheory/cogmaster/releases/latest/download/SHA256SUMS && shasum -a 256 -c --ignore-missing SHA256SUMS && tar -xf cogmaster-libretro-macos-arm64.zip -C ~/Library/Application\ Support/RetroArch cores info
```

If the download was damaged or changed, `shasum` reports `FAILED` and nothing is installed.

On other systems, download `cogmaster-libretro-<os>-<arch>.zip` from the
[latest release](https://github.com/szTheory/cogmaster/releases/latest) (`<os>` is `linux`, `macos` or `windows`;
`<arch>` is `x64` or `arm64`), check it against `SHA256SUMS` from the same release, and copy its `cores` and
`info` folders into the folders RetroArch lists under Settings → Directory → Cores and Core Info.

## Requirements

- Linux x64/arm64: glibc 2.17+ for the core, 2.34+ for `cogmaster-run`.
- macOS 10.13+ (Intel) or 11+ (Apple Silicon).
- Windows 10+ x64/arm64, with no runtime install.

## Play a game

cogmaster ships no BIOS and no game; bring a `.sms` or `.gg` file you own, no BIOS is needed.
The same steps take `.sg` and `.sc` SG-1000 and SC-3000 files. SG-1000 and SC-3000 images run on the same core,
with the SC-3000's 2 KiB of work RAM and PAL SG-1000 timing; the SC-3000 keyboard is modelled, a 4 MiB Megacart
image runs on the SC-3000, the BASIC Level III and Music Editor boards are not emulated, and the 2 MiB Multicart
is refused by name. A 512-byte copier prefix is stripped only
when the file is 512 bytes past a multiple of 16 KiB, so a 24 KiB or 40 KiB SG-1000 file with one keeps it.
To start through a BIOS dump of your own instead, see [docs/bios.md](docs/bios.md); a dump of your own can also boot
with no cartridge, and the real BIOS checks the cartridge header, so some games that run with the default lock up
under it. A built-in-game BIOS image of 128 or 256 KiB boots the same way.

In RetroArch: Main Menu → Load Core → **Sega - MS/GG (cogmaster)**, then Load Content and pick your file. Start
Core with no content shows the built-in test card instead, unless the Boot option is `BIOS`, which boots the named
BIOS; [docs/test-card.md](docs/test-card.md) explains what each part of it checks.

On a Master System, RetroPad Start is the console's Pause button and RetroPad Select is Console Reset; on a Game
Gear, RetroPad Start is Start and Select is not wired.

A European game runs at NTSC speed until you ask for PAL: in RetroArch set **Region and timing (reload content)**
to **Export PAL**; with the runner use `--region pal`. Japanese Master System games get the FM sound unit on their
own; **FM sound unit (reload content)** or `--fm on` or `--fm off` overrides it. What is checked for each setting
is in [docs/compatibility.md](docs/compatibility.md).

With the runner, download `cogmaster-runner-<os>-<arch>.zip` from the same release, unzip it, and run 600 frames
of your file:

```sh
bin/cogmaster-run --frames 600 --hash game.sms
```

It prints the SHA-256 of the last frame's picture, the same on every platform:

```text
frame 600 sha256 <64 hex digits>
```

Add `--png 600:shot.png` to write the picture to a PNG file. Exit status 77 means the cartridge, its size or the
machine is not supported, or a BIOS you asked for is missing; see [docs/runner.md](docs/runner.md#exit-status).

With no file, the runner shows the test card, and `--machine gg` picks the Game Gear card:

```sh
bin/cogmaster-run --frames 60 --hash
```

## Documentation

- [docs/runner.md](docs/runner.md): `cogmaster-run` options, output and exit statuses; the test card is in [docs/test-card.md](docs/test-card.md).
- [docs/bios.md](docs/bios.md): starting through a BIOS dump of your own, in the runner and in RetroArch.
- [docs/controllers.md](docs/controllers.md): Sports Pad, Paddle, Light Phaser and 3-D glasses titles, and the controller options.
- [docs/cheats.md](docs/cheats.md): Game Gear Game Genie, Pro Action Replay and X-Terminator codes, the accepted forms and the limits.
- [docs/embedding.md](docs/embedding.md): using the C library from CMake, pkg-config or `add_subdirectory`.

## Legal

cogmaster ships no Sega BIOS, game or save images; your own dumps stay on your machine
([ASSET_POLICY.md](ASSET_POLICY.md)). Code from other projects enters only under permissive licences with their
notices ([PROVENANCE.md](PROVENANCE.md)). The project is not affiliated with or endorsed by Sega.

## Licence

[MIT](LICENSE). Every release archive also carries [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
