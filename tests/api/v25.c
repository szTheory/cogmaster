/* API v25: the public MkII Multicart board constant and its run through the bus. This holds API 25
   and behaviour revision 33 as floors, pins ABI 1 and state format 20, and proves board 15 from a
   constructed 2 MiB body: sixty-four 32 KiB blocks each carrying its number at $0100, and a
   program in the power-on block 63 that reads a byte from cartridge RAM, writes it to the $E0
   latch and spins. An exact 2 MiB body probes as board 15 on the SC-3000 with 32 KiB of cartridge
   RAM; the load runs there and every other profile refuses it; a latch byte with D7 set selects
   the block it names, D7 clear selects block 63 whatever D0-D6 say, D5 changes nothing and D6 adds
   32; and one byte either side of 2 MiB is refused by size. Every value here is the public
   surface, never src/. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

#define BLOCK 32768u
#define BLOCKS 64u
#define BODY_SIZE (BLOCK * BLOCKS)
#define HEADER 512u
/* The program in block 63: di; ld a,($C000); out ($E0),a; jr $.
   $C000 is the upper 16 KiB of the board's 32 KiB RAM, so the mailbox byte sits at ram[0x4000]. */
#define RAM_MAILBOX 0x4000u
#define SPIN 0x0006u /* where the fetch lands after the out, in whichever block it selects */

static uint32_t allocs, frees;

static void *count_alloc(void *user, size_t size)
{
    (void)user;
    allocs++;
    return malloc(size);
}

static void count_free(void *user, void *ptr, size_t size)
{
    (void)user;
    (void)size;
    frees++;
    free(ptr);
}

static cogmaster *make_instance(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = count_alloc;
    cfg.allocator.free = count_free;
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

static void build(uint8_t *body)
{
    static const uint8_t program[] = {
        0xF3u,               /* di */
        0x3Au, 0x00,  0xC0u, /* ld a,($C000) */
        0xD3u, 0xE0u,        /* out ($E0),a */
        0x18u, 0xFEu,        /* jr $ */
    };
    memset(body, 0xFF, BODY_SIZE);
    for (uint32_t b = 0; b < BLOCKS; b++) {
        uint8_t *block = body + (size_t)b * BLOCK;
        block[0] = (uint8_t)b;
        block[0x0100] = (uint8_t)b;
        /* The instruction after the latch write is fetched from the newly selected block, so every
           block spins at that address. */
        block[SPIN] = 0x18u;
        block[SPIN + 1u] = 0xFEu;
    }
    memcpy(body + (size_t)(BLOCKS - 1u) * BLOCK, program, sizeof program);
}

/* Loads the body fresh (a power reset selects block 63), writes the latch byte into the board's
   RAM through the public accessor, runs one frame so the program writes it to $E0, and returns
   the block the bus now answers at $0100. */
static uint32_t run_latch(cogmaster *m, const uint8_t *body, uint8_t latch)
{
    if (load_machine(m, body, BODY_SIZE, COGMASTER_MACHINE_SC3000) != COGMASTER_STATUS_OK) {
        CHECK(0);
        return 0x100u;
    }
    uint8_t *ram = NULL;
    size_t ram_length = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    if (ram == NULL || ram_length != BLOCK) {
        return 0x100u;
    }
    ram[RAM_MAILBOX] = latch;
    cogmaster_run_result result;
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
    return cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u);
}

int main(void)
{
    CHECK(COGMASTER_API_VERSION >= 25u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 33u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK(v.api >= 25u);
    CHECK_EQ_U64(v.abi, 1u);
    CHECK(v.behaviour >= 33u);
    CHECK_EQ_U64(v.state, 20u);

    CHECK_EQ_U64(COGMASTER_BOARD_MULTICART, 15u);

    uint8_t *body = (uint8_t *)malloc(BODY_SIZE + HEADER);
    if (body == NULL) {
        return 1;
    }
    build(body);
    memset(body + BODY_SIZE, 0, HEADER);

    /* An exact 2 MiB body is the Multicart: board 15, the SC-3000 profile and 32 KiB of cartridge
       RAM that carries no save. */
    cogmaster_cart_info cart;
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE, &cart), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cart.board, 15u);
    CHECK_EQ_U64(cart.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(cart.machine_guess, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cart.video_mode, COGMASTER_VIDEO_SMS);
    CHECK_EQ_U64(cart.persistence, COGMASTER_PERSISTENCE_NONE);
    CHECK_EQ_U64(cart.persistent_size, 32768u);
    CHECK_EQ_U64(cart.persistence_geometry, COGMASTER_GEOMETRY_NONE);

    /* Exact size only: one byte either side is refused by size, never rounded. */
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE - 1u, &cart),
                 COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE + 1u, &cart),
                 COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    /* A 512-byte copier header in front of the same body is stripped, and the body is the board. */
    memmove(body + HEADER, body, BODY_SIZE);
    memset(body, 0, HEADER);
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE + HEADER, &cart), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cart.body_offset, HEADER);
    CHECK_EQ_U64(cart.board, 15u);
    memmove(body, body + HEADER, BODY_SIZE);

    /* It loads on the SC-3000 and every other profile refuses it before anything is allocated. */
    cogmaster *m = make_instance();
    if (m == NULL) {
        free(body);
        return 1;
    }
    static const uint32_t others[4] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_SMS1,
                                       COGMASTER_MACHINE_GG, COGMASTER_MACHINE_SG1000};
    for (size_t k = 0; k < 4u; k++) {
        uint32_t before = allocs;
        CHECK_EQ_U64(load_machine(m, body, BODY_SIZE, others[k]),
                     COGMASTER_STATUS_ERR_PROFILE_REJECTED);
        CHECK_EQ_U64(allocs, before);
    }

    CHECK_EQ_U64(load_machine(m, body, BODY_SIZE, COGMASTER_MACHINE_SC3000), COGMASTER_STATUS_OK);
    cogmaster_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SC3000);
    /* The accessor returns the board's 32 KiB, not the console's 2 KiB of work RAM. */
    uint8_t *ram = NULL;
    size_t ram_length = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK_EQ_U64(ram_length, BLOCK);

    /* Power-on selects block 63, the top 32 KiB of the second EPROM: its $0000 is the program's
       first opcode, not block 63's number. */
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0000u), 0xF3u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 63u);

    /* D7 set names the block, D6 adds 32, D5 changes nothing; D7 clear selects block 63 whatever
       D0-D6 say. */
    CHECK_EQ_U64(run_latch(m, body, 0x80u), 0u);
    CHECK_EQ_U64(run_latch(m, body, 0xC0u), 32u);
    CHECK_EQ_U64(run_latch(m, body, 0x00u), 63u);
    CHECK_EQ_U64(run_latch(m, body, 0xA0u), 0u);

    /* A console soft reset holds the latch, because the 74LS373 has no reset line; a power reset
       pulls the bits high again and selects block 63. */
    CHECK_EQ_U64(run_latch(m, body, 0x80u), 0u);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0u);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 63u);

    free(body);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    CHECK_DONE();
}
