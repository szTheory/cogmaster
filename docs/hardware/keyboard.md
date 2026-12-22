# Keyboard

The SC-3000 carries an 8255-compatible PPI at `$DC`-`$DF`: port A at `$DC`,
port B at `$DD`, port C at `$DE` and the control register at `$DF`. The
keyboard matrix and the two controller ports share the same 12 data bits.
The matrix is 8 rows by 12 columns, and rows 0 to 6 are the keyboard; row 7 is
the two gamepads. Software selects a row by writing it to port C; on row 7 the
pads answer the standard SG-1000 layout instead of the keyboard columns.

Sources: preparation SK1100-KEYBOARD sections 2 and 4; ares
`ares/sg/ppi/ppi.cpp` at pin `9408cb43d494` (ISC); MAME
`src/devices/bus/sg1000_exp/sk1100.cpp` at pin `1d7a454ed79e` (BSD-3);
[SMS Power Keyboard](https://www.smspower.org/Development/Keyboard) and
[SMS Power PPI](https://www.smspower.org/Development/PPI).

## The 8 by 12 matrix

Columns 0 to 7 are port A bits 0 to 7; columns 8 to 11 are port B bits 0 to 3.
`·` marks a cell with no key, which reads 1. Row 3 column 8 is `-`, the minus
key, a real cell and not an unused one.

| Row | A0 | A1 | A2 | A3 | A4 | A5 | A6 | A7 | B0 | B1 | B2 | B3 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | `1` | `Q` | `A` | `Z` | ED | `,` | `K` | `I` | `8` | · | · | · |
| 1 | `2` | `W` | `S` | `X` | SPC | `.` | `L` | `O` | `9` | · | · | · |
| 2 | `3` | `E` | `D` | `C` | HC | `/` | `;` | `P` | `0` | · | · | · |
| 3 | `4` | `R` | `F` | `V` | ID | PI | `:` | `@` | `-` | · | · | · |
| 4 | `5` | `T` | `G` | `B` | · | DA | `]` | `[` | `^` | · | · | · |
| 5 | `6` | `Y` | `H` | `N` | · | LA | CR | · | YEN | · | · | FNC |
| 6 | `7` | `U` | `J` | `M` | · | RA | UA | · | BRK | GRP | CTL | SHF |

Rows 0 to 3 hold 9 keys each (36), row 4 has 8, row 5 has 8 and row 6 has 10,
for 62 cells. The SC-3000H is sold as a 64-key keyboard; the two extra physical
keys are RESET, which is outside the matrix, and the second Shift, which shares
the one Shift cell. That breakdown is derived, not stated on the page.

The core stores no per-cell table. A key is bit `(row*12 + col)` of the public
`keys[3]` bitmap, and the read is a bitmap operation:

    pressed(r,c) = keys[(r*12+c) >> 5] >> ((r*12+c) & 31) & 1

With `P` the 12-bit pressed mask of the selected row (after ghosting), the two
port bytes are:

    PA = ~(P & $FF)                     // columns 0-7, active low
    PB = ((~(P >> 8)) & $0F) | $70      // columns 8-11 on bits 0-3, $70 above

With no keys `PA` is `$FF` and `PB` is `$7F`; with the minus key (row 3 column 8) held and row 3
selected, `PA` is `$FF` and `PB` is `$7E`.

## Ghosting

Ghosting is modelled as a bipartite graph: rows 0 to 6 and columns 0 to 11 are
19 nodes, each pressed key is an edge, and with row `R` driven low every column
in `R`'s connected component reads low. The two rules SMS Power gives are the
two edge directions of that graph: two keys in a row can make a key in another
row sharing a column read pressed, and two keys in a column can do the same for
a key in another column sharing a row. A three-key set such as `(0,0)`, `(0,1)`
and `(1,0)` therefore makes column 1 read low when row 1 is driven, with no key
of its own in that column at row 1.

The masks are derived once per frame, right after the pending input is latched,
and again after a state load. The work is bounded: 84 cell tests build the two
masks and one breadth-first walk adds each of the 19 nodes at most once, so a
ROM that polls `$DC` in a tight loop cannot make the model unbounded. The cache
is derived and is never saved.

Row 7 is a direct pad read, so the ghost graph covers rows 0 to 6 only. SMS
Power says "The two joystick ports are affected by this behavior too"; a real
pad press on row 7 is electrically in the same matrix, so a strict reading of
the page would let keyboard keys ghost a pad bit. This model does not, and that
is the one place it is narrower than the source.

Ghosting is a **modelled choice with no oracle**: neither ares nor MAME models
it, so no emulator parity test can catch a wrong model. The vectors in
`io.sc3000_keyboard` are a derivation from this model, not a measurement, and
the guide states it here rather than claiming a reference.

## Row 7: the gamepad row

On row 7 the pads read through the same pins the SG-1000 uses, so the port
model reuses the pin function rather than a second pad decoder:

- `$DC` bits 0-5 are pad 1 Up, Down, Left, Right, TL and TR; bits 6-7 are pad
  2 Up and Down. A pressed bit reads 0.
- `$DD` bits 0-3 are pad 2 Left, Right, TL and TR; bits 4-7 read 1, 1, 1 and
  the cassette input, so `$DD` answers `$70` above the pad bits.
- `$DE` (port C) reads `$FF` while port C is an input (the boot `$9B`); under `$92` both
  C nibbles are outputs and `$DE` reads the row latch. `$DF` (the control register) always
  reads `$FF`.

Written as a closed form, with `p1` and `p2` the held bits of the two pads:

    PA = (~p1 & $3F) | ((~p2 & 3) << 6)
    PB = ((~p2 >> 2) & $0F) | $70

A released pad pair reads `$FF` at `$DC` and `$7F` at `$DD`; every pad bit
held reads `$00` and `$70`. A held keyboard key never reaches this row.

## The boot row

The C latch powers up `$FF`, so row 7 is selected at power-on and the pads
answer `$DC`/`$DD` before any `$DE` write. This is ares' SC-3000 model, and it
is why the pads are readable without a writable control word. It is a
modelled choice, not a measurement: MAME resets the generic 8255 with the
control word 0, which selects row 0 and is a reset of the part rather than an
SC-3000 observation. The choice is recorded here and in the project's
DECISIONS register. A machine that powered up on row 0 would read keyboard
columns, not pads, until software wrote `$07` to `$DE`.

## The PPI

The PPI is a four-byte state machine. `struct cogmaster__ppi` holds the control
word and the three latches. Reset sets the control word to `$9B` (all four
direction groups input) and every latch to `$FF`, so row `c & 7` is 7 and the
pads answer `$DC`/`$DD` before any write. A row is selected by writing it to
port C. A port read returns the latch when its direction bit says output and
the pin function when it says input. Port C is nibble-wise: an output nibble
returns the latch and an input nibble reads `$FF`. A write stores the latch
even in input mode, so software can set a row and a direction separately. `$9B`
re-applies the directions without clearing a latch; only a machine reset
re-applies `$9B` and `$FF`.

A control write with bit 7 set stores the control word: bits 4, 3, 1 and 0 are
the A, C-upper, B and C-lower direction bits, and bits 6, 5 and 2 are the group
modes, stored and treated as mode 0. A control write with bit 7 clear is the
bit set/reset form: bits 3-1 select one port C bit and bit 0 sets or clears it,
leaving the directions and the rest of the latch alone. The control register reads
`$FF`, which is ares' and SMS Power's model. MAME's generic 8255 returns the control word instead; that is a recorded disagreement, not a measurement,
and the project follows ares and SMS Power.

## RESET and pause

RESET is not a matrix cell: it is a separate key wired to the Z80 `/NMI` line.
On the SC-3000 the core queues one NMI to `$0066` on each 0 to 1 edge of the
host's RESET level. The edge is computed at the frame boundary from the pending
level against the input already latched, so a held key counts once; releasing
and pressing again counts once more. RESET is never a CPU reset: the machine,
the PPI latches and the work RAM keep their contents, so a keyboard title can
restart itself without losing the console. The edge is a flag the Z80 already
saves, so a pending RESET rides a saved state and runs on the instance it is
loaded into.

The SC-3000 has no Pause button. The pause pair is forced to 0 on the console,
so a host that polls a Pause key cannot leave the VDP paused; on the Master
System and the Game Gear the pause edge is unchanged.

## The hosts

Both hosts supply the keyboard as the same `keys[3]` bitmap, never as a controller device. The runner takes an
optional last ` keys=` field of 21 hex digits on its script line (see [runner.md](../runner.md)); the libretro
core polls `RETRO_DEVICE_KEYBOARD` with `RETROK_*` codes once a frame, independently of the joypad ports,
mapping the primary 62-cell column only and never setting the reserved bits. The fallback column's
double-mapped keys are left out, and the Japanese legends and the RESET key are not matrix cells a host
keyboard can press.

A frontend with direct keyboard input needs RetroArch's **Game Focus** (Scroll Lock by default). Without it the
frontend's own hotkeys capture the keys and the core never sees them, so the guest appears to ignore the
keyboard.
