/* The Korean Seo Jin board through the bus: a constructed 512 KiB body of sixteen 32 KiB games,
   each carrying its number at $0380 of its first 1 KiB, probes to board 13 by the scan and loads
   on the SMS profile. Its $FFF0 game select folds into the bank number, the first 1 KiB comes
   from the selected game, the three bank registers page 16 KiB banks, and every read has bit 7
   inverted. The board answers only while its cartridge is on the bus, except on a Game Gear,
   and a state of the revision before this one still loads through the older call. Run as
   cogmaster-test-seojin <case>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "state.h"
#include "../check.h"

#define GAME 32768u
#define GAMES 16u
#define BODY_SIZE (GAME * GAMES)
#define STAMP 0x0380u
#define BIOS_PAGE 16384u
#define BIOS_PAGES 8u
/* $3E, each bit active low: the cartridge off with the BIOS and work RAM on, and the cartridge
   on with the BIOS off. */
#define PORT_MEMORY 0x3Eu
#define CART_OFF 0xE3u
#define CART_ON 0xABu

static uint8_t *body;
static uint8_t bios[BIOS_PAGE * BIOS_PAGES];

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

/* Three ordinary $FFF0 store sites at $0100 are the scan's bait. Every game's first 1 KiB carries
   its number and complement at $0380, and fixed bytes mark the 16 KiB pages the bank registers
   select, so a read names the page the board chose rather than a constant. */
static void build(void)
{
    body = (uint8_t *)malloc(BODY_SIZE);
    CHECK(body != NULL);
    if (body == NULL) {
        return;
    }
    memset(body, 0x00, BODY_SIZE);
    for (uint32_t i = 0; i < 3u; i++) {
        uint8_t *p = body + 0x0100u + 5u * i;
        p[0] = 0x3Eu; /* ld a,1 */
        p[1] = 0x01u;
        p[2] = 0x32u; /* ld ($FFF0),a */
        p[3] = 0xF0u;
        p[4] = 0xFFu;
    }
    for (uint32_t g = 0; g < GAMES; g++) {
        body[g * GAME + STAMP] = (uint8_t)g;
        body[g * GAME + STAMP + 1u] = (uint8_t)(0xFFu - g);
    }
    /* The page markers the bank fold reads: page P offset 0 holds P, and the two page-1 and
       page-0 markers at offset $400 that the $FFFD writes read. */
    body[0x0000u] = 0u;  /* page 0 offset 0 is the fill, kept 0 */
    body[0x0400u] = 0u;  /* page 0 offset $400 */
    body[0x4000u] = 1u;  /* page 1 offset 0 */
    body[0x4400u] = 1u;  /* page 1 offset $400 */
    body[0x8000u] = 1u;  /* page 2 offset 0, also game 1's first byte */
    body[0xC000u] = 3u;  /* page 3 offset 0 */
    body[0x10000u] = 2u; /* page 4 offset 0, also game 2's first byte */
    body[0x14000u] = 5u; /* page 5 offset 0 */
}

/* The built body loaded on machine, with a BIOS when bios_image is not NULL. */
static cogmaster *load_body(uint32_t machine, const uint8_t *bios_image, size_t bios_size)
{
    cogmaster *m = make_instance();
    if (m == NULL) {
        return NULL;
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = body;
    media.image_size = BODY_SIZE;
    media.machine = machine;
    media.bios = bios_image;
    media.bios_size = bios_size;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

static uint32_t rd(cogmaster *m, uint16_t addr)
{
    return cogmaster__bus_read(m, addr);
}

static void wr(cogmaster *m, uint16_t addr, uint8_t v)
{
    cogmaster__bus_write(m, addr, v);
}

/* The probe names board 13, the load runs on the SMS, the $FFF0 game select masks to four bits
   and folds into the bank number, the three bank registers page their slots, and every read has
   bit 7 inverted. */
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
    CHECK_EQ_U64(cart.board, COGMASTER_BOARD_SEOJIN);
    CHECK_EQ_U64(cart.board_source, COGMASTER_BOARD_SOURCE_HEURISTIC);

    cogmaster *m = load_body(COGMASTER_MACHINE_SMS2, NULL, 0u);
    if (m == NULL) {
        free(body);
        return;
    }

    /* Power-on selects game 0, so the first-1 KiB stamp 0 reads with bit 7 set: $80. */
    CHECK_EQ_U64(rd(m, STAMP), 0x80u);

    /* The $FFF0 game select changes the first 1 KiB. Game 1's stamp 1 reads $81 and game 2's
       stamp 2 reads $82, so two games read different first-1 KiB bytes. */
    wr(m, 0xFFF0u, 1u);
    CHECK_EQ_U64(rd(m, STAMP), 0x81u);
    wr(m, 0xFFF0u, 2u);
    CHECK_EQ_U64(rd(m, STAMP), 0x82u);
    /* Only four bits are the game select: $1F is game 15, and $F0 is game 0. */
    wr(m, 0xFFF0u, 0x1Fu);
    CHECK_EQ_U64(rd(m, STAMP), (uint32_t)(15u ^ 0x80u));
    wr(m, 0xFFF0u, 0xF0u);
    CHECK_EQ_U64(rd(m, STAMP), 0x80u);
    /* The work-RAM byte is still stored, so the register reads back at $DFF0. */
    CHECK_EQ_U64(rd(m, 0xDFF0u), 0xF0u);

    /* The bank fold: game 1 with $FFFE = 0 selects page 2 (game 1's first 16 KiB page), whose
       first byte is 1; $FFFE = 1 selects page 3, whose first byte is 3. */
    wr(m, 0xFFF0u, 1u);
    wr(m, 0xFFFEu, 0u);
    CHECK_EQ_U64(rd(m, 0x4000u), (uint32_t)(1u ^ 0x80u));
    wr(m, 0xFFFEu, 1u);
    CHECK_EQ_U64(rd(m, 0x4000u), (uint32_t)(3u ^ 0x80u));
    CHECK_EQ_U64(rd(m, 0xDFFEu), 1u);

    /* Game 2 with $FFFF = 0 selects page 4 (game 2's first 16 KiB page), whose first byte is 2;
       $FFFF = 1 selects page 5, whose first byte is 5. */
    wr(m, 0xFFF0u, 2u);
    wr(m, 0xFFFFu, 0u);
    CHECK_EQ_U64(rd(m, 0x8000u), (uint32_t)(2u ^ 0x80u));
    wr(m, 0xFFFFu, 1u);
    CHECK_EQ_U64(rd(m, 0x8000u), (uint32_t)(5u ^ 0x80u));
    CHECK_EQ_U64(rd(m, 0xDFFFu), 1u);

    /* $FFFD pages slot 0's $4000-$3FFF region: game 0 with $FFFD = 0 selects page 0, whose $0400
       holds 0; $FFFD = 1 selects page 1, whose $4400 holds 1. */
    wr(m, 0xFFF0u, 0u);
    wr(m, 0xFFFDu, 0u);
    CHECK_EQ_U64(rd(m, 0x0400u), 0x80u);
    wr(m, 0xFFFDu, 1u);
    CHECK_EQ_U64(rd(m, 0x0400u), (uint32_t)(1u ^ 0x80u));
    CHECK_EQ_U64(rd(m, 0xDFFDu), 1u);

    /* The mapper's range fault never fires: every page is reduced onto the image. */
    cogmaster_fault fault;
    memset(&fault, 0, sizeof fault);
    fault.size = (uint32_t)sizeof fault;
    CHECK_EQ_U64(cogmaster_get_fault(m, &fault), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(fault.present, 0u);

    cogmaster_destroy(m);
    free(body);
}

/* Writes to the three bank registers and then the game select, each a value that changes what
   the cartridge reads there, and the reads that show they latched. */
static void latches(cogmaster *m)
{
    wr(m, 0xFFFDu, 1u);
    CHECK_EQ_U64(rd(m, 0x0400u), (uint32_t)(1u ^ 0x80u));
    wr(m, 0xFFFEu, 4u);
    CHECK_EQ_U64(rd(m, 0x4000u), (uint32_t)(2u ^ 0x80u));
    wr(m, 0xFFFFu, 3u);
    CHECK_EQ_U64(rd(m, 0x8000u), (uint32_t)(3u ^ 0x80u));
    wr(m, 0xFFF0u, 2u);
    CHECK_EQ_U64(rd(m, STAMP), 0x82u);
}

/* With the cartridge off, $FFF0 is work RAM and $FFFD-$FFFF page a full-size BIOS, so nothing
   latches on the board; with it on, or on a Game Gear whatever $3E says, the board latches. */
static void test_disabled(void)
{
    build();
    if (body == NULL) {
        return;
    }
    /* Each BIOS page names itself at its first byte and at $0400, the first byte slot 0 pages. */
    for (uint32_t p = 0; p < BIOS_PAGES; p++) {
        bios[p * BIOS_PAGE] = (uint8_t)(0xB0u + p);
        bios[p * BIOS_PAGE + 0x0400u] = (uint8_t)(0xB0u + p);
    }
    cogmaster *m = load_body(COGMASTER_MACHINE_SMS2, bios, sizeof bios);
    if (m != NULL) {
        cogmaster__bus_out(m, PORT_MEMORY, CART_OFF);
        wr(m, 0xFFF0u, 2u);
        CHECK_EQ_U64(rd(m, 0xDFF0u), 2u);
        wr(m, 0xFFFDu, 1u);
        CHECK_EQ_U64(rd(m, 0x0400u), 0xB1u);
        wr(m, 0xFFFEu, 4u);
        CHECK_EQ_U64(rd(m, 0x4000u), 0xB4u);
        wr(m, 0xFFFFu, 3u);
        CHECK_EQ_U64(rd(m, 0x8000u), 0xB3u);

        /* Back on the cartridge: game 0 and its power-on pages 0, 1 and 2. */
        cogmaster__bus_out(m, PORT_MEMORY, CART_ON);
        CHECK_EQ_U64(rd(m, STAMP), 0x80u);
        CHECK_EQ_U64(rd(m, 0x0400u), 0x80u);
        CHECK_EQ_U64(rd(m, 0x4000u), (uint32_t)(1u ^ 0x80u));
        CHECK_EQ_U64(rd(m, 0x8000u), (uint32_t)(1u ^ 0x80u));
        latches(m);
        cogmaster_destroy(m);
    }
    /* The Game Gear's map is fixed by address, so the same $3E leaves its cartridge answering. */
    m = load_body(COGMASTER_MACHINE_GG, NULL, 0u);
    if (m != NULL) {
        cogmaster__bus_out(m, PORT_MEMORY, CART_OFF);
        CHECK_EQ_U64(rd(m, STAMP), 0x80u);
        latches(m);
        cogmaster_destroy(m);
    }
    free(body);
}

/* A state of the revision before this one: the strict load refuses it and changes nothing, the
   check names its revision and the older load takes it, game select and all. */
static void test_older_state(void)
{
    build();
    if (body == NULL) {
        return;
    }
    cogmaster *m = load_body(COGMASTER_MACHINE_SMS2, NULL, 0u);
    if (m == NULL) {
        free(body);
        return;
    }
    size_t size = cogmaster_state_size(m);
    uint8_t *old = (uint8_t *)malloc(size);
    uint8_t *before = (uint8_t *)malloc(size);
    uint8_t *after = (uint8_t *)malloc(size);
    CHECK(size > 64u && old != NULL && before != NULL && after != NULL);
    if (size > 64u && old != NULL && before != NULL && after != NULL) {
        wr(m, 0xFFF0u, 2u);
        CHECK_EQ_U64(cogmaster_state_save(m, old, size), COGMASTER_STATUS_OK);
        /* The header's behaviour revision is four bytes, little-endian, at offset 16. */
        old[16] = 34u;
        old[17] = old[18] = old[19] = 0u;
        cogmaster__state_seal(old, size);
        wr(m, 0xFFF0u, 1u);
        CHECK_EQ_U64(cogmaster_state_save(m, before, size), COGMASTER_STATUS_OK);

        CHECK_EQ_U64(cogmaster_state_load(m, old, size), COGMASTER_STATUS_ERR_STATE_VERSION);
        CHECK_EQ_U64(cogmaster_state_save(m, after, size), COGMASTER_STATUS_OK);
        CHECK(memcmp(before, after, size) == 0);
        CHECK_EQ_U64(rd(m, STAMP), 0x81u);

        uint32_t behaviour = 0u;
        CHECK_EQ_U64(cogmaster_state_check(m, old, size, &behaviour), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(behaviour, 34u);
        CHECK_EQ_U64(cogmaster_state_load_older(m, old, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(rd(m, STAMP), 0x82u);
    }
    free(after);
    free(before);
    free(old);
    cogmaster_destroy(m);
    free(body);
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"load", test_load},
    {"disabled", test_disabled},
    {"older_state", test_older_state},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-seojin <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "cogmaster-test-seojin: unknown case %s\n", argv[1]);
    return 2;
}
