/* API v24: the public Janggun and Seo Jin board constants and their run through the bus. This
   pins API 24, behaviour revision 32, ABI 1 and state format 20, and proves board 12 from a
   constructed 512 KiB body: sixty-four 8 KiB banks each carrying its number at its start. The
   probe names board 12 by the scan (three or more $6000 store sites, no header), the load runs on
   the SMS profile, the six power-on banks are 0 to 5, a $6000 write pages slot 3, a $A000 write
   pages slot 5, and a bank byte with bit 7 set reads every byte bit-reversed. It then proves board
   13 from sixteen 32 KiB games: the scan names Seo Jin by three ordinary $FFF0 sites, the first
   1 KiB carries each game's number, and an inverted bootstrap selects game 1 through $FFF0 so the
   first-1 KiB stamp changes and reads with bit 7 inverted. Every value here is the public
   surface, never src/. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

#define BANK 8192u
#define BANKS 64u
#define BODY_SIZE (BANK * BANKS)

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

static cogmaster_status load_machine(cogmaster *m, const void *image, size_t n, uint32_t machine)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = machine;
    media.image = image;
    media.image_size = n;
    return cogmaster_load(m, &media);
}

/* Bank 0's opening: a NOP that doubles as the bank's number, then a program that writes four
   $6000 store sites (so the scan names Janggun) and pages slot 5 through HL (so the writes never
   count as the Korean family's $A000). The last $6000 write sets bank 5 with bit 7, and the last
   $A000 write selects bank 10; the program then spins. */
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
    0x3E, 0x85,       /* ld a,$85: bank 5 with bit 7 */
    0x32, 0x00, 0x60, /* ld ($6000),a */
    0x3E, 0x0A,       /* ld a,10 */
    0x21, 0x00, 0xA0, /* ld hl,$A000 */
    0x77,             /* ld (hl),a: bank 10, slot 5 */
    0x18, 0xFE,       /* jr $ */
};

static void build(uint8_t *body)
{
    memset(body, 0x00, BODY_SIZE);
    for (uint32_t b = 0; b < BANKS; b++) {
        body[b * BANK] = (uint8_t)b;
    }
    memcpy(body, bank0_program, sizeof bank0_program);
}

/* The eight bits of v in reverse order, as the board's reversed read does it. */
static uint32_t reverse8(uint32_t v)
{
    uint32_t r = 0u;
    for (uint32_t i = 0; i < 8u; i++) {
        r = (r << 1) | (v & 1u);
        v >>= 1;
    }
    return r;
}

/* The Seo Jin body: sixteen 32 KiB games. Game 0's first 1 KiB holds a bit-7-inverted
   bootstrap, so the board's inversion runs it; it disables interrupts, selects game 1 through
   $FFF0 and spins. Three ordinary $FFF0 store sites at $0100 are the scan's bait. Every game's
   first 1 KiB carries its game number at $0380. */
#define SEOJIN_GAMES 16u
#define SEOJIN_GAME 32768u

static void build_seojin(uint8_t *body)
{
    static const uint8_t boot[] = {
        0xF3u ^ 0x80u,                               /* di */
        0x3Eu ^ 0x80u, 0x01u ^ 0x80u,                /* ld a,1 */
        0x32u ^ 0x80u, 0xF0u ^ 0x80u, 0xFFu ^ 0x80u, /* ld ($FFF0),a */
        0x18u ^ 0x80u, 0xFEu ^ 0x80u,                /* jr $ */
    };
    memset(body, 0x00, BODY_SIZE);
    memcpy(body, boot, sizeof boot);
    for (uint32_t i = 0; i < 3u; i++) {
        uint8_t *p = body + 0x0100u + 5u * i;
        p[0] = 0x3Eu; /* ld a,1 */
        p[1] = 0x01u;
        p[2] = 0x32u; /* ld ($FFF0),a */
        p[3] = 0xF0u;
        p[4] = 0xFFu;
    }
    for (uint32_t g = 0; g < SEOJIN_GAMES; g++) {
        body[g * SEOJIN_GAME + 0x0380u] = (uint8_t)g;
        body[g * SEOJIN_GAME + 0x0381u] = (uint8_t)(0xFFu - g);
    }
}

/* The 188-in-1 body: 128 8 KiB banks of a 1 MiB image, each carrying its number at its start.
   Bank 0's opening writes three $2000 store sites, so the scan names board 14; the last write
   leaves the base at 7, so a run shows bank 7 ^ $1F = 24 at $4000. */
#define B188_BANKS 128u
#define B188_SIZE (BANK * B188_BANKS)

static const uint8_t bank0_188[] = {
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

static void build_188(uint8_t *body)
{
    memset(body, 0x00, B188_SIZE);
    for (uint32_t b = 0; b < B188_BANKS; b++) {
        body[b * BANK] = (uint8_t)b;
    }
    memcpy(body, bank0_188, sizeof bank0_188);
}

int main(void)
{
    CHECK_EQ_U64(COGMASTER_API_VERSION, 24u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK_EQ_U64(COGMASTER_BEHAVIOUR_REVISION, 32u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(v.api, 24u);
    CHECK_EQ_U64(v.abi, 1u);
    CHECK_EQ_U64(v.behaviour, 32u);
    CHECK_EQ_U64(v.state, 20u);

    CHECK_EQ_U64(COGMASTER_BOARD_JANGGUN, 12u);

    uint8_t *body = (uint8_t *)malloc(BODY_SIZE);
    if (body == NULL) {
        return 1;
    }
    build(body);

    /* The scan names board 12 from the four $6000 store sites, with no header to settle it. */
    cogmaster_cart_info cart;
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE, &cart), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cart.board, 12u);
    CHECK_EQ_U64(cart.board_source, COGMASTER_BOARD_SOURCE_HEURISTIC);

    cogmaster *m = make_instance();
    if (m == NULL) {
        free(body);
        return 1;
    }
    CHECK_EQ_U64(load_machine(m, body, BODY_SIZE, COGMASTER_MACHINE_SMS2), COGMASTER_STATUS_OK);
    cogmaster_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SMS2);

    /* Power-on banks 0 to 5 in order, read before the program runs. */
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0000u), 0u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 1u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x4000u), 2u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x6000u), 3u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 4u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xA000u), 5u);

    /* Run one frame: the program pages slot 3 to bank 5 with bit 7 set and slot 5 to bank 10. */
    cogmaster_run_result result;
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);

    /* Slot 3 shows bank 5's first byte bit-reversed (bit 7 of the bank byte), slot 5 shows bank 10
       plainly, and slots 2 and 4 are untouched by the writes. */
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x6000u), reverse8(5u));
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xA000u), 10u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x4000u), 2u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 4u);

    /* Seo Jin: board 13 from a 512 KiB body of sixteen 32 KiB games. The scan names it by the
       three ordinary $FFF0 sites, the load runs on the SMS, game 0's first-1 KiB stamp 0 reads
       inverted as $80, and one frame runs the inverted bootstrap that selects game 1 through
       $FFF0, so the stamp then reads $81. */
    CHECK_EQ_U64(COGMASTER_BOARD_SEOJIN, 13u);
    build_seojin(body);
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE, &cart), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cart.board, 13u);
    CHECK_EQ_U64(cart.board_source, COGMASTER_BOARD_SOURCE_HEURISTIC);
    CHECK_EQ_U64(load_machine(m, body, BODY_SIZE, COGMASTER_MACHINE_SMS2), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0380u), 0x80u);
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0380u), 0x81u);

    /* 188-in-1: board 14 from a 1 MiB body of 128 8 KiB banks. The scan names it by the three
       $2000 store sites, the load runs on the SMS, power-on shows bank 31 at $4000 (base 0 ^ $1F)
       with 32, 33 and 34 above it and the static first 16 KiB on banks 0 and 1, and one frame runs
       the program, whose last $2000 write leaves the base at 7, so $4000 then shows bank 24. */
    CHECK_EQ_U64(COGMASTER_BOARD_KOREAN_188, 14u);
    uint8_t *body188 = (uint8_t *)malloc(B188_SIZE);
    if (body188 == NULL) {
        free(body);
        cogmaster_destroy(m);
        return 1;
    }
    build_188(body188);
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body188, B188_SIZE, &cart), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cart.board, 14u);
    CHECK_EQ_U64(cart.board_source, COGMASTER_BOARD_SOURCE_HEURISTIC);
    CHECK_EQ_U64(load_machine(m, body188, B188_SIZE, COGMASTER_MACHINE_SMS2), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0000u), 0u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 1u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x4000u), 31u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x6000u), 32u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 33u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xA000u), 34u);
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x4000u), 24u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x6000u), 25u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 26u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xA000u), 27u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0000u), 0u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 1u);
    free(body188);

    free(body);
    cogmaster_destroy(m);
    CHECK_DONE();
}
