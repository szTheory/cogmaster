/* The SC-3000's 8255 PPI at $DC-$DF: port A ($DC), port B ($DD), port C
   ($DE) and the control register ($DF). The two controller ports sit on
   keyboard row 7, so the same six pins cogmaster__ports_pins builds answer
   the pads when that row is latched: port A carries pad 1 bits 0-5 and pad 2
   Up/Down in bits 6-7, and port B carries pad 2 Left/Right/TL/TR in bits 0-3
   with $70 in the upper nibble (ares sg/ppi/ppi.cpp at pin 9408cb43d494;
   MAME src/devices/bus/sg1000_exp/sk1100.cpp at pin 1d7a454ed79e; preparation
   SK1100-KEYBOARD section 4).

   The part is ares' I8255 (ares/component/io/i8255/i8255.cpp at the same
   pin). Power-on leaves the control word $9B, which makes all four direction
   groups inputs, and the three latches $FF, so row = c & 7 is 7 and the pads
   answer before any write. A port reads the latch when its direction bit says
   output and the pin function when it says input; port C is nibble-wise, so
   an input nibble reads $FF; the control register always reads $FF. A write
   stores the latch even in input mode, and a control write with bit 7 clear
   is the bit set/reset form that moves one C bit without touching the
   directions or the rest of the latch. Only machine reset re-applies
   $9B/$FF. MAME's generic 8255 returns the control word on a control read;
   that is the recorded outlier (docs/hardware/keyboard.md and DECISIONS).

   Rows 0-6 are the SK-1100 keyboard matrix, 8 rows by 12 columns; row 3
   column 8 is the minus key, a real cell. The read is a bitmap,
   pressed(r,c) = keys[(r*12+c)>>5] >> ((r*12+c)&31) & 1, ghosted through the
   bipartite model in cogmaster__ppi_frame. */
#include "internal.h"

/* The pin function on a keyboard row. Rows 0-6 are the SK-1100 matrix: the
   cached ghost mask says which columns read low, columns 0-7 on port A and
   columns 8-11 on port B bits 0-3 with $70 above them. Row 3 column 8 is the
   minus key, a real cell (SMS Power Keyboard, re-fetched 2026-12-22). Row 7
   bypasses the matrix: it is the two pad bytes the SG-1000 gives, so a keyboard
   key never leaks into the pad row. */
static uint8_t ppi_pin_a(const cogmaster *m, uint32_t row)
{
    if (row == 7u) {
        uint8_t a = cogmaster__ports_pins(m, 0u, m->ticks);
        uint8_t b = cogmaster__ports_pins(m, 1u, m->ticks);
        return (uint8_t)(a | ((b & 3u) << 6));
    }
    uint32_t mask = m->ppi_ghost[row];
    return (uint8_t)~(mask & 0xFFu);
}

static uint8_t ppi_pin_b(const cogmaster *m, uint32_t row)
{
    if (row == 7u) {
        uint8_t b = cogmaster__ports_pins(m, 1u, m->ticks);
        return (uint8_t)(((b >> 2) & 0x0Fu) | 0x70u);
    }
    uint32_t mask = m->ppi_ghost[row];
    return (uint8_t)(((~(mask >> 8)) & 0x0Fu) | 0x70u);
}

/* Rebuild the ghost cache once per frame and after a load. Rows 0-6 and columns
   0-11 are the 19 nodes of a bipartite graph, each pressed key an edge; with
   row R driven low every column in R's component reads low (SMS Power PPI, the
   two rules). The direct row mask seeds the walk, so a row with no keys stores
   0. The work is bounded: 84 cell tests build the two masks and one BFS adds
   each of the 19 nodes at most once, so a hostile ROM cannot make it unbounded.
   Row 7 is a direct pad read and is deliberately outside the graph, the one
   place this model is narrower than the source (a modelled choice, no oracle:
   neither ares nor MAME models ghosting). */
void cogmaster__ppi_frame(cogmaster *m)
{
    uint16_t rowmask[7] = {0};
    uint16_t colmask[12] = {0};
    for (uint32_t r = 0u; r < 7u; r++) {
        for (uint32_t c = 0u; c < 12u; c++) {
            uint32_t bit = r * 12u + c;
            if (((m->input.keys[bit >> 5] >> (bit & 31u)) & 1u) != 0u) {
                rowmask[r] |= (uint16_t)(1u << c);
                colmask[c] |= (uint16_t)(1u << r);
            }
        }
    }
    for (uint32_t r = 0u; r < 7u; r++) {
        /* Node ids: rows 0-6 and columns 7-18. Each node joins the queue once. */
        uint32_t queue[19];
        uint32_t head = 0u, tail = 0u;
        uint16_t rows = (uint16_t)(1u << r);
        uint16_t cols = 0u;
        queue[tail++] = r;
        while (head < tail) {
            uint32_t node = queue[head++];
            if (node < 7u) {
                uint16_t add = rowmask[node];
                uint16_t fresh = (uint16_t)(add & (uint16_t)~cols);
                cols |= add;
                for (uint32_t c = 0u; c < 12u; c++) {
                    if ((fresh & (uint16_t)(1u << c)) != 0u) {
                        queue[tail++] = 7u + c;
                    }
                }
            } else {
                uint16_t add = colmask[node - 7u];
                uint16_t fresh = (uint16_t)(add & (uint16_t)~rows);
                rows |= add;
                for (uint32_t rr = 0u; rr < 7u; rr++) {
                    if ((fresh & (uint16_t)(1u << rr)) != 0u) {
                        queue[tail++] = rr;
                    }
                }
            }
        }
        m->ppi_ghost[r] = cols;
    }
}

uint8_t cogmaster__ppi_read(const cogmaster *m, uint32_t port)
{
    uint8_t control = m->io.ppi.control;
    uint32_t row = m->io.ppi.c & 7u;
    switch (port & 0xFFu) {
    case 0xDCu:
        return (control & 0x10u) != 0u ? ppi_pin_a(m, row) : m->io.ppi.a;
    case 0xDDu:
        return (control & 0x02u) != 0u ? ppi_pin_b(m, row) : m->io.ppi.b;
    case 0xDEu: {
        uint8_t lower = (control & 0x01u) != 0u ? 0x0Fu : (uint8_t)(m->io.ppi.c & 0x0Fu);
        uint8_t upper = (control & 0x08u) != 0u ? 0xF0u : (uint8_t)(m->io.ppi.c & 0xF0u);
        return (uint8_t)(lower | upper);
    }
    default: /* 0xDF, the control register */
        return 0xFFu;
    }
}

void cogmaster__ppi_write(cogmaster *m, uint32_t port, uint8_t value)
{
    switch (port & 0xFFu) {
    case 0xDCu:
        m->io.ppi.a = value;
        return;
    case 0xDDu:
        m->io.ppi.b = value;
        return;
    case 0xDEu:
        m->io.ppi.c = value;
        return;
    default: /* 0xDF, the control register */
        break;
    }
    if ((value & 0x80u) != 0u) {
        m->io.ppi.control = value;
        return;
    }
    /* The bit set/reset form: bits 3-1 choose one port C bit, bit 0 its level. */
    uint8_t bit = (uint8_t)((value >> 1) & 7u);
    if ((value & 1u) != 0u) {
        m->io.ppi.c |= (uint8_t)(1u << bit);
    } else {
        m->io.ppi.c &= (uint8_t)~(1u << bit);
    }
}
