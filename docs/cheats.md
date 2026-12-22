# Game Genie, Pro Action Replay and X-Terminator codes

A Game Gear Game Genie code replaces a byte the cartridge answers to the CPU. A Pro Action Replay code writes a
byte to work RAM once per frame. An X-Terminator code writes a byte to work RAM when the CPU accepts the `$0038`
interrupt vector (IM 0 or IM 1). You type the code; the core decodes it. All three are typed host input, all
three are decoded by the core, and all three live in the one 64-entry table. A Game Genie substitution does not
write the loaded image and follows whatever bank the mapper is answering at the moment of the read; the two
work-RAM kinds write only at their own moments, described below. This guide gives the accepted forms and
refusals, the decode, the address bounds, when each kind applies, the model choices behind the table and the
honest limits.

## Accepted codes and refusals

A code is **six, eight or nine hexadecimal digits**. The printed grouping `XXX-XXX` or `XXX-XXX-XXX` is cosmetic,
as are spaces: hyphens and spaces are stripped and letters are case-insensitive.

- **Six or nine digits** are a Game Gear **Game Genie** code. Six digits name a data byte and an address; nine add
  a compare byte and a cloak.
- A **bare eight-digit** code is the **Pro Action Replay** shape `00AAAADD`: a leading `00` prefix, a work-RAM
  address (`AAAA`) and a data byte (`DD`). The prefix is part of the format, not a value a code can change.
- **Eight digits after an `xt:` prefix** (case-insensitive) are an **X-Terminator** code `PP DD LL HH`: the first
  pair is ignored, the next pair is the data byte, and the last two pairs are the work-RAM address stored
  little-endian, low byte first. A bare eight-digit string stays Pro Action Replay, so the kind is never inferred
  from the digits.

The eight-digit shape is ambiguous. `00C123C4` is valid in both formats and names two different patches: as Pro
Action Replay it is address `$C123`, data `$C4`; as X-Terminator the first pair is ignored, so it is address
`$C423`, data `$C1`. Only the explicit `xt:` prefix selects the X-Terminator rule, a bare eight-digit string stays
Pro Action Replay, and the kind is never inferred from the digits. A prefixed code whose reversed address falls
outside `$C000-$DFFF` is refused, never retried as Pro Action Replay.

The core decodes all three forms into the same table, and both hosts accept them. The runner's `--cheat` takes a
Game Genie, Pro Action Replay or `xt:` X-Terminator code. RetroArch's cheat entry decodes all three forms: a
recorded RetroArch 1.22.2 session applied `xt:004200C3` from a per-game cheat file and its picture matched the
runner's code-on frame exactly, and disabling that entry returned the plain picture.

A refused value produces a stable token and the token is never an echo of the typed string. The decoder refuses:

- a wrong length: anything other than six, eight or nine digits after the hyphens and spaces are stripped, or
  anything other than eight digits after an `xt:` prefix;
- a non-hex character, including the `?` a printed code may use as a placeholder;
- a cloak nibble other than `0` or `8` on a nine-digit code;
- a bare eight-digit code whose first two digits are not `00`;
- a work-RAM address outside the range `$C000-$DFFF`;
- an address above `$DFFF`;
- a malformed or over-long string.

An add refuses a full table. An SG-1000 family profile is refused at every address for every kind; a Game Genie
add also refuses an SG RAM-window image outright at every address.

## The decode

The code is read as individual digits, not as a packed number.

For a Game Genie code, the first two digits are the **data byte**. The next four digits are the **address**: the
last of the four moves to the front and its four bits are inverted, then the first three follow in order. A
nine-digit code adds a **compare byte** from the final three digits: the cloak is the first of the three XOR the
second, and the reference is `ror8((first digit high nibble | third digit), 2)` XOR `$BA`.

The worked vector `008-A6E-E6E` decodes to address `$18A6`, data `$00` (substituted when the cartridge byte is the
compare value), and compare `$01`; its cloak, `E` XOR `6`, is `8`, so the compare is enabled.

For a Pro Action Replay code, the first two digits are the **prefix** and must be `00`. The next four digits are
the **work-RAM address**; the last two are the **data byte**. The worked vector `00C82606` decodes to address
`$C826`, data `$06`, and `00D24009` decodes to address `$D240`, data `$09`. There is no compare and no cloak:
nothing in the decoded code itself gates the write. Only a guest that deselects work RAM through `$3E` bit 4
suppresses it.

For an X-Terminator code, the `xt:` prefix selects the rule and is not a value. The first pair is ignored, the
second pair is the **data byte**, and the last two pairs are the **work-RAM address** with the low byte first. The
worked vector `xt:004200C3` decodes to address `$C300`, data `$42`. There is no compare and no cloak.

The decode is a model derived from published arithmetic, not a hardware measurement.

## How closely it matches the sample

The rule is the source of truth and the worked vectors above record it. The vendor manual's printed sample is a
measurement, not a specification. Of the 37 codes printed in it, 25 of 37 match a published Pro Action Replay
list on both address and data, 36 of 37 addresses appear across the two published lists, 4 of 37 print `?` as a
player-chosen value and are refused as a bad digit, and 1 address is uncorroborated. A code the rule cannot
decode is refused rather than widened to fit. The counts were re-derived from the rule against those lists, not
copied from an earlier count.

## The cloak nibble

A nine-digit code's cloak is the first of its final three digits XOR the second. `8` enables the compare, `0`
disables it, and any other value is refused. The bit meaning is not documented by Sega or Galoob, so treat this
rule as a model that reproduces every published example rather than as a statement of what the device does.

## Address bounds

For a Game Genie code, two address bounds apply, and they differ. The decoder accepts addresses in `$0000-$DFFF` as
a model bound: the format can encode `$E000-$FFFF`, but the model refuses it as out of range. An add refuses an
SG-1000 family profile at every address for every kind; a Game Genie add also refuses an SG RAM-window image
outright, at every address. On the Master System and Game Gear it accepts only an address below `$C000`, and on a board that
cannot bank it also requires the address below the cartridge size. Both are model bounds: work RAM answers at
`$C000` and up before the mapper, and a non-banking board pads above the image with `$FF`, so a code there has no
real cartridge byte to substitute. [The hosted Cheats section](hosted.md#cheats) gives the route, the four reasons
memory descriptors are rejected, and both bounds in full.

A Pro Action Replay add has one bound: the address must lie inside `$C000-$DFFF`, the work RAM the console answers
before the mapper. An address outside it is refused at decode, and an SG-1000 family profile is refused at every
address.

An X-Terminator add shares that bound: the address must lie inside `$C000-$DFFF`, and an SG-1000 family profile is
refused at every address.

## When a Pro Action Replay byte is written

A Pro Action Replay data byte is written **once per frame at the frame-interrupt tick**. That tick is the model of
when the console's VBlank lands; it is not a timer and not a fixed interval, so the write falls at the same point
in every frame whatever the host's speed. The write is **not gated by the guest's interrupt state**: the device
drives the byte onto the bus, so a game that masks the frame interrupt with `DI`, or leaves the VDP's interrupt
output disabled, still receives it. The fixed tick means a code is applied at one modelled instant per frame
rather than with the device's own bus timing.

A **state load re-applies** every active Pro Action Replay code immediately after the restored memory is in place,
so the patch is back before the next frame even if the frame write has not yet run. A game that **sets** `$3E` bit
4 deselects work RAM; while that bit is set it sees neither the frame write nor the load re-apply, until it clears
the bit and reselects work RAM.

## When an X-Terminator byte is written

An X-Terminator data byte is written when the CPU **accepts the `$0038` interrupt vector**, which IM 0 and IM 1
both take. Acceptance requires **IFF1 set** and **/INT asserted**: the frame interrupt asserts it when R1 bit 5
(IE0) is set, and the line interrupt asserts it when R0 bit 4 (IE1) is set. A guest that runs `di` receives
nothing, and an IM 2 guest reads its own table and receives nothing. A guest that enables only the line interrupt
still receives the write. The write lands after the interrupt push and **before the guest handler's first
instruction**, so the handler reads the code's byte.

The write uses the same work-RAM seam as the Pro Action Replay write: a guest that sets `$3E` bit 4 deselects work
RAM and sees no write until it clears the bit. The write records no fault and moves no beam.

The moment is a **sourced model** of the device's documented handler, not a measurement.

A **state load re-applies every active X-Terminator entry** immediately after the restored memory is in place and
before any frame, subject to the restored `$3E` bit 4; this host-load write is not evidence of the interrupt model
above. Rewind and run-ahead replay with the current set, so a code toggled mid-run can diverge exactly as the state
paragraph below says.

## Capacity and matching

The table holds **64 entries**. That number is the host list's bound, not a claim about how many codes the
original device stored. A Pro Action Replay or X-Terminator entry is a write, so every active entry of either kind
writes in slot order and two codes at one address leave the later slot's byte. The Game Genie read path keeps its
own tie-break: when more than one code matches a read, **the first match in slot order wins**, where the slot order
is the host's slot index order, lowest index first. These are model choices pinned by tests, not documented device
behaviour.

## State, rewind and run-ahead

A code is host configuration: it is not machine state and it is not guest input, and it is **not serialized** with
a saved state. The consequences:

- a state load **neither clears nor doubles** the set, because the table lives outside the state and a load leaves
  it exactly as the host set it, and it **re-applies every active work-RAM code** (Pro Action Replay and
  X-Terminator) immediately after the restored memory is in place, so the patch is back before the next frame;
- a soft or power **reset preserves** the set, because the device stays in the cartridge slot;
- a successful new content load clears it, so a new game never inherits the previous one's codes;
- **rewind** replays with the current set, not the set as it was at the saved frame, so a rewind across a code
  toggle can diverge;
- **run-ahead**'s second instance must be given the same set; if the host sends codes only to the first instance,
  the second runs unpatched and its picture differs;
- with no code active, a run is byte-identical to an unmodified run.

These are model writes to the console's work RAM, so a game that deselects work RAM through `$3E` bit 4 sees
neither the per-frame write nor the load re-apply until it reselects it.

## Formats not supported

Two formats stay deferred, each with its reason:

- **RAM-read substitution**, a code that answers a work-RAM read with a substitute byte, because no capture confirms
  the device answers a read this way;
- a bundled **code database**, because the host supplies the codes; the core carries none.

Beside them, one device is not modelled: the **X-Terminator device image** itself, an 8 KiB search-and-list
program with a six-location handler. The code format is accepted and its write is modelled; the device's own menu,
search and list behaviour is not.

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
- There is no Pro Action Replay **device model**: no bus timing, no bank of stored codes and no trainer menu. The
  release models the write and nothing else.
- There is no X-Terminator **device model**: no 8 KiB search-and-list image and no six-location handler. The code
  format is accepted and its write is modelled; the device's own menu and search behaviour is not.
- A cheat is not a **compatibility** proof: reaching a scene proves nothing about the scene, so no code produces a
  plays-correctly or compatibility verdict.

## Honest limits

The flag that says a core implements the cheat calls is a capability declaration, not a kill switch. In RetroArch
1.22.2 a per-game cheat file was applied even with `cheats = "false"` in the `.info`, so the declaration did not
suppress the code. That is the recorded result of the hosted session, stated here rather than hidden.
