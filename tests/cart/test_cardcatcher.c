/* The SG-1000 Card Catcher: a 64 KiB image whose SHA-1 is the owned fixture row probes as board
   16 and loads on the SG-1000 and the Master System 2; $0000-$7FFF reads the card and $8000-$BFFF
   reads $FF; there is no register, so a write below $8000 or to $8000-$BFFF changes nothing and
   $C000-$FFFF stays the console's work RAM; a 48 KiB slice of the same bytes probes ROM_ONLY and
   answers the image at $8000, so the board's $FF window is a visible difference. The state is the
   SG-1000 base because the board maps no RAM. Run as cogmaster-test-cardcatcher <fixture> <case>.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"
#include "../core/state_size.h"

#define BODY 65536u
#define SLICE 49152u /* at or below the ROM-only maximum, so the slice really takes that arm */
#define MAILBOX 0xC100u
#define RECORD 0xC110u

static uint8_t *image;
static size_t image_size;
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

static int load_fixture(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        return 0;
    }
    image = (uint8_t *)malloc(BODY);
    if (image == NULL) {
        fclose(file);
        return 0;
    }
    image_size = fread(image, 1, BODY, file);
    int extra = fgetc(file);
    fclose(file);
    if (image_size != BODY || extra != EOF) {
        fprintf(stderr, "%s is not a %u-byte image\n", path, BODY);
        return 0;
    }
    return 1;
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

/* The board's map on one profile: the card window reads the image, $8000-$BFFF reads $FF, and the
   console's work RAM at $C000 is not shadowed. */
static void check_map(cogmaster *m)
{
    CHECK_EQ_U64(peek(m, 0x0000u), image[0x0000u]);
    CHECK_EQ_U64(peek(m, 0x7FFFu), image[0x7FFFu]);
    CHECK_EQ_U64(peek(m, 0x8000u), 0xFFu);
    CHECK_EQ_U64(peek(m, 0xA000u), 0xFFu);
    CHECK_EQ_U64(peek(m, 0xBFFFu), 0xFFu);
}

/* Reads the eight mailbox records the fixture program wrote and asserts their map relations. */
static void check_records(cogmaster *m)
{
    static const uint8_t magic[4] = {'C', 'M', 'D', 'G'};
    for (uint32_t i = 0; i < 4u; i++) {
        CHECK_EQ_U64(peek(m, (uint16_t)(MAILBOX + i)), magic[i]);
    }
    CHECK_EQ_U64(peek(m, 0xC105u), 0x00u); /* done */
    CHECK_EQ_U64(peek(m, 0xC106u), 8u);    /* record count */
    CHECK_EQ_U64(peek(m, 0xC107u), 3u);    /* ROM id */
    static const uint8_t id[8] = {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
    static const uint8_t want[8] = {0xF3u, 0x5Au, 0xFFu, 0xFFu, 0xFFu, 0xF3u, 0xFFu, 0xA5u};
    for (uint32_t r = 0; r < 8u; r++) {
        uint16_t base = (uint16_t)(RECORD + 4u * r);
        CHECK_EQ_U64(peek(m, base), id[r]);
        CHECK_EQ_U64(peek(m, (uint16_t)(base + 1u)), 1u); /* valid */
        CHECK_EQ_U64(peek(m, (uint16_t)(base + 2u)), want[r]);
        CHECK_EQ_U64(peek(m, (uint16_t)(base + 3u)), 0u);
    }
}

/* The fixture probes as board 16 from its hash and loads on the SG-1000 and the Master System 2;
   the map is the same on both, and the records prove the write rules. A 48 KiB slice of the same
   bytes probes ROM_ONLY and answers the image at $8000, so the $FF window is a real difference. */
static void test_map(void)
{
    cogmaster_cart_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_probe(image, image_size, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.board, COGMASTER_BOARD_CARDCATCHER);
    CHECK_EQ_U64(info.board_source, COGMASTER_BOARD_SOURCE_DB);
    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);
    CHECK_EQ_U64(info.persistence, COGMASTER_PERSISTENCE_NONE);
    CHECK_EQ_U64(info.persistent_size, 0u);

    static const uint32_t profiles[2] = {COGMASTER_MACHINE_SG1000, COGMASTER_MACHINE_SMS2};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *m = make_instance();
        if (m == NULL)
            return;
        cogmaster_media media = image_media(image, image_size, profiles[k]);
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
        cogmaster_info got;
        memset(&got, 0, sizeof got);
        got.size = (uint32_t)sizeof got;
        CHECK_EQ_U64(cogmaster_get_info(m, &got), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(got.machine, profiles[k]);
        check_map(m);
        /* The program reports the write rules through the mailbox: a write below $8000 and a write
           to $8000-$BFFF change nothing, and a write to $C000 round-trips through work RAM. */
        cogmaster_run_result result;
        memset(&result, 0, sizeof result);
        result.size = (uint32_t)sizeof result;
        for (uint32_t frame = 0; frame < 8u; frame++)
            CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
        check_records(m);
        CHECK_EQ_U64(peek(m, 0xC000u), 0xA5u);
        cogmaster_destroy(m);
    }
    CHECK_EQ_U64(allocs, frees);

    /* The comparison body: the first 48 KiB of the same bytes. It probes ROM_ONLY and answers the
       image at $8000, where the 64 KiB fixture answers $FF. */
    uint8_t *slice = (uint8_t *)malloc(SLICE);
    if (slice == NULL)
        return;
    memcpy(slice, image, SLICE);
    cogmaster_cart_info thin;
    memset(&thin, 0, sizeof thin);
    thin.size = (uint32_t)sizeof thin;
    CHECK_EQ_U64(cogmaster_probe(slice, SLICE, &thin), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(thin.board, COGMASTER_BOARD_ROM_ONLY);
    CHECK_EQ_U64(thin.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK(thin.board != COGMASTER_BOARD_CARDCATCHER);

    cogmaster *m = make_instance();
    if (m != NULL) {
        cogmaster_media media = image_media(slice, SLICE, COGMASTER_MACHINE_SG1000);
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(peek(m, 0x0000u), image[0x0000u]);
        CHECK_EQ_U64(peek(m, 0x7FFFu), image[0x7FFFu]);
        CHECK_EQ_U64(peek(m, 0x8000u), image[0x8000u]);
        CHECK(peek(m, 0x8000u) != 0xFFu);
        cogmaster_destroy(m);
    }
    CHECK_EQ_U64(allocs, frees);
    free(slice);
}

/* The state is the SG-1000 base, because the board maps no RAM; the card window and the work RAM
   round-trip through a save and a load. */
static void test_state(void)
{
    cogmaster *m = make_instance();
    if (m == NULL)
        return;
    cogmaster_media media = image_media(image, image_size, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    size_t size = cogmaster_state_size(m);
    CHECK_EQ_U64(size, STATE_CARDCATCHER_SG1000_SIZE);
    static uint8_t state[STATE_CARDCATCHER_SG1000_SIZE];
    if (size > sizeof state) {
        CHECK(size <= sizeof state);
        cogmaster_destroy(m);
        return;
    }
    /* The work RAM at $C000 is the console's own and is saved; the card window is the image. */
    cogmaster__bus_write(m, 0xC000u, 0x5Au);
    CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(state[8], 20u);
    CHECK_EQ_U64(state[9], 0u);
    cogmaster__bus_write(m, 0xC000u, 0x11u);
    CHECK_EQ_U64(cogmaster_state_load(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(peek(m, 0xC000u), 0x5Au);
    CHECK_EQ_U64(peek(m, 0x0000u), image[0x0000u]);
    CHECK_EQ_U64(peek(m, 0x7FFFu), image[0x7FFFu]);
    CHECK_EQ_U64(peek(m, 0x8000u), 0xFFu);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"map", test_map},
    {"state", test_state},
};

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: cogmaster-test-cardcatcher <fixture> <case>\n");
        return 2;
    }
    if (!load_fixture(argv[1])) {
        free(image);
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[2], cases[i].name) == 0) {
            cases[i].run();
            free(image);
            CHECK_DONE();
        }
    }
    fprintf(stderr, "unknown case %s\n", argv[2]);
    free(image);
    return 2;
}
