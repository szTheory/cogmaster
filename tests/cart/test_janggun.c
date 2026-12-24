/* The Korean Janggun board through the bus: a constructed 512 KiB body of sixty-four 8 KiB banks,
   each carrying its number at its start, probes to board 12 by the scan and loads on the SMS
   profile. Its four registers page slots 2 to 5, power-on shows banks 0 to 5, bit 6 of a bank byte
   is not wired, and bit 7 reads every byte bit-reversed. Run as cogmaster-test-janggun <case>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"

#define BANK 8192u
#define BANKS 64u
#define BODY_SIZE (BANK * BANKS)

static uint8_t *body;

static void *test_alloc(void *user, size_t size)
{
    (void)user;
    return malloc(size);
}

static void test_free(void *user, void *ptr, size_t size)
{
    (void)user;
    (void)size;
    free(ptr);
}

static cogmaster *make_instance(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    return m;
}

/* Bank 0's opening: a NOP that doubles as the bank's number, then four $6000 store sites (so the
   scan names Janggun) and one $A000 write through HL (so it never counts as the Korean family).
   The test drives the registers through the bus, not by running this program. */
static const uint8_t bank0_program[] = {
    0x00,             /* $0000: NOP, bank 0's number */
    0xF3,             /* di */
    0x31, 0xF0, 0xDF, /* ld sp,$DFF0 */
    0x3E, 0x81,       /* ld a,$81 */
    0x32, 0x00, 0x60, /* ld ($6000),a */
    0x3E, 0x82,       /* ld a,$82 */
    0x32, 0x00, 0x60, /* ld ($6000),a */
    0x3E, 0x83,       /* ld a,$83 */
    0x32, 0x00, 0x60, /* ld ($6000),a */
    0x3E, 0x84,       /* ld a,$84 */
    0x32, 0x00, 0x60, /* ld ($6000),a */
    0x3E, 0x0A,       /* ld a,10 */
    0x21, 0x00, 0xA0, /* ld hl,$A000 */
    0x77,             /* ld (hl),a */
    0x18, 0xFE,       /* jr $ */
};

/* Each 8 KiB bank carries its own number at its first byte, so a read names the bank the board
   selected rather than a constant. Bank 0 also carries the store sites the scan needs. */
static void build(void)
{
    body = (uint8_t *)malloc(BODY_SIZE);
    CHECK(body != NULL);
    if (body == NULL) {
        return;
    }
    memset(body, 0x00, BODY_SIZE);
    for (uint32_t b = 0; b < BANKS; b++) {
        body[b * BANK] = (uint8_t)b;
    }
    memcpy(body, bank0_program, sizeof bank0_program);
}

static uint32_t reverse8(uint32_t v)
{
    uint32_t r = 0u;
    for (uint32_t i = 0; i < 8u; i++) {
        r = (r << 1) | (v & 1u);
        v >>= 1;
    }
    return r;
}

static uint32_t rd(cogmaster *m, uint16_t addr)
{
    return cogmaster__bus_read(m, addr);
}

static void wr(cogmaster *m, uint16_t addr, uint8_t v)
{
    cogmaster__bus_write(m, addr, v);
}

/* The probe names board 12, the load runs on the SMS, and every register and the reverse behave as
   MAME's sega8_janggun_device does. */
static void test_load(void)
{
    build();
    if (body == NULL) {
        return;
    }
    cogmaster_cart_info cart;
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE, &cart), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cart.board, COGMASTER_BOARD_JANGGUN);
    CHECK_EQ_U64(cart.board_source, COGMASTER_BOARD_SOURCE_HEURISTIC);

    cogmaster *m = make_instance();
    if (m == NULL) {
        free(body);
        return;
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = body;
    media.image_size = BODY_SIZE;
    media.machine = COGMASTER_MACHINE_SMS2;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);

    /* Power-on banks 0 to 5 in order. */
    CHECK_EQ_U64(rd(m, 0x0000u), 0u);
    CHECK_EQ_U64(rd(m, 0x2000u), 1u);
    CHECK_EQ_U64(rd(m, 0x4000u), 2u);
    CHECK_EQ_U64(rd(m, 0x6000u), 3u);
    CHECK_EQ_U64(rd(m, 0x8000u), 4u);
    CHECK_EQ_U64(rd(m, 0xA000u), 5u);

    /* Each of the four registers pages its own 8 KiB window. */
    wr(m, 0x4000u, 7u);
    CHECK_EQ_U64(rd(m, 0x4000u), 7u);
    wr(m, 0x6000u, 10u);
    CHECK_EQ_U64(rd(m, 0x6000u), 10u);
    wr(m, 0x8000u, 20u);
    CHECK_EQ_U64(rd(m, 0x8000u), 20u);
    wr(m, 0xA000u, 30u);
    CHECK_EQ_U64(rd(m, 0xA000u), 30u);
    /* Slots 0 and 1 are fixed: the four writes never moved them. */
    CHECK_EQ_U64(rd(m, 0x0000u), 0u);
    CHECK_EQ_U64(rd(m, 0x2000u), 1u);

    /* Bit 6 is not wired: $40 added to a bank byte reads the same bank, unreversed. */
    wr(m, 0x6000u, 0x40u | 11u);
    CHECK_EQ_U64(rd(m, 0x6000u), 11u);

    /* Bit 7 selects the reversed read: the same bank, every byte bit-reversed. */
    wr(m, 0x6000u, 0x80u | 5u);
    CHECK_EQ_U64(rd(m, 0x6000u), reverse8(5u));
    CHECK_EQ_U64(rd(m, 0x6000u), 0xA0u);
    /* A bank byte with both bits set: bank 9, reversed. */
    wr(m, 0x6000u, 0xC0u | 9u);
    CHECK_EQ_U64(rd(m, 0x6000u), reverse8(9u));

    /* A write to a slot the board does not register changes nothing. */
    wr(m, 0x4000u, 63u);
    wr(m, 0x1000u, 0x5Au);
    CHECK_EQ_U64(rd(m, 0x4000u), 63u);
    CHECK_EQ_U64(rd(m, 0x1000u), 0x00u);

    /* The mapper's range fault never fires: a bank byte is masked to six bits and reduced onto the
       image, so no value reads past the padding. */
    cogmaster_fault fault;
    memset(&fault, 0, sizeof fault);
    fault.size = (uint32_t)sizeof fault;
    CHECK_EQ_U64(cogmaster_get_fault(m, &fault), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(fault.present, 0u);

    cogmaster_destroy(m);
    free(body);
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"load", test_load},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-janggun <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "cogmaster-test-janggun: unknown case %s\n", argv[1]);
    return 2;
}
