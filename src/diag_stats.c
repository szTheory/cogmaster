#include "diag_stats.h"

#include "internal.h"

/* The undriven reads the core counted but never printed. */
uint32_t cogmaster__open_bus_reads(const cogmaster *m)
{
    return m->counters.open_bus_reads;
}

/* The writes to I/O ports no device decoded; never saved. */
uint32_t cogmaster__unmapped_writes(const cogmaster *m)
{
    return m->diag_stats.unmapped_writes;
}

/* The raw mode select nibble the renderer would act on, from the single definition of M1-M4. */
uint32_t cogmaster__vdp_mode_nibble(const cogmaster *m)
{
    return cogmaster__vdp_mode(m);
}

/* The display bit as the VDP register holds it: R1 bit 6 (SMS-VDP section 2.5). */
uint32_t cogmaster__vdp_display_on(const cogmaster *m)
{
    return ((uint32_t)m->vdp.reg[1] >> 6) & 1u;
}
