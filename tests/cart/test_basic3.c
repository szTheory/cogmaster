/* The SC-3000 BASIC Level 3 cartridge: a 32 KiB headerless body carrying the 29 signature bytes
   at $6A20 probes as board 17 on the SC-3000. It loads with 32 KiB of cartridge RAM answering
   $8000-$FFFF, the lower 16 KiB through the cartridge path and the upper 16 KiB in place of the
   console's 2 KiB, so $8000 and $C000 are independent and $C800 is not a mirror of $C000.
   cogmaster_get_system_ram returns the board's 32 KiB. The state is the machine base plus the
   32 KiB, measured on both profiles. Run as cogmaster-test-basic3 <case>.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"
#include "../core/state_size.h"

#define BODY 32768u
#define SIG 0x6A20u
#define SIG_LEN 29u

static uint8_t image[BODY];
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

/* A headerless 32 KiB body whose first and last bytes are stamps and whose $6A20 carries the
   signature. No other byte identifies a board, so the signature is the only route. */
static void make_image(void)
{
    memset(image, 0xFF, BODY);
    image[0x0000u] = 0xF3u;
    image[0x7FFFu] = 0x5Au;
    memcpy(image + SIG, "SC-3000 BASIC Level 3 ver 1.0", SIG_LEN);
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

static uint32_t peek(cogmaster *m, uint16_t addr)
{
    return cogmaster_peek(m, COGMASTER_SPACE_BUS, addr);
}

/* The board's map: the signature decides the board and the machine, $0000-$7FFF reads the image,
   and the 32 KiB RAM answers $8000-$FFFF with get_system_ram returning the same buffer. */
static void test_map(void)
{
    cogmaster_cart_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_probe(image, BODY, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.board, COGMASTER_BOARD_BASIC_L3);
    CHECK_EQ_U64(info.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);

    cogmaster *m = make_instance();
    if (m == NULL)
        return;
    cogmaster_media media = image_media(image, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_info got;
    memset(&got, 0, sizeof got);
    got.size = (uint32_t)sizeof got;
    CHECK_EQ_U64(cogmaster_get_info(m, &got), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(got.machine, COGMASTER_MACHINE_SC3000);
    /* The ROM window reads the image. */
    CHECK_EQ_U64(peek(m, 0x0000u), 0xF3u);
    CHECK_EQ_U64(peek(m, 0x7FFFu), 0x5Au);
    /* The RAM window answers $8000-$FFFF on all four edges: write and read back. */
    static const uint16_t edge[4] = {0x8000u, 0xBFFFu, 0xC000u, 0xFFFFu};
    static const uint8_t value[4] = {0x11u, 0x22u, 0x5Au, 0x33u};
    for (uint32_t i = 0; i < 4u; i++) {
        cogmaster__bus_write(m, edge[i], value[i]);
        CHECK_EQ_U64(peek(m, edge[i]), value[i]);
    }
    /* The system-RAM accessor returns the board's 32 KiB, not the console's 2 KiB. */
    uint8_t *ram = NULL;
    size_t length = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &length), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(length, 32768u);
    CHECK(ram != NULL && ram[0] == 0x11u);
    CHECK(ram != NULL && ram[0x4000u] == 0x5Au);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

/* The two halves are independent: $8000 and $C000 hold their own bytes, and a write to $C800 does
   not reach $C000, so the window is not the console's 2 KiB mirror. */
static void test_window(void)
{
    cogmaster *m = make_instance();
    if (m == NULL)
        return;
    cogmaster_media media = image_media(image, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    cogmaster__bus_write(m, 0xC000u, 0x5Au);
    CHECK_EQ_U64(peek(m, 0x8000u), 0x11u);
    CHECK_EQ_U64(peek(m, 0xC000u), 0x5Au);
    cogmaster__bus_write(m, 0xC800u, 0x22u);
    CHECK_EQ_U64(peek(m, 0xC000u), 0x5Au);
    CHECK_EQ_U64(peek(m, 0xC800u), 0x22u);
    /* A stray read above the window cannot leave the allocation: $BFFF and $FFFF are distinct. */
    cogmaster__bus_write(m, 0xBFFFu, 0x44u);
    cogmaster__bus_write(m, 0xFFFFu, 0x55u);
    CHECK_EQ_U64(peek(m, 0xBFFFu), 0x44u);
    CHECK_EQ_U64(peek(m, 0xFFFFu), 0x55u);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

/* The state is the machine base plus the board's 32 KiB on both profiles, and the window
   round-trips through a save and a load. */
static void test_state(void)
{
    static const struct {
        uint32_t machine;
        size_t size;
    } profiles[2] = {{COGMASTER_MACHINE_SC3000, STATE_BASIC3_SC3000_SIZE},
                     {COGMASTER_MACHINE_SG1000, STATE_BASIC3_SG1000_SIZE}};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *m = make_instance();
        if (m == NULL)
            return;
        cogmaster_media media = image_media(image, BODY, profiles[k].machine);
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
        size_t size = cogmaster_state_size(m);
        CHECK_EQ_U64(size, profiles[k].size);
        uint8_t *state = (uint8_t *)malloc(size != 0u ? size : 1u);
        if (state == NULL) {
            cogmaster_destroy(m);
            return;
        }
        cogmaster__bus_write(m, 0x8000u, 0x11u);
        cogmaster__bus_write(m, 0xC000u, 0x5Au);
        CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(state[8], 20u);
        CHECK_EQ_U64(state[9], 0u);
        cogmaster__bus_write(m, 0x8000u, 0x00u);
        cogmaster__bus_write(m, 0xC000u, 0x00u);
        CHECK_EQ_U64(cogmaster_state_load(m, state, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(peek(m, 0x8000u), 0x11u);
        CHECK_EQ_U64(peek(m, 0xC000u), 0x5Au);
        CHECK_EQ_U64(peek(m, 0x0000u), 0xF3u);
        free(state);
        cogmaster_destroy(m);
        CHECK_EQ_U64(allocs, frees);
    }
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"map", test_map},
    {"window", test_window},
    {"state", test_state},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-basic3 <case>\n");
        return 2;
    }
    make_image();
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "unknown case %s\n", argv[1]);
    return 2;
}
