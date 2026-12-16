# Game Genie and Pro Action Replay codes

A Game Gear Game Genie code replaces a byte the cartridge answers to the CPU. A Pro Action Replay code writes a
byte to work RAM. You type the code; the core decodes it. Both are typed host input, both are decoded by the core,
and both live in the one 64-entry table. A Game Genie substitution does not write the loaded image and follows
whatever bank the mapper is answering at the moment of the read; a Pro Action Replay write lands in work RAM once
per frame. This guide gives the accepted forms and refusals, the decode, the address bounds, when each kind
applies, the model choices behind the table and the honest limits.

## Accepted codes and refusals

A code is **six, eight or nine hexadecimal digits**. The printed grouping `XXX-XXX` or `XXX-XXX-XXX` is cosmetic,
as are spaces: hyphens and spaces are stripped and letters are case-insensitive.

- **Six or nine digits** are a Game Gear **Game Genie** code. Six digits name a data byte and an address; nine add
  a compare byte and a cloak.
- **Eight digits** are the **Pro Action Replay** shape `00AAAADD`: a leading `00` prefix, a work-RAM address
  (`AAAA`) and a data byte (`DD`). The prefix is part of the format, not a value a code can change.

Both shipped hosts accept both kinds: the runner's `--cheat` and RetroArch's cheat entry decode either form and
store it in the same table.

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

A Pro Action Replay add has one bound: the address must lie inside `$C000-$DFFF`, the work RAM the console answers
before the mapper. An address outside it is refused at decode, and an SG-1000 profile is refused at every address.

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

## Capacity and matching

The table holds **64 entries**. That number is the host list's bound, not a claim about how many codes the
original device stored. A Pro Action Replay entry is a write, so every active entry writes in slot order and two
codes at one address leave the later slot's byte. The Game Genie read path keeps its own tie-break: when more than
one code matches a read, **the first match in slot order wins**, where the slot order is the host's slot index
order, lowest index first. These are model choices pinned by tests, not documented device behaviour.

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

Both are model writes to the console's work RAM, so a game that deselects work RAM through `$3E` bit 4 sees neither
the per-frame write nor the load re-apply until it reselects it.

## Formats not supported

Three formats stay deferred, each with its reason:

- **X-Terminator**, the 8 KiB Game Gear cheat-device image, because its encoding is documented by a single source
  and no second source confirms it;
- **RAM-read substitution**, a code that answers a work-RAM read with a substitute byte, because no capture confirms
  the device answers a read this way;
- a bundled **code database**, because the host supplies the codes; the core carries none.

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
- A cheat is not a **compatibility** proof: reaching a scene proves nothing about the scene, so no code produces a
  plays-correctly or compatibility verdict.

## Honest limits

The flag that says a core implements the cheat calls is a capability declaration, not a kill switch. In RetroArch
1.22.2 a per-game cheat file was applied even with `cheats = "false"` in the `.info`, so the declaration did not
suppress the code. That is the recorded result of the hosted session, stated here rather than hidden.
