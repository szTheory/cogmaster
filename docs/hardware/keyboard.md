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
[SMS Power PPI](https://www.smspower.org/Development/PPI).

## Row 7: the gamepad row

On row 7 the pads read through the same pins the SG-1000 uses, so the port
model reuses the pin function rather than a second pad decoder:

- `$DC` bits 0-5 are pad 1 Up, Down, Left, Right, TL and TR; bits 6-7 are pad
  2 Up and Down. A pressed bit reads 0.
- `$DD` bits 0-3 are pad 2 Left, Right, TL and TR; bits 4-7 read 1, 1, 1 and
  the cassette input, so `$DD` answers `$70` above the pad bits.
- `$DE` (port C) and `$DF` (the control register) read `$FF`.

Written as a closed form, with `p1` and `p2` the held bits of the two pads:

    PA = (~p1 & $3F) | ((~p2 & 3) << 6)
    PB = ((~p2 >> 2) & $0F) | $70

A released pad pair reads `$FF` at `$DC` and `$7F` at `$DD`; every pad bit
held reads `$00` and `$70`.

## The boot row

The C latch powers up `$FF`, so row 7 is selected at power-on and the pads
answer `$DC`/`$DD` before any `$DE` write. This is ares' SC-3000 model, and it
is why the pads are readable without a writable control word. It is a
modelled choice, not a measurement: MAME resets the generic 8255 with the
control word 0, which selects row 0 and is a reset of the part rather than an
SC-3000 observation. The choice is recorded here and in the project's
DECISIONS register. A machine that powered up on row 0 would read keyboard
columns, not pads, until software wrote `$07` to `$DE`.

## What is modelled now, and what waits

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

The keyboard matrix, the `keys[3]` input surface, the RESET key on the Z80
`/NMI` line (handled at `$0066`) and state format 20 are the next keyboard step.
Until the matrix lands, rows 0-6 read `$FF` on port A and `$7F` on port B, as a
released row does.
