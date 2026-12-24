/* The cartridge boards outside the three arms of mapper.c: one switch arm per
   board, reached from the default arm of each mapper.c switch, so the Sega,
   Codemasters and ROM-only paths never see them. The dispatch is a switch and
   not a table of function pointers because a pointer table built at load time
   in a position-independent library lands in a relocated read-only data
   section, which the symbol check on the built library rejects.

   These boards page 8 KiB banks. The state holds the bank shown in each of the
   six 8 KiB windows of $0000-$BFFF, always below twice the page count, so one
   read serves every board. A bank number that runs past the image wraps onto
   it; past a power-of-two image the high bits are simply not wired, and past
   any other image there is no ROM to wrap onto, so it is a mapper_range
   fault, the rule mapper.c applies to its own banks. The Sega EEPROM board is
   the exception: it pages 16 KiB banks as the Sega board does. */
#include "internal.h"

#define EXT_SLOTS 6u
#define EXT_BANK_BITS 13u
#define EXT_BANK_MASK 0x1FFFu

/* The 8 KiB bank number i reduced onto the image; 0 when there is no image. The probe and the
   catalogue cap a mapper body at 1 MiB, so n is at most 128 and the uint8_t return holds every
   reduced bank. */
static uint8_t ext_bank(const cogmaster *m, uint32_t i)
{
    uint32_t n = 2u * m->cart.pages;
    return (uint8_t)(n != 0u ? i % n : 0u);
}

/* The eight bits of v in reverse order, as a fixed loop. */
static uint8_t ext_reverse(uint8_t v)
{
    uint32_t r = 0u;
    for (uint32_t i = 0; i < 8u; i++) {
        r = (r << 1) | (uint32_t)(v & 1u);
        v = (uint8_t)(v >> 1);
    }
    return (uint8_t)r;
}

/* Records mapper_range when the highest 8 KiB bank a register write selects is
   past the end of an image whose page count is not a power of two. */
static void ext_check(cogmaster *m, uint16_t addr, uint32_t highest)
{
    uint32_t pages = m->cart.pages;
    if (highest >= 2u * pages && (pages & (pages - 1u)) != 0u) {
        cogmaster__bus_fault(m, addr, COGMASTER__DEVICE_MAPPER, COGMASTER__FAULT_MAPPER_RANGE);
    }
}

/* Points the 16 KiB slot s at page val modulo the page count, as two 8 KiB
   banks. */
static void ext_pak_slot(cogmaster *m, uint16_t addr, uint32_t s, uint32_t val)
{
    ext_check(m, addr, 2u * val + 1u);
    m->mapper.bank8[2u * s] = ext_bank(m, 2u * val);
    m->mapper.bank8[2u * s + 1u] = ext_bank(m, 2u * val + 1u);
}

/* The 16 KiB page v reduced onto the image, as the Sega board does; records
   mapper_range past the end of an image whose page count is not a power of two. */
static uint8_t ext_page(cogmaster *m, uint16_t addr, uint32_t v)
{
    ext_check(m, addr, 2u * v + 1u);
    return (uint8_t)(m->cart.pages != 0u ? v % m->cart.pages : 0u);
}

/* The window of the Sega EEPROM board: $8000 while $FFFC bit 3 is set. */
#define EEPROM_WINDOW 0x8000u
#define EEPROM_OPEN 0x08u
#define EEPROM_RESET 0x80u

uint8_t cogmaster__mapext_read(const cogmaster *m, uint16_t addr)
{
    switch (m->cart.board) {
    case COGMASTER__BOARD_KOREAN:
    case COGMASTER__BOARD_KOREAN_NB:
    case COGMASTER__BOARD_HICOM:
    case COGMASTER__BOARD_ZEMINA:
    case COGMASTER__BOARD_NEMESIS:
    case COGMASTER__BOARD_4PAK:
    case COGMASTER__BOARD_KOREAN_188:
        return m->cart.rom[((uint32_t)m->mapper.bank8[addr >> EXT_BANK_BITS] << EXT_BANK_BITS) |
                           (addr & EXT_BANK_MASK)];
    case COGMASTER__BOARD_JANGGUN: {
        /* The bank byte is the raw register value: its low six bits select the 8 KiB bank, and
           bit 7 selects a read with every byte's eight bits reversed (MAME
           src/devices/bus/sega8/rom.cpp, sega8_janggun_device::read_cart, pin 1d7a454ed79e). Bit 6
           is masked away, so it is not wired; SMS Power's note says bit 6 reverses, and ares
           (ares/ms/cartridge/board/janggun.cpp at 9408cb43d494, ISC) implements no reverse at all.
           MAME's write_mapper also decodes $FFFD-$FFFF as three 16 KiB pair registers; this board
           does not model those, and the gap is left out of scope rather than dropped silently. The
           masked bank is reduced onto the image, so no register value reads past the padding. */
        uint32_t raw = m->mapper.bank8[addr >> EXT_BANK_BITS];
        uint32_t bank = ext_bank(m, raw & 0x3Fu);
        uint8_t v = m->cart.rom[(bank << EXT_BANK_BITS) | (addr & EXT_BANK_MASK)];
        return (raw & 0x80u) != 0u ? ext_reverse(v) : v;
    }
    case COGMASTER__BOARD_SEOJIN: {
        /* The game select is the low four bits of raw[0]. The first 1 KiB comes from the
           selected game's 32 KiB block, every other 16 KiB page is the game number shifted
           left once and ORed with the Sega bank register, reduced modulo the page count,
           and every byte read has bit 7 inverted (MAME src/devices/bus/sega8/rom.cpp,
           sega8_seojin_device::read_cart, and device_start's m_readxor = $80, pin
           1d7a454ed79e, BSD-3-Clause). Single source: ares has no Seo Jin board. A real dump
           is byte-inverted on disk, so the scan's $FFF0 family decides only an unregistered
           body whose store sites are stored in ordinary form; the table hash identifies a
           real image first. The game block is reduced onto the image and the page modulo the
           page count, so no register value reads past the padding. */
        uint32_t gamesel = m->mapper.raw[0] & 0x0Fu;
        uint32_t off;
        if (addr < 0x0400u) {
            off = (m->cart.size != 0u ? (gamesel * 0x8000u) % m->cart.size : 0u) + addr;
        } else {
            uint32_t page =
                (m->cart.pages != 0u ? ((gamesel << 1) | m->mapper.bank[addr >> 14]) % m->cart.pages
                                     : 0u);
            off = (page << 14) | (addr & 0x3FFFu);
        }
        return (uint8_t)(m->cart.rom[off] ^ 0x80u);
    }
    case COGMASTER__BOARD_SEGA_EEPROM:
        /* The window shows the chip's last written bits with bit 1 set and
           Data Out in bit 0; the first 1 KiB is always the first 1 KiB of the
           image (MAME rom.cpp, sega8_eeprom_device::read_cart, pin
           1d7a454ed79e). Everything else is 16 KiB paging. */
        if (addr == EEPROM_WINDOW && (m->mapper.ctrl & EEPROM_OPEN) != 0u) {
            return cogmaster__eeprom_read(&m->eeprom);
        }
        if (addr < 0x0400u) {
            return m->cart.rom[addr];
        }
        return m->cart.rom[((uint32_t)m->mapper.bank[addr >> 14] << 14) | (addr & 0x3FFFu)];
    default:
        return 0xFFu;
    }
}

void cogmaster__mapext_write(cogmaster *m, uint16_t addr, uint8_t v)
{
    struct cogmaster__mapper *p = &m->mapper;
    switch (m->cart.board) {
    case COGMASTER__BOARD_KOREAN:
        /* The one register is a write to exactly $A000: it picks the 16 KiB
           bank of $8000-$BFFF, value modulo the page count (MAME
           src/devices/bus/sega8/rom.cpp, sega8_korean_device, pin
           1d7a454ed79e). Every other write below $C000 is a write to ROM and changes
           nothing. */
        if (addr == 0xA000u) {
            ext_check(m, addr, 2u * (uint32_t)v + 1u);
            p->bank8[4] = ext_bank(m, 2u * (uint32_t)v);
            p->bank8[5] = ext_bank(m, 2u * (uint32_t)v + 1u);
        }
        break;
    case COGMASTER__BOARD_HICOM:
        /* A write to $FFFF picks the 32 KiB bank of $0000-$7FFF; $8000-$BFFF
           keep showing the first 16 KiB (MAME rom.cpp, sega8_hicom_device,
           same pin). MAME's index can run past an odd page count; here every
           bank is reduced onto the image. */
        if (addr == 0xFFFFu) {
            ext_check(m, addr, 4u * (uint32_t)v + 3u);
            for (uint32_t i = 0; i < 4u; i++) {
                p->bank8[i] = ext_bank(m, 4u * (uint32_t)v + i);
            }
        }
        break;
    case COGMASTER__BOARD_ZEMINA:
    case COGMASTER__BOARD_NEMESIS:
        /* Writes to exactly $0000-$0003 pick the 8 KiB banks of $8000, $A000,
           $4000 and $6000, value modulo twice the page count; $0000-$3FFF
           otherwise stay fixed. Nemesis is the same board (MAME rom.cpp,
           sega8_zemina_device::write_cart, same pin). Every other write below
           $C000 is a write to ROM and changes nothing. */
        if (addr < 4u) {
            static const uint8_t window[4] = {4u, 5u, 2u, 3u};
            ext_check(m, addr, v);
            p->bank8[window[addr]] = ext_bank(m, v);
        }
        break;
    case COGMASTER__BOARD_4PAK:
        /* Three registers hold 16 KiB page numbers, each modulo the page
           count: $3FFE for $0000-$3FFF, $7FFF for $4000-$7FFF and $BFFF for
           $8000-$BFFF, where the high bits of the $3FFE value are added to
           the $BFFF value (MAME rom.cpp, sega8_4pak_device::write_cart, same
           pin). raw[0] and raw[1] keep the $3FFE and $BFFF values.
           $FFFD-$FFFF have two readings. MAME: the 4 PAK class overrides
           only read_cart and write_cart, so the Sega registers it inherits
           (sega8_rom_device::write_mapper) still set slots 0, 1 and 2 to the
           value modulo the page count, and $FFFC drives only cartridge RAM,
           which this board lacks. The other reading: the board decodes only
           the three addresses above and the Sega registers do nothing. The
           first is implemented; it is what the one reference that runs the
           image does. */
        if (addr == 0x3FFEu) {
            p->raw[0] = v;
            ext_pak_slot(m, addr, 0u, v);
            ext_pak_slot(m, addr, 2u, (uint32_t)(p->raw[0] & 0x30u) + p->raw[1]);
        } else if (addr == 0x7FFFu) {
            ext_pak_slot(m, addr, 1u, v);
        } else if (addr == 0xBFFFu) {
            p->raw[1] = v;
            ext_pak_slot(m, addr, 2u, (uint32_t)(p->raw[0] & 0x30u) + p->raw[1]);
        } else if (addr >= 0xFFFDu) {
            ext_pak_slot(m, addr, (uint32_t)addr - 0xFFFDu, v);
        }
        break;
    case COGMASTER__BOARD_JANGGUN:
        /* Four registers, each a store to exactly one address: $4000 selects the 8 KiB bank of
           $4000-$5FFF, $6000 that of $6000-$7FFF, $8000 that of $8000-$9FFF and $A000 that of
           $A000-$BFFF (MAME src/devices/bus/sega8/rom.cpp, sega8_janggun_device::write_cart, pin
           1d7a454ed79e; ares ares/ms/cartridge/board/janggun.cpp at 9408cb43d494 corroborates the
           same four writes). Each register keeps the raw byte, so bit 7 survives for the reversed
           read. $0000-$3FFF stay on banks 0 and 1. Any other write below $C000 is a write to ROM
           and changes nothing. */
        if (addr == 0x4000u) {
            p->bank8[2] = v;
        } else if (addr == 0x6000u) {
            p->bank8[3] = v;
        } else if (addr == 0x8000u) {
            p->bank8[4] = v;
        } else if (addr == 0xA000u) {
            p->bank8[5] = v;
        }
        break;
    case COGMASTER__BOARD_SEOJIN:
        /* $FFF0 is the game select and $FFFD, $FFFE and $FFFF page the 16 KiB bank of
           $0000-$3FFF, $4000-$7FFF and $8000-$BFFF (MAME src/devices/bus/sega8/rom.cpp,
           sega8_seojin_device::write_ram for $FFF0 and write_mapper for the three banks,
           pin 1d7a454ed79e). The game select keeps the whole byte and the read masks it to
           four bits, so the register the read uses is the one this arm stores. Each bank is
           reduced modulo the page count. Any other write below $C000 is a write to ROM and
           changes nothing. */
        if (addr == 0xFFF0u) {
            p->raw[0] = v;
        } else if (addr >= 0xFFFDu) {
            p->bank[addr - 0xFFFDu] = ext_page(m, addr, v);
        }
        break;
    case COGMASTER__BOARD_KOREAN_188:
        /* A write whose (addr & $6000) == $2000 sets the single 8 KiB base register. The mask also
           decodes $A000-$BFFF, but the read-only scan family and the owned fixture exercise only
           the $2000-$3FFF half, because a $A000 store would raise the Korean family's scan count
           and muddy the board guess. The displayed bank is the base exclusive-or $1F reduced modulo
           twice the page count, and $4000-$BFFF show four consecutive banks from it, so $0000-$3FFF
           stay static (MAME src/devices/bus/sega8/rom.cpp, sega8_korean_188_device::write_cart and
           read_cart, pin 1d7a454ed79e; ares ares/ms/cartridge/board/k188in1.cpp at 9408cb43d494,
           ISC). MAME computes the exclusive-or at read time and ares pre-exclusive-ors at write
           time, so every written value agrees and only the untouched power-on differs: ares powers
           up at bank 0, MAME and this board at bank 31 on a 1 MiB image. The menu entries 6 and 13
           fail in both siblings and the cause is undiagnosed in both; it is recorded here and never
           as a property of the board. Every bank is reduced onto the image, so no register value
           reads past the padding. */
        if ((addr & 0x6000u) == 0x2000u) {
            p->raw[0] = v;
            uint32_t bank = ext_bank(m, (uint32_t)v ^ 0x1Fu);
            for (uint32_t i = 0; i < 4u; i++) {
                p->bank8[2u + i] = ext_bank(m, bank + i);
            }
        }
        break;
    case COGMASTER__BOARD_SEGA_EEPROM:
        /* $FFFC bit 3 opens the window and bit 7 resets the chip, dropping
           chip select; $FFFD-$FFFF page 16 KiB banks, value modulo the page
           count (MAME rom.cpp, sega8_eeprom_device::write_mapper, pin
           1d7a454ed79e). A write to the open window drives data in, clock and
           chip select from bits 0, 1 and 2 (write_cart). The cartridge RAM
           holds the chip's image: a completed command that changed a byte
           moves the battery generation once. Any other write below $C000 is a
           write to ROM and changes nothing. */
        if (addr == 0xFFFCu) {
            p->ctrl = (uint8_t)(v & (EEPROM_OPEN | EEPROM_RESET));
            if ((v & EEPROM_RESET) != 0u) {
                cogmaster__eeprom_reset(&m->eeprom);
            }
        } else if (addr >= 0xFFFDu) {
            p->bank[addr - 0xFFFDu] = ext_page(m, addr, v);
        } else if (addr == EEPROM_WINDOW && (p->ctrl & EEPROM_OPEN) != 0u &&
                   m->cart.ram_size != 0u) {
            if (cogmaster__eeprom_write(&m->eeprom, m->cart.ram, v) != 0u &&
                cogmaster__battery_length(m) != 0u) {
                m->cart.generation++;
            }
        }
        break;
    default:
        /* The no-bank Korean board has no register (MAME rom.cpp,
           sega8_korean_nb_device, same pin). Writes to ROM change nothing.
           $FFFC-$FFFF are work RAM only. */
        break;
    }
}

void cogmaster__mapext_reset(cogmaster *m)
{
    struct cogmaster__mapper *p = &m->mapper;
    switch (m->cart.board) {
    case COGMASTER__BOARD_KOREAN:
    case COGMASTER__BOARD_KOREAN_NB:
        /* Banks 0 to 5 in order: the image from $0000, 16 KiB bank 2 at $8000
           (sega8_korean_device and sega8_korean_nb_device, MAME rom.cpp). A
           32 KiB image mirrors its first page there. */
        for (uint32_t i = 0; i < EXT_SLOTS; i++) {
            p->bank8[i] = ext_bank(m, i);
        }
        break;
    case COGMASTER__BOARD_HICOM:
        /* 32 KiB bank 0 at $0000, the first 16 KiB again at $8000. */
        for (uint32_t i = 0; i < EXT_SLOTS; i++) {
            p->bank8[i] = ext_bank(m, i < 4u ? i : i - 4u);
        }
        break;
    case COGMASTER__BOARD_ZEMINA:
    case COGMASTER__BOARD_NEMESIS:
        /* Banks 0 to 5 in order (sega8_zemina_device::late_bank_setup, MAME
           rom.cpp). Nemesis starts with the last 8 KiB bank at $0000
           (sega8_nemesis_device::late_bank_setup). */
        for (uint32_t i = 0; i < EXT_SLOTS; i++) {
            p->bank8[i] = ext_bank(m, i);
        }
        if (m->cart.board == COGMASTER__BOARD_NEMESIS) {
            p->bank8[0] = ext_bank(m, 2u * m->cart.pages - 1u);
        }
        break;
    case COGMASTER__BOARD_4PAK:
        /* All three registers power up at 0 (sega8_4pak_device::device_reset,
           MAME rom.cpp), so each 16 KiB slot shows page 0: banks 0 and 1. */
        for (uint32_t i = 0; i < EXT_SLOTS; i++) {
            p->bank8[i] = ext_bank(m, i & 1u);
        }
        break;
    case COGMASTER__BOARD_JANGGUN:
        /* Banks 0 to 5 in order (sega8_janggun_device::late_bank_setup, MAME rom.cpp, pin
           1d7a454ed79e). */
        for (uint32_t i = 0; i < EXT_SLOTS; i++) {
            p->bank8[i] = (uint8_t)i;
        }
        break;
    case COGMASTER__BOARD_SEOJIN:
        /* Game select 0 and the three 16 KiB banks 0, 1 and 2 (sega8_seojin_device::
           device_reset sets m_gamesel to 0 and calls late_bank_setup, MAME rom.cpp, pin
           1d7a454ed79e). */
        p->raw[0] = 0u;
        for (uint32_t i = 0; i < 3u; i++) {
            p->bank[i] = (uint8_t)(m->cart.pages != 0u ? i % m->cart.pages : 0u);
        }
        break;
    case COGMASTER__BOARD_KOREAN_188:
        /* Base 0, the static first 16 KiB on banks 0 and 1, and the four windows from the same
           formula (sega8_korean_188_device::device_reset sets m_rom_bank_base to 0, MAME rom.cpp,
           pin 1d7a454ed79e). Base 0 shows bank $1F, so an untouched 1 MiB power-on reads bank 31 at
           $4000 and 32, 33 and 34 above it. */
        p->raw[0] = 0u;
        p->bank8[0] = 0u;
        p->bank8[1] = 1u;
        {
            uint32_t bank = ext_bank(m, 0u ^ 0x1Fu);
            for (uint32_t i = 0; i < 4u; i++) {
                p->bank8[2u + i] = ext_bank(m, bank + i);
            }
        }
        break;
    case COGMASTER__BOARD_SEGA_EEPROM:
        /* Banks 0, 1 and 2 as the Sega board powers up, and a chip with writes
           disabled and no command under way (MAME rom.cpp,
           sega8_eeprom_device::device_reset and late_bank_setup). */
        for (uint32_t i = 0; i < 3u; i++) {
            p->bank[i] = (uint8_t)(m->cart.pages != 0u ? i % m->cart.pages : 0u);
        }
        cogmaster__eeprom_reset(&m->eeprom);
        break;
    default:
        break;
    }
}
