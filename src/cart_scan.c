/* The board scan: counts absolute store sites in the first 32 KiB of a
   cartridge body, grouped by the register family the target address belongs
   to and, separately, by the two Dahjee RAM-window spans. The sweep decodes
   instruction lengths so an operand byte that happens to be an opcode is not
   a store. The family count is LD (nn),A ($32); the Dahjee spans also count
   LD (nn),HL ($22) and the ED-prefixed LD (nn),rr stores ($43, $53, $63,
   $73). Locals only, no allocation, at most 32,768 steps
   (SMS-CARTRIDGES section 1.4; SMS-CARTRIDGES-AND-PERIPHERALS section 2.2). */
#include "internal.h"

/* The opcode scan covers the first 32 KiB (section 1.4). */
#define SCAN_SPAN 32768u

/* The absolute store instructions the Dahjee span counters read: LD (nn),A,
   LD (nn),HL, and after ED, LD (nn),rr ($43 BC, $53 DE, $63 HL, $73 SP)
   (Zilog Z80 CPU User Manual, instruction set tables). */
static int store_target(const uint8_t *b, size_t i, size_t end, uint32_t *target)
{
    if (b[i] == 0x32u && i + 3u <= end) {
        *target = (uint32_t)b[i + 1u] | (uint32_t)b[i + 2u] << 8;
        return 1;
    }
    if (b[i] == 0x22u && i + 3u <= end) {
        *target = (uint32_t)b[i + 1u] | (uint32_t)b[i + 2u] << 8;
        return 1;
    }
    if (b[i] == 0xEDu && i + 4u <= end && (b[i + 1u] & 0xCFu) == 0x43u) {
        *target = (uint32_t)b[i + 2u] | (uint32_t)b[i + 3u] << 8;
        return 1;
    }
    return 0;
}

/* Bytes in an unprefixed Z80 instruction by opcode: immediate loads and ALU
   operations take 2, 16-bit loads, absolute jumps, calls and loads take 3;
   0 marks the four prefixes, decoded in the sweep (Zilog Z80 CPU User Manual,
   instruction set tables). */
static const uint8_t op_len[256] = {
    1, 3, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1, 2, 3, 1, 1, 1, 1, 2, 1, 2, 1, 1, 1, 1, 1, 2, 1,
    2, 3, 3, 1, 1, 1, 2, 1, 2, 1, 3, 1, 1, 1, 2, 1, 2, 3, 3, 1, 1, 1, 2, 1, 2, 1, 3, 1, 1, 1, 2, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 3, 3, 3, 1, 2, 1, 1, 1, 3, 0, 3, 3, 2, 1, 1, 1, 3, 2, 3, 1, 2, 1, 1, 1, 3, 2, 3, 0, 2, 1,
    1, 1, 3, 1, 3, 1, 2, 1, 1, 1, 3, 1, 3, 0, 2, 1, 1, 1, 3, 1, 3, 1, 2, 1, 1, 1, 3, 1, 3, 0, 2, 1,
};

/* After DD or FD the opcodes that name (HL) take a displacement byte, so they
   grow by one: INC and DEC (HL), LD (HL),n, LD r,(HL), LD (HL),r (not HALT)
   and the eight ALU operations on (HL). */
static int uses_hl_memory(uint8_t op)
{
    if (op == 0x34u || op == 0x35u || op == 0x36u) {
        return 1;
    }
    if (op >= 0x40u && op <= 0x7Fu) {
        return op != 0x76u && ((op & 7u) == 6u || (op & 0xF8u) == 0x70u);
    }
    return op >= 0x80u && op <= 0xBFu && (op & 7u) == 6u;
}

/* The register family a store target belongs to, or -1 for none. Sega: the
   mapper registers $FFFC-$FFFF. Korean: $A000. Zemina and Nemesis: $0001-$0003
   ($0000 is also the Codemasters register, so it counts for neither). 4 PAK:
   $3FFE, $7FFF, $BFFF. Janggun: $6000 ($4000 and $8000 are Codemasters
   registers, $A000 is Korean's). Seo Jin: $FFF0, the game select, which no
   other board decodes. 188-in-1: any store in $2000-$3FFF, the board's write
   range (the 4 PAK check runs first, so $3FFE stays 4 PAK). That Seo Jin family
   only decides an unregistered body whose store sites are stored in ordinary
   form: a real Seo Jin dump is byte-inverted on disk (MAME's m_readxor is $80),
   so its LD ($FFF0),A bytes do not appear as $32 $F0 $FF and the table hash
   identifies the image first.
   MAME src/devices/bus/sega8/rom.cpp at the pinned commit, SMS-CARTRIDGES
   section 1.4. */
static int family_of(uint32_t t)
{
    if (t >= 0xFFFCu) {
        return COGMASTER__SCAN_SEGA;
    }
    if (t == 0xA000u) {
        return COGMASTER__SCAN_KOREAN;
    }
    if (t >= 0x0001u && t <= 0x0003u) {
        return COGMASTER__SCAN_ZEMINA;
    }
    if (t == 0x3FFEu || t == 0x7FFFu || t == 0xBFFFu) {
        return COGMASTER__SCAN_4PAK;
    }
    if (t == 0x6000u) {
        return COGMASTER__SCAN_JANGGUN;
    }
    if (t == 0xFFF0u) {
        return COGMASTER__SCAN_SEOJIN;
    }
    return t >= 0x2000u && t <= 0x3FFFu ? COGMASTER__SCAN_188 : -1;
}

/* The length of the instruction at b[i], with at least one more byte ahead
   when it has a prefix (the sweep guards i + 1 < end). A prefix followed by
   another prefix counts as one byte: the first changes nothing. */
static uint32_t length_at(const uint8_t *b, size_t i, size_t end)
{
    uint8_t op = b[i];
    uint32_t len = op_len[op];
    if (len != 0u) {
        return len;
    }
    if (i + 1u >= end) {
        return 1u;
    }
    uint8_t next = b[i + 1u];
    if (op == 0xCBu) {
        return 2u;
    }
    if (op == 0xEDu) {
        /* LD (nn),rr and LD rr,(nn) are four bytes; the rest two. */
        return (next & 0xC7u) == 0x43u ? 4u : 2u;
    }
    /* DD and FD. */
    if (op_len[next] == 0u) {
        return next == 0xCBu ? 4u : 1u;
    }
    return 1u + op_len[next] + (uses_hl_memory(next) ? 1u : 0u);
}

void cogmaster__cart_scan(const uint8_t *b, size_t body, struct cogmaster__scan *out)
{
    size_t end = body < SCAN_SPAN ? body : SCAN_SPAN;
    size_t i = 0u;
    for (uint32_t k = 0; k < COGMASTER__SCAN_FAMILIES; k++) {
        out->count[k] = 0u;
    }
    out->dahjee_a = 0u;
    out->dahjee_b = 0u;
    while (i < end) {
        uint32_t target;
        if (store_target(b, i, end, &target)) {
            /* Only LD (nn),A names a mapper family; the Dahjee spans take every
               absolute store above. */
            if (b[i] == 0x32u) {
                int f = family_of(target);
                if (f >= 0) {
                    out->count[f]++;
                }
            }
            /* The Dahjee A and B probes count the stores that reach their own spans
               (SMS-CARTRIDGES-AND-PERIPHERALS section 2.2). */
            if (target >= 0x2000u && target <= 0x3FFFu) {
                out->dahjee_a++;
            } else if (target >= 0xD000u && target <= 0xF000u) {
                out->dahjee_b++;
            }
        }
        i += length_at(b, i, end);
    }
}
