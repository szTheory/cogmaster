/* The SC-3000's 2 MiB MkII Multicart: a body of exactly 2 MiB is identified by its size, loads with
   its own 32 KiB of cartridge RAM, selects block 63 at power-on and holds the latch across a soft
   reset; the $E0-$FF latch makes D7 an enable (not an address bit), D6 the EPROM half and D5
   unconnected; the 32 KiB window's two halves are not mirrors; and the state round-trips at the
   pinned size. Run as cogmaster-test-multicart <case>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"
#include "../core/state_size.h"

#define BODY 2097152u
#define BLOCK 32768u
#define BLOCKS 64u
#define STAMP 0x100u
#define TEXT 0x110u
#define TEXT_LEN 12u
#define TICKS_PER_FRAME 179208u
#define MAX_OVERSHOOT 69u

static uint8_t *body;
static uint32_t allocs, frees;

static void *count_alloc(void *user, size_t size)
{
    (void)user;
    allocs++;
    return malloc(size);
}

static void count_free(void *user, void *p, size_t size)
{
    (void)user;
    (void)size;
    frees++;
    free(p);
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

/* Every block carries its own number at offset 0 (the reset peek) and the 16-byte detailed stamp
   at $0100: the number, its complement, the EPROM half and twelve bytes of text. The buffer holds
   one copier header past the body, plus one byte for the 2,097,665-byte probe, so every length the
   refusal matrix passes can be read to its end without reading past the allocation. */
static void build(void)
{
    body = (uint8_t *)malloc(BODY + 512u + 1u);
    CHECK(body != NULL);
    if (body == NULL)
        return;
    memset(body, 0xFF, BODY + 512u + 1u);
    for (uint32_t b = 0; b < BLOCKS; b++) {
        uint8_t *p = body + (size_t)b * BLOCK;
        p[0] = (uint8_t)b;
        p[STAMP] = (uint8_t)b;
        p[STAMP + 1u] = (uint8_t)~b;
        p[STAMP + 2u] = (uint8_t)(b >> 5);
        memcpy(p + TEXT, "multicart-2m", TEXT_LEN);
    }
}

static cogmaster_cart_info new_info(void)
{
    cogmaster_cart_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    return info;
}

static cogmaster_media image_media(const void *img, size_t n, uint32_t machine)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img;
    media.image_size = n;
    media.machine = machine;
    return media;
}

/* A fresh instance running the constructed 2 MiB body on the SC-3000. */
static cogmaster *load_multicart(void)
{
    cogmaster *m = make_instance();
    CHECK(m != NULL);
    if (m == NULL)
        return NULL;
    cogmaster_media media = image_media(body, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* The block the window selects, proved by the stamp the body carries at $0100: the block number,
   its complement and the EPROM half, read through the bus, with the block's first byte at $0000. */
static void check_block(cogmaster *m, uint32_t block)
{
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), (uint8_t)block);
    CHECK_EQ_U64(cogmaster__bus_read(m, STAMP), (uint8_t)block);
    CHECK_EQ_U64(cogmaster__bus_read(m, STAMP + 1u), (uint8_t)~block);
    CHECK_EQ_U64(cogmaster__bus_read(m, STAMP + 2u), (uint8_t)(block >> 5));
    CHECK_EQ_U64(m->cart.rom[block << 15], (uint8_t)block);
}

/* A 2 MiB body probes and loads as the Multicart, its power-on reset selects block 63, and a soft
   reset holds whatever block the latch last named. */
static void test_load(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster_cart_info info = new_info();
    CHECK_EQ_U64(cogmaster_probe(body, BODY, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.image_size, BODY);
    CHECK_EQ_U64(info.body_offset, 0);
    CHECK_EQ_U64(info.board, COGMASTER__BOARD_MULTICART);
    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);
    CHECK_EQ_U64(info.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(info.region_guess, 0);
    CHECK_EQ_U64(info.persistent_size, 32768u);
    CHECK_EQ_U64(info.persistence, COGMASTER_PERSISTENCE_NONE);
    CHECK_EQ_U64(info.persistence_geometry, COGMASTER_GEOMETRY_NONE);

    cogmaster *m = load_multicart();
    if (m == NULL) {
        free(body);
        return;
    }
    CHECK_EQ_U64(m->cart.size, BODY);
    CHECK_EQ_U64(m->cart.ram_size, 32768u);
    CHECK_EQ_U64(m->cart.pages, 128u);
    /* The Multicart's own RAM is 32 KiB and its block 0 is game data, so no SG-1000 signature probe
       ran over it. */
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_NONE);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 63u);
    CHECK_EQ_U64(m->cart.rom[0x1F8000u], 63u);
    /* $8000 is the first byte of the board's 32 KiB RAM, which loads zero-filled. */
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x8000u), 0x00u);

    /* Power-on selects block 63 again; a soft reset holds the latch, because the 74LS373 has no
       reset line. The latch value is set directly: the I/O write that sets it is the latch case. */
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 63u);
    m->mapper.ctrl = 0x85u;
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 0x85u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 5u);
    CHECK_EQ_U64(m->cart.rom[0x05u * BLOCK], 5u);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* The latch is D7-enabled: with D7 clear any D0-D6 reads block 63, and with D7 set D4-D0 are the
   low five block bits, D6 adds 32 and D5 does not move the block. Every case is read through the
   selected block's own stamp. */
static void test_latch(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster *m = load_multicart();
    if (m == NULL) {
        free(body);
        return;
    }
    static const struct {
        uint8_t latch;
        uint32_t block;
    } matrix[] = {
        {0x00u, 63u}, {0x40u, 63u}, {0x1Fu, 63u}, {0x7Fu, 63u}, {0x3Fu, 63u}, {0x80u, 0u},
        {0xA0u, 0u},  {0xC0u, 32u}, {0x81u, 1u},  {0xC1u, 33u}, {0xFFu, 63u},
    };
    for (size_t k = 0; k < sizeof matrix / sizeof matrix[0]; k++) {
        cogmaster__io_out(m, 0xE0u, matrix[k].latch);
        CHECK_EQ_U64(m->mapper.ctrl, matrix[k].latch);
        check_block(m, matrix[k].block);
    }
    /* The D5 pair differs only in bit 5, so the two reads name the same block. */
    cogmaster__io_out(m, 0xE0u, 0x8Du);
    uint8_t low = cogmaster__bus_read(m, 0x0000u);
    cogmaster__io_out(m, 0xE0u, 0xADu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), low);
    /* A D6-set value reads the same low five bits 32 higher. */
    cogmaster__io_out(m, 0xE0u, 0x8Du);
    low = cogmaster__bus_read(m, 0x0000u);
    cogmaster__io_out(m, 0xE0u, 0xCDu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), (uint8_t)(low + 32u));

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* The board's 32 KiB of RAM answers $8000-$FFFF: the lower half at $8000-$BFFF and the upper half
   at $C000-$FFFF, so the two halves hold different bytes and $C800 is not a 2 KiB mirror of
   $C000. A full 32 KiB round-trip matches the buffer the accessor returns. */
static void test_window(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster *m = load_multicart();
    if (m == NULL) {
        free(body);
        return;
    }
    /* The board's 32 KiB of RAM answers $8000-$FFFF: the lower half at $8000-$BFFF and the upper
       half at $C000-$FFFF, so the two halves hold different bytes and $C800 is not a 2 KiB mirror
       of $C000 (MAME src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause: read_cart
       answers the lower 16 KiB and read_ram the upper, over one 32 KiB buffer). */
    cogmaster__bus_write(m, 0x8000u, 0x55u);
    cogmaster__bus_write(m, 0xC000u, 0x66u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x8000u), 0x55u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xC000u), 0x66u);
    CHECK(cogmaster__bus_read(m, 0x8000u) != cogmaster__bus_read(m, 0xC000u));
    cogmaster__bus_write(m, 0xC800u, 0x77u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xC000u), 0x66u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xC800u), 0x77u);
    /* $FFFF is the last byte of the upper half. */
    cogmaster__bus_write(m, 0xFFFFu, 0xA5u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xFFFFu), 0xA5u);

    /* $8000 answers the board's RAM, not block 0's ROM byte (which is 0): a distinct write proves
       the window, not the mapper, owns the address. */
    cogmaster__io_out(m, 0xE0u, 0x80u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 0u);
    cogmaster__bus_write(m, 0x8000u, 0x5Au);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x8000u), 0x5Au);

    /* A full 32 KiB round-trip through the accessor's buffer. */
    static uint8_t want[BLOCK];
    for (uint32_t i = 0; i < BLOCK; i++) {
        want[i] = (uint8_t)(i * 37u + 0x5Au);
        cogmaster__bus_write(m, (uint16_t)(0x8000u + i), want[i]);
    }
    uint8_t *ram = NULL;
    size_t len = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &len), COGMASTER_STATUS_OK);
    CHECK(ram == m->cart.ram);
    CHECK_EQ_U64(len, 32768u);
    CHECK(memcmp(ram, want, BLOCK) == 0);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* The state carries the raw latch byte and the whole 32 KiB window at the pinned size: a save, a
   latch and RAM change, and a load restore both. */
static void test_state(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster *m = load_multicart();
    if (m == NULL) {
        free(body);
        return;
    }
    size_t size = cogmaster_state_size(m);
    CHECK_EQ_U64(size, STATE_MULTICART_SIZE);
    static uint8_t state[STATE_MULTICART_SIZE];
    if (size > sizeof state) {
        /* A size change must fail here, not overrun the buffer below. */
        CHECK(size <= sizeof state);
        cogmaster_destroy(m);
        free(body);
        return;
    }
    cogmaster__io_out(m, 0xE0u, 0x85u);
    cogmaster__bus_write(m, 0x8000u, 0x5Au);
    cogmaster__bus_write(m, 0xC123u, 0x3Cu);
    CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
    /* The header's format version is two little-endian bytes at offset 8. */
    CHECK_EQ_U64(state[8], 20u);
    CHECK_EQ_U64(state[9], 0u);
    /* A different latch and a clobbered window, then the saved state back. */
    cogmaster__io_out(m, 0xE0u, 0xC0u);
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    cogmaster__bus_write(m, 0xC123u, 0x22u);
    CHECK_EQ_U64(cogmaster_state_load(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 0x85u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 5u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x8000u), 0x5Au);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xC123u), 0x3Cu);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* Every length at and around the 2 MiB exact size has one pinned answer, the copier-header form
   loads after the strip, and a 2 MiB body is refused on every profile but the SC-3000 before
   anything is allocated. A NULL image and a zero-length body are pinned too. */
static void test_refusals(void)
{
    build();
    if (body == NULL)
        return;
    static const struct {
        size_t n;
        cogmaster_status want;
    } matrix[] = {
        {1048577u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE},
        {2097151u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE},
        {2097152u, COGMASTER_STATUS_OK},
        {2097153u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE},
        {2097664u, COGMASTER_STATUS_OK},
        {2097665u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE},
    };
    for (size_t k = 0; k < sizeof matrix / sizeof matrix[0]; k++) {
        cogmaster_cart_info info = new_info();
        CHECK_EQ_U64(cogmaster_probe(body, matrix[k].n, &info), matrix[k].want);
        if (matrix[k].want == COGMASTER_STATUS_OK) {
            CHECK_EQ_U64(info.board, COGMASTER__BOARD_MULTICART);
            continue;
        }
        CHECK_EQ_U64(info.board, 0u);
    }
    /* The copier-header form strips 512 bytes and names the board. */
    cogmaster_cart_info info = new_info();
    CHECK_EQ_U64(cogmaster_probe(body, 2097664u, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.image_size, 2097664u);
    CHECK_EQ_U64(info.body_offset, 512u);
    CHECK_EQ_U64(info.board, COGMASTER__BOARD_MULTICART);
    /* A NULL image is an argument error, not a size; a zero-length body is a size. */
    CHECK_EQ_U64(cogmaster_probe(NULL, BODY, &info), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_probe(body, 0u, &info), COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);

    cogmaster *m = make_instance();
    CHECK(m != NULL);
    if (m == NULL) {
        free(body);
        return;
    }
    static const uint32_t others[4] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_SMS1,
                                       COGMASTER_MACHINE_GG, COGMASTER_MACHINE_SG1000};
    for (size_t k = 0; k < 4u; k++) {
        uint32_t before = allocs;
        cogmaster_media media = image_media(body, BODY, others[k]);
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
        CHECK_EQ_U64(allocs, before);
    }
    /* The SC-3000 loads the same body, and the copier-header form loads after the strip. */
    cogmaster_media media = image_media(body, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_MULTICART);
    CHECK_EQ_U64(m->cart.size, BODY);
    media = image_media(body, 2097664u, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.size, BODY);
    CHECK_EQ_U64(m->cart.ram_size, 32768u);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* A hostile 2 MiB body whose reset vector jumps to a DI; HALT returns from one frame inside the
   declared bound. */
static void test_limits(void)
{
    build();
    if (body == NULL)
        return;
    uint8_t *block = body + (size_t)63u * BLOCK;
    block[0x0000] = 0xC3u; /* JP $0200 */
    block[0x0001] = 0x00u;
    block[0x0002] = 0x02u;
    block[0x0200] = 0xF3u; /* DI; HALT */
    block[0x0201] = 0x76u;
    cogmaster *m = make_instance();
    CHECK(m != NULL);
    if (m == NULL) {
        free(body);
        return;
    }
    cogmaster_media media = image_media(body, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_run_result run;
    memset(&run, 0, sizeof run);
    run.size = (uint32_t)sizeof run;
    CHECK_EQ_U64(cogmaster_run_frame(m, &run), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(run.stop, COGMASTER_STOP_FRAME);
    CHECK(run.overshoot_ticks <= MAX_OVERSHOOT);
    CHECK(m->ticks >= TICKS_PER_FRAME);
    CHECK(m->ticks <= TICKS_PER_FRAME + MAX_OVERSHOOT);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"latch", test_latch},       {"limits", test_limits}, {"load", test_load},
    {"refusals", test_refusals}, {"state", test_state},   {"window", test_window},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-multicart <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "unknown case %s\n", argv[1]);
    return 2;
}
