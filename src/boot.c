/* Fast boot: the state the BIOS hands a cartridge, set directly and with no
   BIOS code (SMS-SYSTEM C7; ARCHITECTURE section 9). */
#include <string.h>

#include "internal.h"

void cogmaster__boot_handoff(cogmaster *m, int power)
{
    struct cogmaster__z80 *z = &m->z80;
    /* The Z80 after /RESET: PC, I, R, IFF1, IFF2 and IM 0; AF $FFFF; the
       other pairs are left 0 by convention. The Master System and Game Gear
       BIOSes leave SP at $DFF0 in interrupt mode 1 after their di; im 1; the
       SG-1000 family has no interrupt-mode change and stays at IM 0. */
    memset(z, 0, sizeof *z);
    if (!cogmaster__tms(m)) {
        z->im = 1u;
    }
    z->reg[COGMASTER__Z80_A] = 0xFFu;
    z->reg[COGMASTER__Z80_F] = 0xFFu;
    z->sp = cogmaster__tms(m) ? 0x0000u : 0xDFF0u;
    if (power) {
        memset(m->ram, 0, sizeof m->ram);
    }
    /* The Master System BIOS stores its last port $3E value, $AB, at $C000;
       whether the Game Gear BIOS does is unverified, so it is left alone,
       and the SG-1000 family has no $3E latch or hand-off byte. */
    if (m->machine == COGMASTER_MACHINE_SMS1 || m->machine == COGMASTER_MACHINE_SMS2) {
        m->ram[0] = 0xABu;
    }
    /* The BIOS leaves the Sega mapper paged 0, 0, 1, 2 ($FFFC to $FFFF);
       the values it wrote to the RAM mirror are not documented, so the
       mirror is left alone (SMS-SYSTEM C7). */
    cogmaster__mapper_reset(m, power);
    /* A no-BIOS hand-off already has zero page registers: every path that
       clears the BIOS installs a zeroed struct, and a state load refuses a
       nonzero page with no BIOS, so nothing is reset here. */
    /* $3E as the BIOS leaves it ($AB, or $A8 on the Game Gear), $3F $FF and
       the Game Gear's own ports at their power-on values (C7). */
    cogmaster__io_reset(m);
    /* The sourced BIOS VDP_ResetData table (public annotated
       disassembly, maxim-zhao/smsbioses Bios13.asm; recorded in
       .planning/research/FEATURES.md section 4.1):
       R0 $36, R1 $A0, R2-R5 $FF, R6 $FB, R7-R9 $00 and R10 $FF, with the
       address/code latch left in CRAM-write mode at $10. R1 $A0 sets IE0 and
       clears the display, so the boot field is the backdrop. The TMS9918A has
       no such hand-off and keeps its power-on registers. */
    if (!cogmaster__tms(m)) {
        struct cogmaster__vdp *v = &m->vdp;
        v->reg[0] = 0x36u;
        v->reg[1] = 0xA0u;
        v->reg[2] = 0xFFu;
        v->reg[3] = 0xFFu;
        v->reg[4] = 0xFFu;
        v->reg[5] = 0xFFu;
        v->reg[6] = 0xFBu;
        v->reg[7] = 0x00u;
        v->reg[8] = 0x00u;
        v->reg[9] = 0x00u;
        v->reg[10] = 0xFFu;
        v->addr = 0x10u;
        v->code = COGMASTER__VDP_CODE_CRAM_WRITE;
    }
}

/* Power-on with a BIOS attached: the Z80 starts at address 0 with the BIOS visible and the BIOS
   does the hand-off itself (SMS-SYSTEM section 2 and section 3). Nothing the fast boot sets is
   set here: no $AB at the top of work RAM (the BIOS writes it), no cartridge-visible $3E.
   The Z80 after /RESET has PC, I, R, IM 0 and both flip-flops clear, and AF and SP $FFFF (the
   section marks this unverified). Work RAM clears on power and is kept on a soft reset. The
   mapper is at its power-on banks 0, 0, 1, 2: exact for a cartridge up to 48 KiB and an
   approximation after the BIOS checksums a larger one. $3E is $E0 (expansion, cartridge and card
   off; RAM, BIOS and I/O on): a derived constant, the value that BIOS visible and cartridge
   hidden force, which MAME builds the same way and ares approximates with only the BIOS enabled;
   it is not a value measured from a BIOS. The VDP keeps the power-on device reset that runs before
   this function; only the fast boot overlays the sourced BIOS table (SMS-SYSTEM section 2). */
void cogmaster__boot_power_on(cogmaster *m, int power)
{
    struct cogmaster__z80 *z = &m->z80;
    memset(z, 0, sizeof *z);
    z->reg[COGMASTER__Z80_A] = 0xFFu;
    z->reg[COGMASTER__Z80_F] = 0xFFu;
    z->sp = 0xFFFFu;
    if (power) {
        memset(m->ram, 0, sizeof m->ram);
    }
    cogmaster__mapper_reset(m, power);
    cogmaster__io_reset(m);
    m->io.mem_ctrl = 0xE0u;
    /* A full-size image pages $0400-$BFFF at power-on 0, 1 and 2, masked to the
       image's 8 or 16 pages; an 8 KiB image has no pages (SMS-SYSTEM section 6). */
    if (m->bios.size > COGMASTER__BIOS_SIZE) {
        uint32_t mask = m->bios.size / 0x4000u - 1u;
        m->bios.page[0] = 0u;
        m->bios.page[1] = (uint8_t)(1u & mask);
        m->bios.page[2] = (uint8_t)(2u & mask);
    } else {
        memset(m->bios.page, 0, sizeof m->bios.page);
    }
    cogmaster__bus_decode(m);
}
