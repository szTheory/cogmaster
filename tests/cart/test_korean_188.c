/* The Korean 188-in-1 board through the bus: a constructed 1 MiB body of 128 8 KiB banks, each
   carrying its number at its start, probes to board 14 by the scan and loads on the SMS profile.
   A write in $2000-$3FFF sets one 8 KiB base register; the displayed bank is the base exclusive-or
   $1F reduced modulo twice the page count, the four windows above $4000 are consecutive banks, and
   $0000-$3FFF stay static. Run as cogmaster-test-korean-188 <case>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"

#define BANK 8192u
#define BANKS 128u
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

/* Bank 0's opening: a NOP that doubles as the bank's number, then three $2000 store sites (so the
   scan names the 188-in-1 board) and a spin. The test drives the base register through the bus,
   not by running this program. */
static const uint8_t bank0_program[] = {
    0x00,             /* $0000: NOP, bank 0's number */
    0xF3,             /* di */
    0x31, 0xF0, 0xDF, /* ld sp,$DFF0 */
    0x3E, 0x05,       /* ld a,5 */
    0x32, 0x00, 0x20, /* ld ($2000),a */
    0x3E, 0x06,       /* ld a,6 */
    0x32, 0x00, 0x20, /* ld ($2000),a */
    0x3E, 0x07,       /* ld a,7 */
    0x32, 0x00, 0x20, /* ld ($2000),a */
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

static uint32_t rd(cogmaster *m, uint16_t addr)
{
    return cogmaster__bus_read(m, addr);
}

static void wr(cogmaster *m, uint16_t addr, uint8_t v)
{
    cogmaster__bus_write(m, addr, v);
}

/* Reads the four windows above $4000 and checks they are the four consecutive banks from base. */
static void check_windows(cogmaster *m, uint32_t base)
{
    uint32_t bank = (base ^ 0x1Fu) % (2u * (BODY_SIZE / 16384u));
    CHECK_EQ_U64(rd(m, 0x4000u), (bank + 0u) % BANKS);
    CHECK_EQ_U64(rd(m, 0x6000u), (bank + 1u) % BANKS);
    CHECK_EQ_U64(rd(m, 0x8000u), (bank + 2u) % BANKS);
    CHECK_EQ_U64(rd(m, 0xA000u), (bank + 3u) % BANKS);
}

/* The probe names board 14, the load runs on the SMS, the base register pages the four windows
   from the shared formula, $0000-$3FFF stay static, and no register reads past the image. */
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
    CHECK_EQ_U64(cart.board, COGMASTER_BOARD_KOREAN_188);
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

    /* Power-on: base 0 shows bank 31 at $4000 with 32, 33 and 34 above it, and $0000-$3FFF stay on
       the static banks 0 and 1. */
    CHECK_EQ_U64(rd(m, 0x0000u), 0u);
    CHECK_EQ_U64(rd(m, 0x2000u), 1u);
    CHECK_EQ_U64(rd(m, 0x4000u), 31u);
    CHECK_EQ_U64(rd(m, 0x6000u), 32u);
    CHECK_EQ_U64(rd(m, 0x8000u), 33u);
    CHECK_EQ_U64(rd(m, 0xA000u), 34u);

    /* Every base value pages the four windows from the shared formula, and the static first 16 KiB
       never move. */
    static const uint8_t bases[] = {0u, 1u, 2u, 7u, 0x1Fu, 0x7Fu, 0x80u, 0xFFu};
    for (size_t i = 0; i < sizeof bases / sizeof bases[0]; i++) {
        wr(m, 0x2000u, bases[i]);
        check_windows(m, bases[i]);
        CHECK_EQ_U64(rd(m, 0x0000u), 0u);
        CHECK_EQ_U64(rd(m, 0x2000u), 1u);
    }

    /* The exclusive-or is visible relationally: base 0 shows bank 31, base $1F shows bank 0. */
    wr(m, 0x2000u, 0u);
    CHECK_EQ_U64(rd(m, 0x4000u), 31u);
    wr(m, 0x2000u, 0x1Fu);
    CHECK_EQ_U64(rd(m, 0x4000u), 0u);

    /* A write outside the $2000-$3FFF write range changes nothing: $4000 is not decoded. */
    wr(m, 0x2000u, 1u);
    CHECK_EQ_U64(rd(m, 0x4000u), 30u);
    wr(m, 0x4000u, 0x55u);
    CHECK_EQ_U64(rd(m, 0x4000u), 30u);

    /* The mask also decodes $A000-$BFFF (MAME's (offset & $6000) == $2000), so a host write there
       moves the base too; the owned fixture exercises only the $2000-$3FFF half so a $A000 store
       never raises the Korean family's scan count. */
    wr(m, 0xA000u, 0x1Fu);
    CHECK_EQ_U64(rd(m, 0x4000u), 0u);

    /* No mapper_range fault: every bank is reduced onto the image. */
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
        fprintf(stderr, "usage: cogmaster-test-korean-188 <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "cogmaster-test-korean-188: unknown case %s\n", argv[1]);
    return 2;
}
