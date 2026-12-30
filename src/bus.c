/* The Z80's bus in the library: the beam counters, the frame deadline, the
   memory decode and the seam functions z80.h declares. The vector harness
   defines its own seam and never links this file.

   Time is one tick per VDP clock: a line is 684 ticks, an NTSC frame 262
   lines and a PAL frame 313 (SMS-SYSTEM sections 1 and C1). The beam is kept as a line and a tick
   in the line, advanced by the ticks since the last access, so nothing here
   divides a 64-bit count. */
#include <string.h>

#include "internal.h"

#define BUS_LINE_TICKS 684u

/* The frame origin: the beam position at tick 0 after load and reset. A
   frame runs from frame-interrupt tick to frame-interrupt tick (line 192,
   tick 607 in the 192-line mode on NTSC and PAL alike, SMS-SYSTEM section 2),
   so starting there makes every frame, the first included, exactly one frame
   long. That tick's frame event counts
   as already passed. The interrupt tick itself is the VDP's to define; these
   two constants only place the start. */
#define BUS_ORIGIN_LINE 192u
#define BUS_ORIGIN_TICK 607u

/* The SG-1000's TMS9918A raises its frame interrupt on the last tick of line 192; the bus origin
   is that same tick, so a frame is still one whole frame long. Model: SMS-SYSTEM section 2 and
   MAME tms9928a.cpp. */
#define BUS_ORIGIN_TICK_TMS 683u

static uint32_t bus_origin_tick(const cogmaster *m)
{
    return cogmaster__tms(m) ? BUS_ORIGIN_TICK_TMS : BUS_ORIGIN_TICK;
}

uint32_t cogmaster__frame_ticks(const cogmaster *m)
{
    return m->tv == COGMASTER_TV_PAL ? COGMASTER__TICKS_PER_FRAME_PAL
                                     : COGMASTER__TICKS_PER_FRAME_NTSC;
}

uint32_t cogmaster__frame_lines(const cogmaster *m)
{
    return m->tv == COGMASTER_TV_PAL ? COGMASTER__LINES_PAL : COGMASTER__LINES_NTSC;
}

void cogmaster__bus_origin(cogmaster *m)
{
    m->ticks = 0u;
    m->frame = 0u;
    m->bus.at = 0u;
    m->bus.line = BUS_ORIGIN_LINE;
    m->bus.t = bus_origin_tick(m);
    m->bus.op_pc = 0u;
    m->bus.op = 0u;
    m->bus.data = 0xFFu;
    m->bus.deadline = cogmaster__frame_ticks(m);
}

/* The beam only ever moves by the ticks it is synced over, and the test card
   adds a whole frame to both, so it is the origin advanced by at, modulo the
   frame. The offset into the frame is reduced first, so nothing here divides
   a 64-bit count. */
uint32_t cogmaster__bus_beam_at(const cogmaster *m, uint64_t frame, uint64_t at)
{
    uint32_t ft = cogmaster__frame_ticks(m);
    uint64_t start = frame * ft;
    uint32_t into = at >= start ? (uint32_t)(at - start) : ft - (uint32_t)(start - at);
    return (BUS_ORIGIN_LINE * BUS_LINE_TICKS + bus_origin_tick(m) + into) % ft;
}

/* Brings the beam up to m->ticks, firing each VDP event the beam reaches
   on the way, so an access sees every event at or before its stamp. A Z80
   step is at most 23 T-states (69 ticks), so the loop runs a few times per
   access at most. */
void cogmaster__bus_sync(cogmaster *m)
{
    struct cogmaster__bus *b = &m->bus;
    uint32_t lines = cogmaster__frame_lines(m);
    uint32_t left = (uint32_t)(m->ticks - b->at);
    b->at = m->ticks;
    while (left > 0u) {
        uint32_t next = cogmaster__vdp_next_event(m, b->line, b->t);
        uint32_t gap = next - b->t;
        if (left < gap) {
            b->t += left;
            break;
        }
        left -= gap;
        if (next == BUS_LINE_TICKS) {
            b->t = 0u;
            b->line = b->line + 1u == lines ? 0u : b->line + 1u;
        } else {
            b->t = next;
            cogmaster__vdp_event(m, b->line, next);
        }
    }
}

/* No step loops inside itself (prefix byte, block-op iteration, halted M1
   and interrupt acceptance are each one step of at most 69 ticks), so the
   frame stops at most 68 ticks past its deadline, and the overshoot is
   charged to the next frame (ARCHITECTURE section 2). */
uint32_t cogmaster__bus_run_frame(cogmaster *m)
{
    uint64_t deadline = m->bus.deadline;
    while (m->ticks < deadline) {
        cogmaster__z80_step(m);
    }
    cogmaster__bus_sync(m);
    m->bus.deadline = deadline + cogmaster__frame_ticks(m);
    m->frame++;
    return (uint32_t)(m->ticks - deadline);
}

/* $3E b6, b5, b4, b3 and b7, active low, take the cartridge, the card slot, work RAM, the BIOS and
   the expansion slot off the bus (SMS-SYSTEM section 4). */
#define BUS_CART_OFF 0x40u
#define BUS_RAM_OFF 0x10u
#define BUS_BIOS_OFF 0x08u
#define BUS_SLOTS_OFF 0xA0u

/* The SG-1000 RAM-window boards: Castle maps 8 KiB at $8000-$9FFF, Othello 2 KiB mirrored
   through $8000-$9FFF, Dahjee A 8 KiB at $2000-$3FFF, and Dahjee B 8 KiB mirrored over
   $C000-$FFFF, where it replaces the machine's 1 KiB work-RAM mirror. The Music Editor maps 8 KiB
   of read/write RAM at $8000-$9FFF and its ROM above it. Every window is answered before the
   mapper and the machine work RAM (SMS-CARTRIDGES-AND-PERIPHERALS section 2.2; MAME
   src/devices/bus/sega8/rom.cpp at the pinned commit). offset is a byte inside the board's
   buffer; a smaller buffer mirrors through its span. */
static int sg_window_at(const cogmaster *m, uint16_t addr, uint32_t *offset)
{
    uint32_t base;
    /* No window is the case every frame takes, so answer it before the switch: with the Music
       Editor added the compiler builds the switch as a compare chain, and its default would
       otherwise cost more instructions than the window itself. */
    if (m->cart.sg_window == COGMASTER__SG_WINDOW_NONE) {
        return 0;
    }
    switch (m->cart.sg_window) {
    case COGMASTER__SG_WINDOW_CASTLE:
    case COGMASTER__SG_WINDOW_OTHELLO:
    case COGMASTER__SG_WINDOW_MUSIC:
        base = 0x8000u;
        break;
    case COGMASTER__SG_WINDOW_DAHJEE_A:
        base = 0x2000u;
        break;
    case COGMASTER__SG_WINDOW_DAHJEE_B:
        base = 0xC000u;
        break;
    default:
        return 0;
    }
    uint32_t end = m->cart.sg_window == COGMASTER__SG_WINDOW_DAHJEE_B ? 0x10000u : base + 0x2000u;
    if ((uint32_t)addr < base || (uint32_t)addr >= end) {
        return 0;
    }
    *offset = ((uint32_t)addr - base) & (m->cart.ram_size - 1u);
    return 1;
}

/* The boards whose cartridge RAM answers all of $8000-$FFFF: the two SC-3000 Survivors boards and
   the SC-3000 BASIC Level 3 cartridge. The lower 16 KiB answers $8000-$BFFF and the upper 16 KiB
   $C000-$FFFF, so $C800 is not a 2 KiB mirror of $C000 (the vendor page's "32KB of RAM from $8000
   to $FFFF"; MAME src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). The Megacart
   and the MkII Multicart share this window; only their block latches differ. It is answered before
   the mapper and before the console's work RAM, so the board's RAM shadows the SC-3000's 2 KiB
   rather than merging with it. offset is a byte inside the board's buffer; ram_size is 32 KiB, a
   power of two, so the mask keeps every address in $8000-$FFFF inside the allocation. */
static int survivors_window_at(const cogmaster *m, uint16_t addr, uint32_t *offset)
{
    if (!cogmaster__survivors_window(m) || m->cart.ram == NULL || addr < 0x8000u) {
        return 0;
    }
    *offset = ((uint32_t)addr - 0x8000u) & (m->cart.ram_size - 1u);
    return 1;
}

/* A device write to work RAM that is not a CPU cycle, so the beam does not move, no fault is
   recorded and the bus last-data byte keeps the value the last CPU cycle left. The decode is the
   one a CPU write answers: a board RAM window first (an SG RAM window, or a board's
   32 KiB at $8000-$FFFF), then work RAM when $3E bit 4 leaves it selected, and nothing when it is
   deselected (SMS-SYSTEM sections 3 and 4). $3E is read directly, never the derived flag. */
void cogmaster__bus_poke_ram(cogmaster *m, uint16_t addr, uint8_t v)
{
    uint32_t off;
    if (sg_window_at(m, addr, &off)) {
        m->cart.ram[off] = v;
        return;
    }
    if (survivors_window_at(m, addr, &off)) {
        m->cart.ram[off] = v;
        return;
    }
    if (addr >= 0xC000u && (m->io.mem_ctrl & BUS_RAM_OFF) == 0u) {
        m->ram[addr & m->ram_mask] = v;
    }
}

/* Cartridge slots at $0000-$BFFF through the board's mapper, a board's 32 KiB RAM
   window at $8000-$FFFF, else 8 KiB of work RAM at $C000
   mirrored up to $FFFF (SMS-SYSTEM section 3). Changes nothing, so peek
   shares it. */
static uint8_t mem_driven(const cogmaster *m, uint16_t addr)
{
    uint32_t off;
    if (sg_window_at(m, addr, &off)) {
        return m->cart.ram[off];
    }
    if (survivors_window_at(m, addr, &off)) {
        return m->cart.ram[off];
    }
    if (addr >= 0xC000u) {
        return m->ram[addr & m->ram_mask];
    }
    return cogmaster__mapper_read(m, addr);
}

/* The flag the hot read path tests: set when $3E turns the cartridge or work RAM off, or a BIOS is
   attached and enabled, which is every case a read can differ from mem_driven. With no BIOS it is
   the old mask test bit for bit. Recomputed wherever $3E or the BIOS changes. */
void cogmaster__bus_decode(cogmaster *m)
{
    uint8_t c = m->io.mem_ctrl;
    int bios_on = m->bios.size != 0u && (c & BUS_BIOS_OFF) == 0u;
    m->mem_slow = (uint8_t)(((c & (BUS_CART_OFF | BUS_RAM_OFF)) != 0u) || bios_on);
}

/* Whether the attached Master System BIOS answers addr: an 8 KiB image answers
   $0000-$1FFF and a full-size image $0000-$BFFF (SMS-SYSTEM sections 3 and 6).
   The Game Gear's 1 KiB window is checked inline by its own branch in
   mem_slow_driven, which returns before this is reached, and a 1 KiB image
   loads only on the Game Gear. */
static int bios_visible(const cogmaster *m, uint16_t addr)
{
    if (m->bios.size == 0u) {
        return 0;
    }
    if (m->bios.size == COGMASTER__BIOS_SIZE) {
        return addr < 0x2000u;
    }
    return addr < 0xC000u;
}

/* The BIOS byte at addr. An 8 KiB or 1 KiB image is linear; a full-size image
   keeps the first 1 KiB fixed at bank 0 and pages $0400-$BFFF through the three
   page registers (SMS-SYSTEM section 6). Every call site passes a window check
   first: the Game Gear caller tests addr < $0400 inline and the two Master
   System callers pass bios_visible, so a 1 KiB image is never read above
   $03FF. */
static uint8_t bios_read(const cogmaster *m, uint16_t addr)
{
    if (m->bios.size <= COGMASTER__BIOS_SIZE) {
        return m->bios.rom[addr];
    }
    if (addr < 0x0400u) {
        return m->bios.rom[addr];
    }
    uint32_t slot = (uint32_t)addr >> 14;
    return m->bios.rom[((uint32_t)m->bios.page[slot] << 14) | (addr & 0x3FFFu)];
}

/* Whether a read at addr is answered, and by what. This is the one decoder of the slow path and of
   peek; it reads $3E and the BIOS size directly and never the derived flag, so peek and this cold
   path decode truthfully even if the flag is stale. The dispatch in mem_read does test the flag, so
   every writer of $3E or the BIOS size (reset, power-on, the port write, a state load) must call
   bus_decode after it. Work RAM answers $C000 and up unless b4 turns it off. Below that the
   cartridge answers unless b6 turns it off, and the BIOS answers its window when one is attached
   and b3 enables it: $0000-$1FFF for an 8 KiB image, $0000-$BFFF for a full-size one. When both
   answer, the SMS lets the cartridge win with no corrupted data and the SMS 2 ANDs the two outputs
   (smstech section 4 hardware tests, quoted in SMS-SYSTEM section 3); a BIOS-only read above the
   window is undriven, a model row with no measurement behind it. On the Game Gear the map is fixed
   by address instead: with b3 clear the 1 KiB BIOS answers $0000-$03FF and the cartridge the rest,
   and with it set the cartridge fills the first 1 KiB too; bits 5, 6 and 7 do not gate the
   cartridge area there (SMS-SYSTEM section 3). A board RAM window (an SG RAM window, or a board's
   32 KiB at $8000-$FFFF) answers before either slot. */
static int mem_slow_driven(const cogmaster *m, uint16_t addr, uint8_t *v)
{
    uint8_t c = m->io.mem_ctrl;
    uint32_t off;
    if (sg_window_at(m, addr, &off)) {
        *v = m->cart.ram[off];
        return 1;
    }
    if (survivors_window_at(m, addr, &off)) {
        *v = m->cart.ram[off];
        return 1;
    }
    if (addr >= 0xC000u) {
        if ((c & BUS_RAM_OFF) != 0u) {
            return 0;
        }
        *v = m->ram[addr & m->ram_mask];
        return 1;
    }
    /* The Game Gear's map is fixed by address, not by the slot bits: with $3E bit 3 clear the
       1 KiB BIOS answers $0000-$03FF and the cartridge the rest; with it set the cartridge fills
       the first 1 KiB too (SMS-SYSTEM section 3). The rule holds with no BIOS attached, where the
       cartridge answers the whole range: a fast-boot Game Gear that writes bit 6 set keeps its
       cartridge. An empty cartridge board answers $FF. */
    if (m->machine == COGMASTER_MACHINE_GG) {
        int bios_on = m->bios.size != 0u && (c & BUS_BIOS_OFF) == 0u && addr < 0x0400u;
        *v = bios_on ? bios_read(m, addr) : cogmaster__mapper_read(m, addr);
        return 1;
    }
    int cart_on = (c & BUS_CART_OFF) == 0u;
    int bios_on = m->bios.size != 0u && (c & BUS_BIOS_OFF) == 0u && bios_visible(m, addr);
    if (cart_on && bios_on && m->machine == COGMASTER_MACHINE_SMS2) {
        *v = (uint8_t)(cogmaster__mapper_read(m, addr) & bios_read(m, addr));
        return 1;
    }
    if (cart_on) {
        *v = cogmaster__mapper_read(m, addr);
        return 1;
    }
    if (bios_on) {
        *v = bios_read(m, addr);
        return 1;
    }
    return 0;
}

/* The cold half of a read, taken when mem_slow is set. An undriven read records the first fault and
   counts as open bus, except that with a BIOS attached a slot-area read with the card slot or the
   expansion slot enabled (b5 or b7 clear) and nothing answering returns $FF with no fault and no
   count on every model: the BIOS probes those slots in turn and finds them empty, and the first
   fault is kept for the whole run (SMS-SYSTEM section 3). A model row, not a measurement. */
static uint8_t mem_read_slow(cogmaster *m, uint16_t addr)
{
    uint8_t v;
    if (mem_slow_driven(m, addr, &v)) {
        return v;
    }
    if (addr < 0xC000u && m->bios.size != 0u && (m->io.mem_ctrl & BUS_SLOTS_OFF) != BUS_SLOTS_OFF) {
        return 0xFFu;
    }
    cogmaster__bus_fault(m, addr, addr >= 0xC000u ? COGMASTER__DEVICE_RAM : COGMASTER__DEVICE_CART,
                         COGMASTER__FAULT_UNMAPPED_READ);
    return cogmaster__io_open_bus(m);
}

static uint8_t mem_read(cogmaster *m, uint16_t addr)
{
    if (m->mem_slow != 0u) {
        return mem_read_slow(m, addr);
    }
    return mem_driven(m, addr);
}

/* What the CPU would read at addr, without the read: no beam sync, no
   fault and no open-bus count. An enabled but empty card or expansion slot
   reads $FF on every model, as the read path does; otherwise an undriven
   address observes the retained SMS1 byte or the SMS2/GG pull-ups
   (SMS-SYSTEM C5). */
#define BUS_PEEK_NONE 0x100u

uint32_t cogmaster_peek(const cogmaster *m, uint32_t space, uint32_t addr)
{
    if (m == NULL || !m->loaded || space != COGMASTER_SPACE_BUS || addr > 0xFFFFu) {
        return BUS_PEEK_NONE;
    }
    uint8_t v;
    if (mem_slow_driven(m, (uint16_t)addr, &v)) {
        return v;
    }
    if (addr < 0xC000u && m->bios.size != 0u && (m->io.mem_ctrl & BUS_SLOTS_OFF) != BUS_SLOTS_OFF) {
        return 0xFFu;
    }
    return (uint8_t)(m->bus.data | cogmaster__profile(m).bus_pullup);
}

uint8_t cogmaster__bus_fetch(cogmaster *m, uint16_t addr, uint16_t refresh)
{
    (void)refresh;
    cogmaster__bus_sync(m);
    m->bus.data = mem_read(m, addr);
    return m->bus.data;
}

uint8_t cogmaster__bus_read(cogmaster *m, uint16_t addr)
{
    cogmaster__bus_sync(m);
    m->bus.data = mem_read(m, addr);
    return m->bus.data;
}

/* A write to the Sega registers at $FFFC-$FFFF also lands in work RAM, the
   only place the CPU can read them back (SMS-CARTRIDGES section 2.1). With
   work RAM off only the registers see it.

   $3E gates writes as it gates reads: the cartridge and work RAM are
   enabled by the slot selects it drives (SMS-SYSTEM sections 3 and 4). The
   Game Gear is the exception: its map is fixed by address, so bits 5, 6 and 7
   do not gate the cartridge area there and a write below $C000 is answered
   whatever $3E says (SMS-SYSTEM section 3). The notes do not say whether a
   cartridge's mapper still latches $FFFC-$FFFF with the cartridge off, so the
   disabled cartridge sees no write at all, the mirror of the read side; a
   write that reaches nothing records unmapped_write as the read records
   unmapped_read. The BIOS pages itself at
   $FFFD-$FFFF only while it is enabled, the image is full-size and the
   cartridge is off (SMS-SYSTEM section 6); otherwise those addresses keep the
   mapper or glasses/fault behaviour. A write at $FFF8-$FFFF goes to one
   rare-path helper that keeps all of that and also notes the 3-D glasses
   eye. */
void cogmaster__bus_write(cogmaster *m, uint16_t addr, uint8_t v)
{
    cogmaster__bus_sync(m);
    m->bus.data = v;
    uint32_t off;
    /* An SG-1000 RAM-window board's byte is answered before the mapper and the work RAM. */
    if (sg_window_at(m, addr, &off)) {
        m->cart.ram[off] = v;
        return;
    }
    /* A board's 32 KiB RAM answers $8000-$FFFF before the mapper and the work RAM. */
    if (survivors_window_at(m, addr, &off)) {
        m->cart.ram[off] = v;
        return;
    }
    int cart_on = (m->io.mem_ctrl & BUS_CART_OFF) == 0u;
    if (addr >= 0xC000u) {
        int ram_on = (m->io.mem_ctrl & BUS_RAM_OFF) == 0u;
        if (ram_on) {
            m->ram[addr & m->ram_mask] = v;
        }
        /* On the SG-1000 family all of $C000-$FFFF is RAM: no Sega mapper and
           no 3-D glasses register answer, and $3E is not decoded (SMS-SYSTEM
           section 4; MAME sg1000.cpp). */
        if (cogmaster__tms(m)) {
            return;
        }
        /* The Seo Jin board answers exactly $FFF0, its game select, and $FFFD-$FFFF, its
           three bank registers, so those latch in the mapper and the glasses and BIOS
           branches do not answer them (MAME src/devices/bus/sega8/rom.cpp,
           sega8_seojin_device::write_ram and write_mapper, pin 1d7a454ed79e). The work-RAM
           byte above is still stored, so the registers read back at $DFF0 and $DFFD-$DFFF.
           The board answers only while its cartridge is on the bus, a Game Gear or $3E bit 6
           clear; otherwise $FFF0 is plain work RAM and $FFFD-$FFFF fall to the BIOS paging or
           the mapper's gate below (MAME src/mame/sega/sms_m.cpp, sms_mapper_w and write_ram,
           pin 1d7a454ed79e, BSD-3-Clause). */
        if (m->cart.board == COGMASTER__BOARD_SEOJIN &&
            (m->machine == COGMASTER_MACHINE_GG || cart_on) &&
            (addr == 0xFFF0u || addr >= 0xFFFDu)) {
            cogmaster__mapper_write(m, addr, v);
            return;
        }
        /* A full-size BIOS pages $0400-$BFFF through $FFFD-$FFFF, masked to its
           pages, only with the cartridge off and the BIOS enabled. */
        if (addr >= 0xFFFDu && !cart_on && m->bios.size > COGMASTER__BIOS_SIZE &&
            (m->io.mem_ctrl & BUS_BIOS_OFF) == 0u) {
            uint32_t pages = m->bios.size / 0x4000u;
            m->bios.page[addr - 0xFFFDu] = (uint8_t)(v & (pages - 1u));
            return;
        }
        if (addr >= 0xFFF8u) {
            cogmaster__io_glasses_write(m, addr, v);
        } else if (!ram_on) {
            cogmaster__bus_fault(m, addr, COGMASTER__DEVICE_RAM, COGMASTER__FAULT_UNMAPPED_WRITE);
        }
        return;
    }
    /* The Game Gear's cartridge area answers writes by address alone, as it
       answers reads: bits 5, 6 and 7 do not gate it there (SMS-SYSTEM
       section 3). On the other machines $3E bit 6 turns the cartridge off. */
    if (m->machine != COGMASTER_MACHINE_GG && !cart_on) {
        cogmaster__bus_fault(m, addr, COGMASTER__DEVICE_CART, COGMASTER__FAULT_UNMAPPED_WRITE);
        return;
    }
    cogmaster__mapper_write(m, addr, v);
}

/* The VDP's port for an I/O address, or -1. The export Master System
   decodes A7, A6 and A0 only, so $40-$7F and $80-$BF mirror $7E/$7F and
   $BE/$BF; the Japanese console and the Game Gear decode the full address
   (SMS-SYSTEM section 4, SMS-VDP section 2.1). */
static int vdp_port(const cogmaster *m, uint16_t port)
{
    uint32_t p = port & 0xFFu;
    /* The SG-1000 family's TMS9918A answers $80-$BF with A0 selecting the data
       or control port; it has no $40/$41 beam counters and no $3E/$3F
       (SMS-VDP section 2.1; MAME sg1000.cpp). */
    if (cogmaster__tms(m)) {
        if ((p & 0xC0u) != 0x80u) {
            return -1;
        }
        return (p & 1u) == 0u ? COGMASTER__VDP_DATA : COGMASTER__VDP_CONTROL;
    }
    if (m->machine == COGMASTER_MACHINE_GG || m->region == COGMASTER_REGION_JAPAN) {
        if (p != 0x7Eu && p != 0x7Fu && p != 0xBEu && p != 0xBFu) {
            return -1;
        }
    }
    switch (p & 0xC1u) {
    case 0x40u:
        return COGMASTER__VDP_VCOUNT;
    case 0x41u:
        return COGMASTER__VDP_HCOUNT;
    case 0x80u:
        return COGMASTER__VDP_DATA;
    case 0x81u:
        return COGMASTER__VDP_CONTROL;
    default:
        return -1;
    }
}

/* Every port the VDP does not answer belongs to the I/O chip. */
uint8_t cogmaster__bus_in(cogmaster *m, uint16_t port)
{
    cogmaster__bus_sync(m);
    int vp = vdp_port(m, port);
    if (vp >= 0) {
        m->bus.data = cogmaster__vdp_read(m, (uint32_t)vp);
    } else {
        m->bus.data = cogmaster__io_in(m, port);
    }
    return m->bus.data;
}

/* Every write to $40-$7F reaches the PSG, stamped with the tick it is made
   at; $7F is the usual port and some games use $7E (SMS-AUDIO section 2.1).
   Reads of $7E and $7F stay the VDP's beam counters, so the PSG is write-only. */
void cogmaster__bus_out(cogmaster *m, uint16_t port, uint8_t v)
{
    cogmaster__bus_sync(m);
    m->bus.data = v;
    int vp = vdp_port(m, port);
    if (vp == COGMASTER__VDP_DATA || vp == COGMASTER__VDP_CONTROL) {
        cogmaster__vdp_write(m, (uint32_t)vp, v);
    } else if ((port & 0xC0u) == 0x40u) {
        cogmaster__psg_write(m, m->ticks, v);
    } else {
        cogmaster__io_out(m, port, v);
    }
}

/* A dot is two ticks (SMS-SYSTEM section 1). */
static void fault_at(cogmaster *m, uint16_t pc, uint16_t addr, uint8_t op, uint8_t device,
                     uint8_t kind)
{
    struct cogmaster__fault f;
    memset(&f, 0, sizeof f);
    f.frame = m->frame;
    f.line = m->bus.line;
    f.dot = m->bus.t >> 1;
    f.pc = pc;
    f.addr = addr;
    f.opcode = op;
    f.width = 8u;
    f.device = device;
    f.kind = kind;
    cogmaster__fault_record(m, &f);
}

void cogmaster__bus_fault(cogmaster *m, uint16_t addr, uint8_t device, uint8_t kind)
{
    fault_at(m, m->bus.op_pc, addr, m->bus.op, device, kind);
}

/* The step has fetched ED and op, so the instruction started two bytes
   back. */
void cogmaster__bus_ed_undefined(cogmaster *m, uint8_t op)
{
    cogmaster__bus_sync(m);
    fault_at(m, (uint16_t)(m->z80.pc - 2u), (uint16_t)(m->z80.pc - 1u), op, COGMASTER__DEVICE_CPU,
             COGMASTER__FAULT_ED_UNDEFINED);
}
