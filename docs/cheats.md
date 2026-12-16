# Game Genie codes

A Game Gear Game Genie code replaces a byte the cartridge answers to the CPU. You type the code; the core
decodes it and substitutes the byte on the cartridge read, so the loaded image is never written and the patch
follows whatever bank the mapper is answering at the moment of the read. This guide gives the accepted forms and
refusals, the decode, the two address bounds, the model choices behind the table and the honest limits.

## Accepted codes and refusals

A code is **six, eight or nine hexadecimal digits**. The printed grouping `XXX-XXX` or `XXX-XXX-XXX` is cosmetic,
as are spaces: hyphens and spaces are stripped and letters are case-insensitive. An **eight-digit string is the Pro
Action Replay shape** (`00AAAADD`); the library decodes and stores it as its own kind and writes its data byte to
the work-RAM address once per frame at the frame interrupt, though a shipped host still declines it this release.

A refused value produces a stable token and the token is never an echo of the typed string. The decoder refuses:

- a wrong length: anything other than six, eight or nine digits after the hyphens and spaces are stripped;
- a non-hex character, including the `?` a printed code may use as a placeholder;
- a cloak nibble other than `0` or `8` on a nine-digit code;
- an eight-digit code whose first two digits are not `00`;
- an eight-digit address outside the work-RAM range `$C000-$DFFF`;
- an address above `$DFFF`;
- a malformed or over-long string.

An add refuses a full table. An SG-1000 profile is refused at every address for both kinds; a Game Genie add also
refuses an SG RAM-window image outright at every address.

## The decode

The code is read as individual digits, not as a packed number. The first two digits are the **data byte**. The
next four digits are the **address**: the last of the four moves to the front and its four bits are inverted, then
the first three follow in order. A nine-digit code adds a **compare byte** from the final three digits: the cloak
is the first of the three XOR the second, and the reference is `ror8((first digit high nibble | third digit), 2)`
XOR `$BA`.

The worked vector `008-A6E-E6E` decodes to address `$18A6`, data `$00` (substituted when the cartridge byte is the
compare value), and compare `$01`; its cloak, `E` XOR `6`, is `8`, so the compare is enabled.

The decode is a model derived from published arithmetic, not a hardware measurement.

## The cloak nibble

A nine-digit code's cloak is the first of its final three digits XOR the second. `8` enables the compare, `0`
disables it, and any other value is refused. The bit meaning is not documented by Sega or Galoob, so treat this
rule as a model that reproduces every published example rather than as a statement of what the device does.

## Address bounds

For a Game Genie code, two address bounds apply, and they differ. The decoder accepts addresses in `$0000-$DFFF` as
a model bound: the format can encode `$E000-$FFFF`, but the model refuses it as out of range. An add refuses an
SG-1000 profile at every address for both kinds; a Game Genie add also refuses an SG RAM-window image outright, at
every address. On the Master System and Game Gear it accepts only an address below `$C000`, and on a board that
cannot bank it also requires the address below the cartridge size. Both are model bounds: work RAM answers at
`$C000` and up before the mapper, and a non-banking board pads above the image with `$FF`, so a code there has no
real cartridge byte to substitute. [The hosted Cheats section](hosted.md#cheats) gives the route, the four reasons
memory descriptors are rejected, and both bounds in full.

## Capacity and matching

The table holds **64 entries**. That number is the host list's bound, not a claim about how many codes the
original device stored. When more than one code matches a read, **the first match in slot order wins**, where the
slot order is the host's slot index order, lowest index first. Both of these are model choices pinned by tests, not
documented device behaviour.

## State, rewind and run-ahead

A code is host configuration: it is not machine state and it is not guest input, and it is **not serialized** with
a saved state. The consequences:

- a state load **neither clears nor doubles** the set, because the table lives outside the state and a load leaves
  it exactly as the host set it, and it **re-applies every active Pro Action Replay code** immediately after the
  restored memory is in place, so the patch is back before the next frame;
- a soft or power **reset preserves** the set, because the device stays in the cartridge slot;
- a successful new content load clears it, so a new game never inherits the previous one's codes;
- **rewind** replays with the current set, not the set as it was at the saved frame, so a rewind across a code
  toggle can diverge;
- **run-ahead**'s second instance must be given the same set; if the host sends codes only to the first instance,
  the second runs unpatched and its picture differs;
- with no code active, a run is byte-identical to an unmodified run.

Both writes are model writes to the console's work RAM, so a game that deselects work RAM through `$3E` bit 4
sees neither the per-frame write nor the load re-apply until it reselects it.

## Formats not supported

**X-Terminator**, the 8 KiB Game Gear cheat-device image, is still deferred.

## The Game Gear device

The Game Genie was a **Game Gear** product. The Master System had no official Game Genie; SMS use was a community
practice through a **Master Gear** adapter. The decode is bus-level, so the same codes apply on both the Master
System and Game Gear profiles, but nothing here claims an official Master System device.

## What this does not do

- There is no bundled cheat **database** and no **per-title** code table; the host supplies the codes.
- There is no cheat search or editor UI; that is frontend work.
- There is no Genesis or NES Game Genie decode, no **converter** between formats, and no second Game Genie
  format. The eight-digit Pro Action Replay shape is decoded and stored as its own kind, not translated into a
  Game Genie code.
- A cheat is not a **compatibility** proof: reaching a scene proves nothing about the scene, so no code produces a
  plays-correctly or compatibility verdict.

## Honest limits

The flag that says a core implements the cheat calls is a capability declaration, not a kill switch. In RetroArch
1.22.2 a per-game cheat file was applied even with `cheats = "false"` in the `.info`, so the declaration did not
suppress the code. That is the recorded result of the hosted session, stated here rather than hidden.

