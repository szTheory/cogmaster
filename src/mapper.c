/* The cartridge boards: no mapper, the Sega mapper and the Codemasters
   mapper, dispatched by a switch on the board (SMS-CARTRIDGES section 2).
   The image is padded to whole 16 KiB pages, so a bank number is reduced
   modulo the page count when it is written and every read stays inside the
   image (section 2.4). */
#include <string.h>

#include "internal.h"

#define SLOT_MASK 0x3FFFu
/* Slot 0's first 1 KiB stays on bank 0 on the Sega board, so the interrupt
   vectors never move (section 2.1). */
#define SEGA_FIXED 0x0400u
/* $FFFC: b3 maps cartridge RAM into slot 2, b2 picks its 16 KiB bank, and
   b1-0 shift every later bank write (section 2.1). */
#define SEGA_RAM_ON 0x08u
#define SEGA_RAM_BANK 0x04u
#define SEGA_SHIFT 0x03u
/* Codemasters: bit 7 of a $4000 write maps 8 KiB of cartridge RAM at
   $A000-$BFFF (section 2.2). */
#define CM_RAM_ON 0x80u
#define CM_RAM_BASE 0xA000u

/* The bank a written value selects: the value plus the Sega shift, modulo
   the page count. */
static uint8_t bank_of(const cogmaster *m, uint32_t v)
{
    return (uint8_t)(m->cart.pages != 0u ? v % m->cart.pages : 0u);
}

/* A bank register write: past the end of a power-of-two image the high
   bits are not wired and the bank wraps, which games rely on; past the end
   of any other image there is no ROM to wrap onto, so it is a fault
   (section 2.4). */
static uint8_t bank_write(cogmaster *m, uint16_t addr, uint32_t v)
{
    uint32_t pages = m->cart.pages;
    if (v >= pages && (pages & (pages - 1u)) != 0u) {
        cogmaster__bus_fault(m, addr, COGMASTER__DEVICE_MAPPER, COGMASTER__FAULT_MAPPER_RANGE);
    }
    return bank_of(m, v);
}

static uint8_t rom_at(const cogmaster *m, uint32_t bank, uint16_t addr)
{
    return m->cart.rom[bank << 14 | (addr & SLOT_MASK)];
}

/* A clamped int32, for the Terebi Oekaki's axis samples. */
static int32_t clamp_int(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void cogmaster__mapper_reset(cogmaster *m, int power)
{
    struct cogmaster__mapper *p = &m->mapper;
    /* The Survivors boards' block latch is a 74LS373 with no reset line, so a soft reset holds it
       while every other board's registers come up fresh. */
    uint8_t held = p->ctrl;
    memset(p, 0, sizeof *p);
    switch (m->cart.board) {
    case COGMASTER__BOARD_SEGA:
        /* The 315-5235 powers up with $FFFD-$FFFF at 0, 1, 2, which the
           BIOS also leaves (section 2.1; SMS-SYSTEM C7). */
        p->bank[0] = bank_of(m, 0u);
        p->bank[1] = bank_of(m, 1u);
        p->bank[2] = bank_of(m, 2u);
        break;
    case COGMASTER__BOARD_CODEMASTERS:
        /* Power-on banks 0, 1, 0 (section 2.2). */
        p->bank[0] = bank_of(m, 0u);
        p->bank[1] = bank_of(m, 1u);
        p->bank[2] = bank_of(m, 0u);
        break;
    case COGMASTER__BOARD_MEGACART:
        /* Power-on selects block 127, the top 32 KiB of the second EPROM at offset $3F8000
           (MAME src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
        p->ctrl = power ? 0xFFu : held;
        break;
    case COGMASTER__BOARD_MULTICART:
        /* Power-on leaves the 74LS373 with all bits set, so the block is $FF = 63: the top 32 KiB
           of the second EPROM, where the boot menu lives. The 74LS373 has no reset line, so a
           console soft reset holds the latch; only the cart's own reset switch forces the block,
           which the core does not model (MAME src/devices/bus/sega8/rom.cpp at the pinned commit,
           BSD-3-Clause; the board designer's manual states the same in ROM 1 block 31 terms). */
        p->ctrl = power ? 0xFFu : held;
        break;
    case COGMASTER__BOARD_CARDCATCHER:
        /* No register: the card window and the $FF window are fixed, so the reset above is the
           whole of it (MAME src/devices/bus/sega8/ccatch.cpp at pin 1d7a454ed79e, BSD-3-Clause). */
        break;
    case COGMASTER__BOARD_BASIC_L3:
        /* No register: the ROM window and the 32 KiB RAM window are fixed, so the reset above is
           the whole of it (MAME sega8_basic_l3_device, src/devices/bus/sega8/rom.cpp at the pinned
           commit, BSD-3-Clause). */
        break;
    case COGMASTER__BOARD_MUSIC_EDITOR:
        /* No register: the ROM window and the 8 KiB RAM window are fixed, so the reset above is the
           whole of it (MAME sega8_music_editor_device at the pinned commit, BSD-3-Clause). */
        break;
    case COGMASTER__BOARD_TEREBI:
        /* No register of its own: the memset above clears the latched sample, which MAME's
           device_reset also clears (it clears only m_tvdraw_data); the ROM is fixed and the pen and
           axes are read live from the input snapshot (MAME sega8_terebi_device at the pinned
           commit, BSD-3-Clause). */
        break;
    default:
        cogmaster__mapext_reset(m);
        break;
    }
}

/* The passthrough boards appended after the 188-in-1: the Card Catcher, BASIC Level 3, the Music
   Editor and the Terebi Oekaki. They are answered from mapper_read_raw's default arm rather than
   its switch, because their labels would widen the switch's value range and the compiler rebuilds
   the decision tree from that range, putting a test for them ahead of the boards every frame
   reads. The arms themselves are unchanged. */
static uint8_t mapper_read_passthrough(const cogmaster *m, uint16_t addr)
{
    switch (m->cart.board) {
    case COGMASTER__BOARD_CARDCATCHER:
        /* $0000-$7FFF comes from the card and $8000-$BFFF reads $FF; there is no register
           (MAME src/devices/bus/sega8/ccatch.cpp at pin 1d7a454ed79e, BSD-3-Clause:
           read_cart returns the card below $8000 and $FF above). */
        if (addr >= 0x8000u)
            return 0xFFu;
        return addr < m->cart.size ? m->cart.rom[addr] : 0xFFu;
    case COGMASTER__BOARD_BASIC_L3:
        /* The ROM is a modulo mirror, MAME's m_rom[offset % m_rom_size], not the ROM-only arm's
           linear-then-$FF; the board's 32 KiB RAM window at $8000-$FFFF is answered in src/bus.c
           before the mapper, so only $0000-$7FFF reaches this arm (MAME sega8_basic_l3_device,
           src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
        return m->cart.rom[addr % m->cart.size];
    case COGMASTER__BOARD_MUSIC_EDITOR:
        /* The ROM is a modulo mirror, MAME's m_rom[offset % m_rom_size], so a 32 KiB body mirrors
           its first 16 KiB at $8000-$BFFF and a smaller rounded body mirrors its whole content;
           this differs from the ROM-only arm's linear-then-$FF. The 8 KiB RAM window answers
           $8000-$9FFF in src/bus.c before the mapper, so $A000-$BFFF reaches this arm and reads
           offsets $2000-$3FFF, the second 8 KiB of the first 16 KiB. The console's 2 KiB at
           $C000-$FFFF is also answered in src/bus.c (MAME sega8_music_editor_device,
           src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
        return m->cart.rom[addr % m->cart.size];
    case COGMASTER__BOARD_TEREBI: {
        /* $8000 is the pen port only (0 touching, 1 up): MAME does not synthesize the BUSY bit 7
           its address-table comment describes, so neither does the core. $A000 is the latched
           sample unconditionally, even with the pen up, where the comment says 0. Every other
           address is the ROM through MAME's m_rom_bank_base[bank] * $4000 + (addr & $3FFF), with
           the bank base reduced modulo the page count, so a rounded 8 KiB body shows its first
           16 KiB in every slot (MAME sega8_terebi_device at the pinned commit, BSD-3-Clause). */
        if (addr == 0x8000u)
            return (uint8_t)((m->input.p1 & 0x10u) != 0u ? 0u : 1u);
        if (addr == 0xA000u)
            return m->mapper.ctrl;
        uint32_t pages = m->cart.size / 16384u;
        if (pages == 0u)
            pages = 1u;
        return m->cart.rom[((((uint32_t)addr >> 14) % pages) << 14) | (addr & SLOT_MASK)];
    }
    default:
        return cogmaster__mapext_read(m, addr);
    }
}

/* The cartridge answer before any substitution: the seven returns the boards
   have always made. Kept static so the compiler inlines it into the wrapper. */
static uint8_t mapper_read_raw(const cogmaster *m, uint16_t addr)
{
    const struct cogmaster__mapper *p = &m->mapper;
    uint32_t slot = (uint32_t)addr >> 14;
    switch (m->cart.board) {
    case COGMASTER__BOARD_SEGA:
        if (addr < SEGA_FIXED) {
            return m->cart.rom[addr];
        }
        /* A family profile drops the board's cartridge RAM, so the register can
           name a window that was never allocated; a guest or a re-sealed state
           must read the ROM, never NULL. */
        if (slot == 2u && (p->ctrl & SEGA_RAM_ON) != 0u && m->cart.ram_size != 0u) {
            uint32_t base = (p->ctrl & SEGA_RAM_BANK) != 0u ? 0x4000u : 0u;
            return m->cart.ram[(base | (addr & SLOT_MASK)) & (m->cart.ram_size - 1u)];
        }
        return rom_at(m, p->bank[slot], addr);
    case COGMASTER__BOARD_CODEMASTERS:
        if (addr >= CM_RAM_BASE && (p->ctrl & CM_RAM_ON) != 0u && m->cart.ram_size != 0u) {
            return m->cart.ram[addr & (m->cart.ram_size - 1u)];
        }
        return rom_at(m, p->bank[slot], addr);
    case COGMASTER__BOARD_ROM_ONLY:
        /* Linear: the image, then $FF up to $BFFF (section 2.1). */
        return addr < m->cart.size ? m->cart.rom[addr] : 0xFFu;
    case COGMASTER__BOARD_MEGACART: {
        /* One of the 128 32 KiB blocks of the two EPROM halves: D4-D0 are the low five block
           bits, D7-D6 the top two through a shift of one, so D6 is A20 and D7 selects the half
           (MAME src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). The board's
           32 KiB RAM window at $8000-$FFFF is answered in src/bus.c before the mapper, so $C000+
           never reaches this arm; the guard below only keeps a stray caller from reading ROM. */
        if (addr >= 0x8000u)
            return 0xFFu;
        uint32_t block = (uint32_t)(p->ctrl & 0x1Fu) | (uint32_t)((p->ctrl & 0xC0u) >> 1);
        uint32_t off = (block << 15) | (addr & 0x7FFFu);
        return off < m->cart.size ? m->cart.rom[off] : 0xFFu;
    }
    case COGMASTER__BOARD_MULTICART: {
        /* One of 64 32 KiB blocks across the two EPROM halves. D7 is the latch enable, not an
           address bit, so a byte with D7 clear selects block 63 whatever D0-D6 say; with D7 set,
           D4-D0 are A15-A19 and D6 selects the EPROM half, while D5 is not connected (MAME
           src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause; the board designer's
           manual prints the same Q0-Q7 table and its worked examples agree). MAME's expression is
           (offset & 0x7fff) | ((m_block << 15) % m_rom_size): the modulo wraps the reset value
           $FF onto block 63, and for a 2 MiB image the other binding agrees. The board's 32 KiB
           RAM window at $8000-$FFFF is answered in src/bus.c before the mapper, so the guard
           below only keeps a stray caller from reading ROM. */
        if (addr >= 0x8000u)
            return 0xFFu;
        uint32_t block =
            (p->ctrl & 0x80u) != 0u
                ? ((uint32_t)(p->ctrl & 0x1Fu) | ((p->ctrl & 0x40u) != 0u ? 0x20u : 0u))
                : 0x3Fu;
        uint32_t off = (block << 15) | (addr & 0x7FFFu);
        return off < m->cart.size ? m->cart.rom[off] : 0xFFu;
    }
    default:
        return mapper_read_passthrough(m, addr);
    }
}

/* The one funnel every cartridge byte passes. With no code active the branch
   is not taken and the raw byte is returned unchanged. */
uint8_t cogmaster__mapper_read(const cogmaster *m, uint16_t addr)
{
    uint8_t v = mapper_read_raw(m, addr);
    if (m->cheats.count != 0u) {
        v = cogmaster__cheat_apply(m, addr, v);
    }
    return v;
}

void cogmaster__mapper_write(cogmaster *m, uint16_t addr, uint8_t v)
{
    struct cogmaster__mapper *p = &m->mapper;
    switch (m->cart.board) {
    case COGMASTER__BOARD_SEGA:
        if (addr >= 0xFFFCu) {
            if (addr == 0xFFFCu) {
                /* Bits 7, 4 and 1-0 are stored: no shipped game uses them, and
                   a write to them is not a fault (SMS-CARTRIDGES section 2.1). */
                p->ctrl = v;
            } else {
                /* Shift codes 1, 2 and 3 add $18, $10 and $08. */
                static const uint8_t shift[4] = {0x00u, 0x18u, 0x10u, 0x08u};
                p->bank[addr - 0xFFFDu] =
                    bank_write(m, addr, (uint32_t)v + shift[p->ctrl & SEGA_SHIFT]);
            }
        } else if (addr >= 0x8000u && (p->ctrl & SEGA_RAM_ON) != 0u && m->cart.ram_size != 0u) {
            uint32_t base = (p->ctrl & SEGA_RAM_BANK) != 0u ? 0x4000u : 0u;
            cogmaster__battery_write(m, (base | (addr & SLOT_MASK)) & (m->cart.ram_size - 1u), v);
        }
        /* A write that hits no register and no enabled cartridge RAM changes
           nothing: the mapper tables name exact registers only
           (SMS-CARTRIDGES section 2.1 and section 2.2). */
        break;
    case COGMASTER__BOARD_CODEMASTERS:
        /* The registers sit at $0000, $4000 and $8000 exactly (section 2.2). */
        if ((addr & SLOT_MASK) == 0u && addr < 0xC000u) {
            uint32_t slot = (uint32_t)addr >> 14;
            if (slot == 1u) {
                p->ctrl = v & CM_RAM_ON;
            }
            p->bank[slot] = bank_write(m, addr, slot == 1u ? v & 0x7Fu : v);
        } else if (addr >= CM_RAM_BASE && addr < 0xC000u && (p->ctrl & CM_RAM_ON) != 0u &&
                   m->cart.ram_size != 0u) {
            cogmaster__battery_write(m, addr & (m->cart.ram_size - 1u), v);
        }
        /* Any other write below $C000 is a write to ROM and changes nothing. */
        break;
    case COGMASTER__BOARD_MEGACART:
        /* The block latch is an I/O write to $E0-$FF, so a memory write below $C000 reaches this
           arm and changes nothing: it can never latch a block (MAME
           src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
        break;
    case COGMASTER__BOARD_MULTICART:
        /* As the Megacart: the latch is an I/O write to $E0-$FF, never a memory write (MAME
           src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
        break;
    case COGMASTER__BOARD_CARDCATCHER:
        /* No register: a write below $8000 is a logged error in MAME, not a latch, and a write to
           $8000-$BFFF is a no-op (MAME src/devices/bus/sega8/ccatch.cpp at pin 1d7a454ed79e,
           BSD-3-Clause). $C000-$FFFF is the console's own work RAM before this arm. */
        break;
    case COGMASTER__BOARD_BASIC_L3:
        /* No register: a write to the ROM window changes nothing, and the board's 32 KiB RAM
           window at $8000-$FFFF is answered in src/bus.c before the mapper (MAME
           sega8_basic_l3_device, src/devices/bus/sega8/rom.cpp at the pinned commit,
           BSD-3-Clause). */
        break;
    case COGMASTER__BOARD_MUSIC_EDITOR:
        /* No register: a write to the ROM window changes nothing, and the 8 KiB RAM window at
           $8000-$9FFF is answered in src/bus.c before the mapper (MAME sega8_music_editor_device,
           src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
        break;
    case COGMASTER__BOARD_TEREBI:
        /* A write to $6000 latches the sample: bit 0 clear latches the Y axis (y - 1 clamped to
           0..191, then + $20), bit 0 set latches the X axis (x - 1 clamped to 4..251). The core's
           aim is 1-based field coordinates while MAME's ports are 0..255 and 0..191, so the same
           subtraction and clamp apply. A $A000 write is a no-op because MAME records its effect as
           unknown, and every other write below $C000 changes nothing (MAME sega8_terebi_device at
           the pinned commit, BSD-3-Clause). */
        if (addr == 0x6000u) {
            if ((v & 1u) != 0u) {
                m->mapper.ctrl = (uint8_t)clamp_int(m->input.x1 - 1, 4, 251);
            } else {
                m->mapper.ctrl = (uint8_t)(clamp_int(m->input.y1 - 1, 0, 191) + 0x20);
            }
        }
        break;
    default:
        cogmaster__mapext_write(m, addr, v);
        break;
    }
}
