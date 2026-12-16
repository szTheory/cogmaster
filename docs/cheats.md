# Game Genie codes

A Game Gear Game Genie code replaces a byte the cartridge answers to the CPU. You type the code; the core
decodes it and substitutes the byte on the cartridge read, so the loaded image is never written and the patch
follows whatever bank the mapper is answering at the moment of the read. This guide gives the accepted forms and
refusals, the decode, the two address bounds, the model choices behind the table and the honest limits.

## Accepted codes and refusals

A code is **six or nine hexadecimal digits**. The printed grouping `XXX-XXX` or `XXX-XXX-XXX` is cosmetic, as are
spaces: hyphens and spaces are stripped and letters are case-insensitive. An **eight-digit string is the Pro
Action Replay shape** (`00AAAADD`), not a Game Gear Game Genie code, so it is refused rather than guessed.

A refused value produces a stable token and the token is never an echo of the typed string. The parser refuses:

- a wrong length: anything other than six or nine digits after the hyphens and spaces are stripped, including the
  eight-digit Pro Action Replay shape;
- a non-hex character, including the `?` a printed code may use as a placeholder;
- a cloak nibble other than `0` or `8` on a nine-digit code;
- an address above `$DFFF`;
- a full table;
- a malformed or over-long string.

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

Two address bounds apply, and they differ. The decoder accepts addresses in `$0000-$DFFF` as a model bound: the
format can encode `$E000-$FFFF`, but the model refuses it as malformed. An add accepts only an address below
`$C000` and below the cartridge size, a model bound, because work RAM and the SG window answer before the mapper
and a code there would be silently inert. [The hosted Cheats section](hosted.md#cheats) gives the route and the
four reasons for these bounds in full.

## Capacity and matching

The table holds 64 entries and the first code in slot order that matches wins.

## State, rewind and run-ahead

A code is host configuration, not machine state, and it is not serialized.

## Formats not supported

Pro Action Replay and X-Terminator are deferred.

## The Game Gear device

The Game Genie was a Game Gear product; the Master System had no official one.

## What this does not do

There is no bundled database and no compatibility claim.

## Honest limits

In RetroArch 1.22.2 a `cheats = "false"` line did not stop a per-game cheat file being applied, so the flag is
not a kill switch.
