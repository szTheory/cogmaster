/* The read-substitution apply path through the bus: cogmaster-test-cheat <case>
   [fixtures]. An image is built in memory and run through the public API, with
   the bus, the mapper and the internal add read through src/internal.h. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"

#define IMAGE_SIZE 16384u

static uint8_t image[IMAGE_SIZE];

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

/* A new Master System instance over the 16 KiB ROM-only image, whose first
   byte is HALT so the program stands still. */
static cogmaster *load_rom_only(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    if (m == NULL) {
        exit(1);
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    media.machine = COGMASTER_MACHINE_SMS2;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_ROM_ONLY);
    CHECK_EQ_U64(m->cheats.count, 0u);
    return m;
}

/* One registered code changes the byte a CPU cartridge read and a peek return;
   a compare that matches substitutes, an absent compare substitutes, an
   unmatched address still reads the image. */
static void test_cheat_substitutes(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x01u;
    image[0x0102] = 0x33u;
    cogmaster *m = load_rom_only();

    struct cogmaster__cheat_code a = {0x0100u, 0xAAu, 0x01u, 1u};
    CHECK_EQ_U64(cogmaster__cheat_add(m, &a), COGMASTER__CHEAT_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);

    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0xAA);
    /* A neighbouring address that no code names still reads its image byte. */
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0101u), 0x00);

    struct cogmaster__cheat_code b = {0x0102u, 0x55u, 0u, 0u};
    CHECK_EQ_U64(cogmaster__cheat_add(m, &b), COGMASTER__CHEAT_OK);
    CHECK_EQ_U64(m->cheats.count, 2u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0102u), 0x55);

    cogmaster_destroy(m);
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        void (*run)(void);
    } cases[] = {
        {"substitutes", test_cheat_substitutes},
    };
    if (argc < 2) {
        fprintf(stderr, "usage: cogmaster-test-cheat <case> [fixtures]\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "cogmaster-test-cheat: unknown case %s\n", argv[1]);
    return 2;
}
