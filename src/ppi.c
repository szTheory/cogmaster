/* The SC-3000's 8255 PPI at $DC-$DF: port A ($DC), port B ($DD), port C
   ($DE) and the control register ($DF). The two controller ports sit on
   keyboard row 7, so the same six pins cogmaster__ports_pins builds answer
   the pads when that row is latched: port A carries pad 1 bits 0-5 and pad 2
   Up/Down in bits 6-7, port B carries pad 2 Left/Right/TL/TR in bits 0-3
   with $70 in the upper nibble, and port C and the control register read
   $FF (ares sg/ppi/ppi.cpp at pin 9408cb43d494; MAME
   src/devices/bus/sg1000_exp/sk1100.cpp at pin 1d7a454ed79e; preparation
   SK1100-KEYBOARD section 4).

   The C latch powers up $FF, so row 7 is the boot row and the pads answer
   before any $DE write: that is ares' SC-3000 model. MAME's generic 8255
   reset clears the control word to 0, which selects row 0 and is a reset of
   the part, not an SC-3000 measurement; the choice is recorded in
   docs/hardware/keyboard.md and DECISIONS. Phase 53 is stateless: A and B
   are inputs, port C and the control register are read-only $FF, and a
   write to $DC-$DF latches nothing. Phase 54 owns the writable control
   word, the A/B/C latches, rows 0-6 and the keyboard matrix. */
#include "internal.h"

uint8_t cogmaster__ppi_read(const cogmaster *m, uint32_t port)
{
    uint8_t a = cogmaster__ports_pins(m, 0u, m->ticks);
    uint8_t b = cogmaster__ports_pins(m, 1u, m->ticks);
    switch (port & 0xFFu) {
    case 0xDCu:
        return (uint8_t)(a | ((b & 3u) << 6));
    case 0xDDu:
        return (uint8_t)(((b >> 2) & 0x0Fu) | 0x70u);
    default:
        return 0xFFu;
    }
}
