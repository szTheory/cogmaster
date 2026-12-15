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
#define IMAGE_SIZE_SG 1024u
#define IMAGE_SIZE_32K 32768u
#define IMAGE_SIZE_64K 65536u

static uint8_t image[IMAGE_SIZE];
static uint8_t image_sg[IMAGE_SIZE_SG];
static uint8_t image_32k[IMAGE_SIZE_32K];
static uint8_t image_64k[IMAGE_SIZE_64K];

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

/* A new instance with no media loaded. */
static cogmaster *make_instance(void)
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
    return m;
}

/* A media record over the image bytes img, size in length. */
static cogmaster_media media_for(const uint8_t *img, size_t size, uint32_t machine)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img;
    media.image_size = size;
    media.machine = machine;
    return media;
}

/* A new instance running the image bytes img, size in length. */
static cogmaster *load_image(const uint8_t *img, size_t size, uint32_t machine)
{
    cogmaster *m = make_instance();
    cogmaster_media media = media_for(img, size, machine);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* A new Master System instance over the 16 KiB ROM-only image, whose first
   byte is HALT so the program stands still. */
static cogmaster *load_rom_only(void)
{
    cogmaster *m = load_image(image, sizeof image, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_ROM_ONLY);
    CHECK_EQ_U64(m->cheats.count, 0u);
    return m;
}

/* One public add through the size-tagged struct. */
static cogmaster_status cheat_add(cogmaster *m, uint16_t address, uint8_t data, uint16_t compare)
{
    cogmaster_cheat c;
    memset(&c, 0, sizeof c);
    c.size = (uint32_t)sizeof c;
    c.address = address;
    c.data = data;
    c.compare = compare;
    return cogmaster_cheat_add(m, &c);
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

/* Every address the cartridge-read funnel can never patch is refused without
   changing the table, and the fixed capacity refuses the 65th code. Each
   address bound runs on an instance where that bound is the one that fires:
   $C000 needs a 64 KiB image so cart.size (65536) is not also crossed, and
   cart.size needs a 32 KiB image so $C000 is above both. */
static void test_cheat_bounds(void)
{
    /* The $C000 bound on a 64 KiB image: $BFFF is below both $C000 and
       cart.size and is accepted; $C000 is refused by the apply bound alone. */
    memset(image_64k, 0, sizeof image_64k);
    image_64k[0] = 0x76u; /* HALT */
    cogmaster *big = load_image(image_64k, sizeof image_64k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(big->cart.size, (uint32_t)sizeof image_64k);
    CHECK_EQ_U64(cheat_add(big, 0xBFFFu, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(big, 0xBFFFu), 0xAA);
    CHECK_EQ_U64(cheat_add(big, 0xC000u, 0xBBu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(big->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(big, 0xBFFFu), 0xAA);
    cogmaster_destroy(big);

    /* The cart.size bound on a 32 KiB image: 32767 is accepted, 32768 is
       refused although it is below $C000. */
    memset(image_32k, 0, sizeof image_32k);
    image_32k[0] = 0x76u; /* HALT */
    cogmaster *mid = load_image(image_32k, sizeof image_32k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(mid->cart.size, (uint32_t)sizeof image_32k);
    CHECK_EQ_U64(cheat_add(mid, 32767u, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(mid, 32767u), 0xAA);
    CHECK_EQ_U64(cheat_add(mid, 32768u, 0xBBu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(mid->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(mid, 32767u), 0xAA);
    cogmaster_destroy(mid);

    /* An SG-1000 profile answers its RAM window before the funnel, so no code
       can be patched on it. */
    memset(image_sg, 0, sizeof image_sg);
    image_sg[0] = 0x76u; /* HALT */
    cogmaster *sg = load_image(image_sg, sizeof image_sg, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(sg->machine, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(cheat_add(sg, 0x0000u, 0xAAu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(sg->cheats.count, 0u);
    cogmaster_destroy(sg);

    /* The argument and size-tag refusals, with one accepted code already in
       the table so the unchanged-table property is observable. */
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x01u;
    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0x55u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0x55u, 0x101u), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_cheat_add(NULL, NULL), COGMASTER_STATUS_ERR_ARGUMENT);
    cogmaster_cheat c;
    memset(&c, 0, sizeof c);
    c.size = (uint32_t)sizeof c;
    c.address = 0x0100u;
    c.data = 0x55u;
    c.compare = COGMASTER_CHEAT_ANY;
    CHECK_EQ_U64(cogmaster_cheat_add(NULL, &c), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_cheat_add(m, NULL), COGMASTER_STATUS_ERR_ARGUMENT);
    c.size = 11u; /* below the first published struct size */
    CHECK_EQ_U64(cogmaster_cheat_add(m, &c), COGMASTER_STATUS_ERR_STRUCT_SIZE);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0x55);
    cogmaster_destroy(m);

    /* Capacity: 64 distinct codes in an empty table are stored and the 65th
       is refused, leaving the first code's effect in place. */
    memset(image_64k, 0, sizeof image_64k);
    image_64k[0] = 0x76u; /* HALT */
    cogmaster *full = load_image(image_64k, sizeof image_64k, COGMASTER_MACHINE_SMS2);
    for (uint32_t i = 0u; i < COGMASTER_CHEAT_MAX; i++) {
        CHECK_EQ_U64(
            cheat_add(full, (uint16_t)(0x1000u + i * 2u), (uint8_t)(i + 1u), COGMASTER_CHEAT_ANY),
            COGMASTER_STATUS_OK);
    }
    CHECK_EQ_U64(full->cheats.count, COGMASTER_CHEAT_MAX);
    CHECK_EQ_HEX(cogmaster__bus_read(full, 0x1000u), 0x01);
    CHECK_EQ_U64(cheat_add(full, 0x2000u, 0xFEu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_U64(full->cheats.count, COGMASTER_CHEAT_MAX);
    CHECK_EQ_HEX(cogmaster__bus_read(full, 0x1000u), 0x01);
    cogmaster_destroy(full);
}

/* When several codes match one read the first in slot order wins, and a code
   whose compare byte fails is not a match, so a later matching code answers. */
static void test_cheat_tie_break(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0200] = 0x77u;
    image[0x0210] = 0x88u;

    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(cheat_add(m, 0x0200u, 0x11u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add(m, 0x0200u, 0x22u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0200u), 0x11);
    cogmaster_destroy(m);

    /* A first code whose compare equals the image byte xor $FF never matches,
       so the second, compare-free code at the same address answers. */
    m = load_rom_only();
    CHECK_EQ_U64(cheat_add(m, 0x0200u, 0x33u, (uint16_t)(0x77u ^ 0xFFu)), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add(m, 0x0200u, 0x44u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0200u), 0x44);
    cogmaster_destroy(m);
}

/* An SMS2 instance whose cartridge carries an SG RAM window is refused even at
   an address below $C000 and below cart.size, because sg_window_at answers
   before the mapper and would leave the code silently inert. The window is
   injected directly: the public load path computes one only when the probe's
   machine guess is SG-1000, and a forced SMS2 load overwrites that guess. On an
   instance whose window is NONE the same address is accepted, so the refusal
   is proved to be the window and not the size or $C000 bound. */
static void test_cheat_sg_window_refused(void)
{
    memset(image_64k, 0, sizeof image_64k);
    image_64k[0] = 0x76u; /* HALT */

    cogmaster *m = load_image(image_64k, sizeof image_64k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(m->machine, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_NONE);
    m->cart.sg_window = COGMASTER__SG_WINDOW_CASTLE;
    CHECK_EQ_U64(cheat_add(m, 0x8000u, 0xAAu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(m->cheats.count, 0u);
    cogmaster_destroy(m);

    m = load_image(image_64k, sizeof image_64k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_NONE);
    CHECK_EQ_U64(cheat_add(m, 0x8000u, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x8000u), 0xAA);
    cogmaster_destroy(m);
}

/* A successful load clears the table, a refused load preserves it, both reset
   kinds preserve it because the device stays in the slot, and clear empties it. */
static void test_cheat_lifecycle(void)
{
    memset(image_32k, 0, sizeof image_32k);
    image_32k[0] = 0x76u; /* HALT */
    image_32k[0x0300] = 0x5Au;

    cogmaster *m = load_image(image_32k, sizeof image_32k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cheat_add(m, 0x0300u, 0x99u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0300u), 0x99);

    /* The same media loads successfully and clears host input. */
    cogmaster_media media = media_for(image_32k, sizeof image_32k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 0u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0300u), 0x5A);

    /* A load the profile refuses returns before the clear, so the code stays. */
    CHECK_EQ_U64(cheat_add(m, 0x0300u, 0x99u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    media.machine = COGMASTER_MACHINE_GG;
    media.tv = COGMASTER_TV_PAL;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0300u), 0x99);
    cogmaster_destroy(m);

    /* Both reset kinds keep the code: the device stays in the slot. */
    m = load_image(image_32k, sizeof image_32k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cheat_add(m, 0x0300u, 0x99u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0300u), 0x99);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0300u), 0x99);

    /* Clear empties the table, is idempotent on an empty one, and refuses NULL. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 0u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0300u), 0x5A);
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_cheat_clear(NULL), COGMASTER_STATUS_ERR_ARGUMENT);
    cogmaster_destroy(m);
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        void (*run)(void);
    } cases[] = {
        {"substitutes", test_cheat_substitutes},
        {"bounds", test_cheat_bounds},
        {"tie_break", test_cheat_tie_break},
        {"sg_window_refused", test_cheat_sg_window_refused},
        {"lifecycle", test_cheat_lifecycle},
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
