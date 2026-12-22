# The test card

With no cartridge and no BIOS, every frame shows the same test card. Its elements are chosen so that a host showing
the picture wrongly fails visibly. The core draws the card from a fixed rule for each pixel, never through the
video chip model, so the card's hash stays the same as the emulation grows.

## Colours

All colours are RGB444 values, `0000BBBBGGGGRRRR`:

| Name | Value |
|---|---|
| white | `0x0FFF` |
| black | `0x0000` (also the backdrop) |
| red | `0x000F` |
| green | `0x00F0` |
| blue | `0x0F00` |
| magenta | `0x0F0F` (Game Gear surround only) |

## Master System card

The picture is 256×192, with x from 0 to 255 left to right and y from 0 to 191 top to bottom. For each pixel the
first rule that matches decides the colour:

1. **Corner block.** x < 8 and y < 8: white. An 8×8 block in the top-left corner only.
2. **Frame.** x = 0, x = 255, y = 0 or y = 191: white. A one-pixel border on every edge of the picture.
3. **Top band.** y < 32: red.
4. **Bottom band.** y ≥ 161: green.
5. **Checker.** x < 64: a one-pixel checkerboard, white where x + y is odd and black where it is even.
6. **Right band.** x ≥ 193: blue.
7. **Colour chart.** The rest, x 64 to 192 and y 32 to 160. Black one-pixel grid lines run every 16 pixels, at
   x = 64, 80, …, 192 and y = 32, 48, …, 160. The 8×8 cells between them are 15×15 swatches. The swatch in
   column c (0 to 7, left to right) and row r (0 to 7, top to bottom) has red level c mod 4, green level r mod 4,
   and blue level 2 × (r div 4) + (c div 4). Each level from 0 to 3 is widened to four bits by repeating it, so the
   levels are 0x0, 0x5, 0xA and 0xF. These are the console's 64 colours, each shown once.

## Game Gear card

The 160×144 picture sits at x 48 to 207 and y 24 to 167 of a 256×192 field. Coordinates below are inside the
picture: u = x − 48 from 0 to 159 and v = y − 24 from 0 to 143. The first rule that matches decides the colour:

0. **Surround.** Any field pixel outside the picture: magenta. A correct host never shows it.
1. **Corner block.** u < 8 and v < 8: white.
2. **Frame.** u = 0, u = 159, v = 0 or v = 143: white.
3. **Top band.** v < 8: red.
4. **Bottom band.** v ≥ 136: green.
5. **Checker.** u < 16: a one-pixel checkerboard, white where u + v is odd.
6. **Right band.** u ≥ 144: blue.
7. **Colour chart.** The rest, u 16 to 143 and v 8 to 135, is 64×64 cells of 2×2 pixels. With cell column
   cx = (u − 16) div 2 and cell row cy = (v − 8) div 2, the cell's red is cx mod 16 and its green is cy mod 16.
   Its blue is 4 × (cy div 16) + (cx div 16). Red rises along each row and green down each column. Blue selects
   one of 4×4 blocks of 16×16 cells. All 4,096 RGB444 colours appear, each once.

## What each element diagnoses

| Element | What a wrong picture shows | Fault |
|---|---|---|
| Corner block | The block appears in another corner | The picture is mirrored or flipped |
| Red top, blue right | Red at the bottom, or blue on the left | A flip, as above. Blue on top with red on the right is a red/blue channel swap instead |
| White frame | An edge of the border is missing or doubled | The host crops the picture or adds a line |
| Magenta surround | Magenta appears at an edge (Game Gear) | The crop origin, width or height is wrong |
| Edges and grid lines | Straight lines lean or step from row to row | The row pitch (bytes per row) is wrong |
| Checker | Grey, soft or uneven pixels | Filtering, or scaling by a factor that is not a whole number |
| Colour charts | Swatches or cells with the wrong or repeated colours | The bytes of each pixel are swapped, or a channel is truncated. Every value of every four-bit channel appears, so any byte-order mistake changes some colour |
