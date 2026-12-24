/* The SC-3000 Music Editor: a 32 KiB headerless body carrying "PIANO" at $0841 probes as board 18
   on the SC-3000. It loads with 8 KiB of read/write RAM at $8000-$9FFF, a modulo ROM mirror above
   it (a 32 KiB body's $A000-$BFFF reads offsets $2000-$3FFF, the second 8 KiB of its first 16 KiB),
   and the console's own 2 KiB at $C000-$FFFF, because the 2 KiB MAME places at $C000-$C3FF is
   deliberately not installed. The state is the SC-3000 base plus the 8 KiB window. Run as
   cogmaster-test-music_editor <case>.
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
#define SIG 0x0841u
#define SIG_LEN 5u
#define MIRROR_AT_A000 0x2000u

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

/* A headerless 32 KiB body whose first byte and $2000 byte are stamps and whose $0841 carries the
   signature. No other byte identifies a board, so the signature is the only route. */
static void make_image(void)
{
    memset(image, 0xFF, BODY);
    image[0x0000u] = 0xF3u;
    image[MIRROR_AT_A000] = 0xC7u;
    memcpy(image + SIG, "PIANO", SIG_LEN);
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

/* The board's map: the signature decides the board and the machine, $0000-$7FFF and $A000-$BFFF
   read the image through the modulo mirror, $8000-$9FFF is read/write RAM, and the system-RAM
   accessor returns the console's 2 KiB, not the board's 8 KiB. */
static void test_map(void)
{
    cogmaster_cart_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_probe(image, BODY, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.board, COGMASTER_BOARD_MUSIC_EDITOR);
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
    /* The ROM window reads the image, and offset $2000 answers at $A000. */
    CHECK_EQ_U64(peek(m, 0x0000u), 0xF3u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0xC7u);
    /* The 8 KiB window is read/write at both edges. */
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    CHECK_EQ_U64(peek(m, 0x8000u), 0x11u);
    cogmaster__bus_write(m, 0x9FFFu, 0x22u);
    CHECK_EQ_U64(peek(m, 0x9FFFu), 0x22u);
    /* $A000 is ROM: a write changes nothing. */
    cogmaster__bus_write(m, 0xA000u, 0x00u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0xC7u);
    /* The accessor returns the console's 2 KiB, not the board's 8 KiB. */
    uint8_t *ram = NULL;
    size_t length = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &length), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(length, 2048u);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

/* The window masks by 8 KiB, not the console's 2 KiB: $8000 and $8800 are independent, while
   $C000 and $C800 are the console's 2 KiB mirror. */
static void test_window(void)
{
    cogmaster *m = make_instance();
    if (m == NULL)
        return;
    cogmaster_media media = image_media(image, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    cogmaster__bus_write(m, 0x8800u, 0x5Au);
    CHECK_EQ_U64(peek(m, 0x8000u), 0x11u);
    CHECK_EQ_U64(peek(m, 0x8800u), 0x5Au);
    /* $9FFF is the window's last byte and $A000 is ROM, so a write cannot reach the image. */
    cogmaster__bus_write(m, 0x9FFFu, 0x33u);
    CHECK_EQ_U64(peek(m, 0x9FFFu), 0x33u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0xC7u);
    /* The console's own 2 KiB answers $C000-$FFFF and mirrors $C800 onto $C000. */
    cogmaster__bus_write(m, 0xC000u, 0x5Au);
    CHECK_EQ_U64(peek(m, 0xC000u), 0x5Au);
    cogmaster__bus_write(m, 0xC800u, 0x22u);
    CHECK_EQ_U64(peek(m, 0xC000u), 0x22u);
    CHECK_EQ_U64(peek(m, 0xC800u), 0x22u);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

/* The state is the SC-3000 base plus the board's 8 KiB window, and the window round-trips through
   a save and a load. */
static void test_state(void)
{
    cogmaster *m = make_instance();
    if (m == NULL)
        return;
    cogmaster_media media = image_media(image, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    size_t size = cogmaster_state_size(m);
    CHECK_EQ_U64(size, STATE_MUSIC_EDITOR_SC3000_SIZE);
    uint8_t *state = (uint8_t *)malloc(size != 0u ? size : 1u);
    if (state == NULL) {
        cogmaster_destroy(m);
        return;
    }
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    cogmaster__bus_write(m, 0x8800u, 0x5Au);
    cogmaster__bus_write(m, 0xC000u, 0x33u);
    CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(state[8], 20u);
    CHECK_EQ_U64(state[9], 0u);
    cogmaster__bus_write(m, 0x8000u, 0x00u);
    cogmaster__bus_write(m, 0x8800u, 0x00u);
    cogmaster__bus_write(m, 0xC000u, 0x00u);
    CHECK_EQ_U64(cogmaster_state_load(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(peek(m, 0x8000u), 0x11u);
    CHECK_EQ_U64(peek(m, 0x8800u), 0x5Au);
    CHECK_EQ_U64(peek(m, 0xC000u), 0x33u);
    free(state);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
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
        fprintf(stderr, "usage: cogmaster-test-music_editor <case>\n");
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
