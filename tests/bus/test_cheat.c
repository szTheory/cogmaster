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
#define IMAGE_SIZE_128K 131072u
#define FIXTURE_MAX (512u * 1024u)
#define SWEEP_SIZE 65536u
#define STATE_BUF 400000u

static uint8_t image[IMAGE_SIZE];
static uint8_t image_sg[IMAGE_SIZE_SG];
static uint8_t image_32k[IMAGE_SIZE_32K];
static uint8_t image_64k[IMAGE_SIZE_64K];
static uint8_t image_128k[IMAGE_SIZE_128K];
static uint8_t bios_buf[8192];
static uint8_t fixture_buf[FIXTURE_MAX];
static uint8_t baseline[SWEEP_SIZE];
static uint8_t state_s0[STATE_BUF];
static uint8_t state_s1[STATE_BUF];
static uint8_t state_s2[STATE_BUF];

/* The fixtures directory from argv, or NULL when the case needs no file. */
static const char *fixtures_dir;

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

/* The same, with an 8 KiB BIOS attached. */
static cogmaster *load_image_bios(const uint8_t *img, size_t size, uint32_t machine,
                                  const uint8_t *bios, size_t bios_size)
{
    cogmaster *m = make_instance();
    cogmaster_media media = media_for(img, size, machine);
    media.bios = bios;
    media.bios_size = bios_size;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* A new instance running the named fixture from the fixtures directory under
   the caller's machine. */
static cogmaster *load_fixture_machine(const char *name, uint32_t machine)
{
    char path[4096];
    if (fixtures_dir == NULL) {
        fprintf(stderr, "cheat: no fixtures directory for %s\n", name);
        check_failures++;
        return NULL;
    }
    int written = snprintf(path, sizeof path, "%s/%s", fixtures_dir, name);
    if (written < 0 || (size_t)written >= sizeof path) {
        fprintf(stderr, "cheat: fixture path too long: %s/%s\n", fixtures_dir, name);
        check_failures++;
        return NULL;
    }
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "cheat: missing fixture %s\n", path);
        check_failures++;
        return NULL;
    }
    size_t n = fread(fixture_buf, 1u, sizeof fixture_buf, f);
    fclose(f);
    if (n == 0u) {
        fprintf(stderr, "cheat: cannot read fixture %s\n", path);
        check_failures++;
        return NULL;
    }
    return load_image(fixture_buf, n, machine);
}

/* The same, as the Master System 2 profile every existing case runs. */
static cogmaster *load_fixture(const char *name)
{
    return load_fixture_machine(name, COGMASTER_MACHINE_SMS2);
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

/* One public add of the given kind through the size-tagged struct. */
static cogmaster_status cheat_add_kind(cogmaster *m, uint16_t address, uint8_t data,
                                       uint16_t compare, uint32_t kind)
{
    cogmaster_cheat c;
    memset(&c, 0, sizeof c);
    c.size = (uint32_t)sizeof c;
    c.address = address;
    c.data = data;
    c.compare = compare;
    c.kind = kind;
    return cogmaster_cheat_add(m, &c);
}

/* One registered code changes the byte a CPU cartridge read and a peek return;
   a compare that matches substitutes, an absent compare substitutes, an
   unmatched address still reads the image. The same substitution holds on
   every profile the cartridge answer reaches: SMS2 fast, SMS2 behind an 8 KiB
   BIOS whose byte at $0100 is $FF (the SMS2 ANDs the two outputs, so the
   substituted byte survives), and a 32 KiB Game Gear image. An SG-1000 refuses
   the add instead, because its RAM window answers before the cartridge. */
static void test_cheat_substitutes(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x01u;
    image[0x0102] = 0x33u;

    cogmaster *m = load_rom_only();

    struct cogmaster__cheat_code a = {0x0100u, 0xAAu, 0x01u, 1u, 0u};
    CHECK_EQ_U64(cogmaster__cheat_add(m, &a), COGMASTER__CHEAT_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);

    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0xAA);
    /* A neighbouring address that no code names still reads its image byte. */
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0101u), 0x00);

    struct cogmaster__cheat_code b = {0x0102u, 0x55u, 0u, 0u, 0u};
    CHECK_EQ_U64(cogmaster__cheat_add(m, &b), COGMASTER__CHEAT_OK);
    CHECK_EQ_U64(m->cheats.count, 2u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0102u), 0x55);

    cogmaster_destroy(m);

    /* SMS2 with an 8 KiB BIOS: the BIOS boot leaves $3E at $E0 with the
       cartridge hidden, so the write below enables both, and the SMS2 ANDs
       the cartridge output with the BIOS byte $FF, which keeps $AA. */
    memset(bios_buf, 0xFF, sizeof bios_buf);
    m = load_image_bios(image, sizeof image, COGMASTER_MACHINE_SMS2, bios_buf, sizeof bios_buf);
    CHECK_EQ_U64(m->bios.size, (uint32_t)sizeof bios_buf);
    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0xAAu, 0x01u), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0x3Eu, 0x00u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    cogmaster_destroy(m);

    /* A Game Gear over a 32 KiB image. */
    memset(image_32k, 0, sizeof image_32k);
    image_32k[0] = 0x76u; /* HALT */
    image_32k[0x0100] = 0x01u;
    m = load_image(image_32k, sizeof image_32k, COGMASTER_MACHINE_GG);
    CHECK_EQ_U64(m->machine, COGMASTER_MACHINE_GG);
    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0xAAu, 0x01u), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    cogmaster_destroy(m);

    /* An SG-1000 profile refuses the add: the window answers before the
       cartridge answer, so a code there can never be applied. */
    memset(image_sg, 0, sizeof image_sg);
    image_sg[0] = 0x76u; /* HALT */
    m = load_image(image_sg, sizeof image_sg, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(cheat_add(m, 0x0000u, 0xAAu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(m->cheats.count, 0u);
    cogmaster_destroy(m);
}

/* A code whose compare byte differs from the image byte never matches, and a
   code at another address never touches this one: both reads return the image
   byte. */
static void test_cheat_no_match(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x11u;
    image[0x0102] = 0x22u;
    cogmaster *m = load_rom_only();

    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0xAAu, 0x00u), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0x11);

    CHECK_EQ_U64(cheat_add(m, 0x0200u, 0xBBu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0102u), 0x22);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0x11);
    cogmaster_destroy(m);
}

/* With $3E bit 6 set the cartridge is off, so a matching code cannot answer;
   clearing the bit restores both the cartridge and the substitution. */
static void test_cheat_cart_off(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x11u;
    cogmaster *m = load_rom_only();

    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0x3Eu, 0x40u);
    CHECK_EQ_U64(m->io.mem_ctrl, 0x40u);
    CHECK(cogmaster__bus_read(m, 0x0100u) != 0xAAu);
    cogmaster__bus_out(m, 0x3Eu, 0x00u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    cogmaster_destroy(m);
}

/* A peek observes the substituted byte without reading the bus: the beam
   position, the first-fault state and every counter stay as they were. */
static void test_cheat_peek(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x11u;
    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);

    uint32_t t = m->bus.t;
    uint32_t fault_present = m->fault_present;
    struct cogmaster__counters counters = m->counters;
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0xAA);
    CHECK_EQ_U64(m->bus.t, t);
    CHECK_EQ_U64(m->fault_present, fault_present);
    CHECK(memcmp(&m->counters, &counters, sizeof counters) == 0);
    cogmaster_destroy(m);
}

/* A substituted read is not a fault and leaves the first-fault record as it
   was. */
static void test_cheat_no_fault(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x11u;
    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(cheat_add(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);

    struct cogmaster__fault before = m->fault;
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    CHECK_EQ_U64(m->fault_present, 0u);
    CHECK(memcmp(&m->fault, &before, sizeof before) == 0);
    cogmaster_destroy(m);
}

/* An enabled Sega cartridge-RAM read at $8000 substitutes, and with $FFFC b3
   clear the same read answers the image again: the substitution sits on the
   cartridge answer, not on the cartridge-RAM branch. The image is 128 KiB so
   cart.size does not refuse the $8000 add. */
static void test_cheat_cart_ram(void)
{
    static const uint8_t magic[8] = {0x54u, 0x4Du, 0x52u, 0x20u, 0x53u, 0x45u, 0x47u, 0x41u};
    memset(image_128k, 0xFF, sizeof image_128k);
    image_128k[0] = 0x76u; /* HALT */
    memcpy(image_128k + 0x7FF0u, magic, sizeof magic);

    cogmaster *m = load_image(image_128k, sizeof image_128k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_SEGA);
    CHECK_EQ_U64(m->cart.size, (uint32_t)sizeof image_128k);

    cogmaster__bus_write(m, 0xFFFCu, 0x08u);
    CHECK_EQ_U64(m->mapper.ctrl & 0x08u, 0x08u);
    /* With cartridge RAM enabled the board answers its (zeroed) RAM byte. */
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x8000u), 0x00);
    CHECK_EQ_U64(cheat_add(m, 0x8000u, 0xA5u, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x8000u), 0xA5);

    /* Clearing b3 answers the image byte at $8000 instead, and the
       substitution sits above that answer too. */
    cogmaster__bus_write(m, 0xFFFCu, 0x00u);
    CHECK_EQ_U64(m->mapper.ctrl & 0x08u, 0u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x8000u), 0xA5);
    /* With the table cleared the board's own answer is visible: the image's
       $FF, not cartridge RAM. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x8000u), 0xFF);
    cogmaster_destroy(m);
}

/* The banked Sega board substitutes at $4400 only while the code's compare
   matches the mapped bank's stamp, and a code at $0000 changes the fixed first
   1 KiB whatever slot 1 maps. */
static void test_cheat_bank(void)
{
    cogmaster *m = load_fixture("mapper_sega.sms");
    if (m == NULL) {
        return;
    }
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_SEGA);
    CHECK_EQ_U64(m->cart.pages, 32u);

    m->mapper.bank[1] = 5u;
    CHECK_EQ_U64(cheat_add(m, 0x4400u, 0xA5u, 5u), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x4400u), 0xA5);

    m->mapper.bank[1] = 6u;
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x4400u), 0x06);

    m->mapper.bank[1] = 5u;
    CHECK_EQ_U64(cheat_add(m, 0x0000u, 0x5Au, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0000u), 0x5A);
    cogmaster_destroy(m);
}

/* A patched instruction operand changes execution: the program stores 2 where
   it stores 1 with no code. The image is 1 KiB ROM-only, the smallest
   accepted. */
static void test_cheat_fetch(void)
{
    static const uint8_t prog[] = {0x3Eu, 0x01u, 0x32u, 0x00u, 0xC0u, 0x76u};

    memset(image_sg, 0, sizeof image_sg);
    memcpy(image_sg, prog, sizeof prog);
    cogmaster *m = load_image(image_sg, sizeof image_sg, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_ROM_ONLY);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x01);
    cogmaster_destroy(m);

    memset(image_sg, 0, sizeof image_sg);
    memcpy(image_sg, prog, sizeof prog);
    m = load_image(image_sg, sizeof image_sg, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cheat_add(m, 0x0001u, 0x02u, 0x01u), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x02);
    cogmaster_destroy(m);
}

/* A full 64-code table cannot read outside itself: every one of the 65,536
   addresses returns its expected byte, patched where a code names it and its
   baseline byte everywhere else, with no fault. */
static void test_cheat_sweep(void)
{
    memset(image, 0, sizeof image);
    for (uint32_t i = 0u; i < sizeof image; i++) {
        image[i] = (uint8_t)(i * 7u + 3u);
    }
    image[0] = 0x76u; /* HALT */

    cogmaster *m = load_rom_only();
    for (uint32_t a = 0u; a < SWEEP_SIZE; a++) {
        baseline[a] = (uint8_t)cogmaster_peek(m, COGMASTER_SPACE_BUS, a);
    }
    cogmaster_destroy(m);

    m = load_rom_only();
    for (uint32_t i = 0u; i < COGMASTER_CHEAT_MAX; i++) {
        uint16_t addr = (uint16_t)(0x0100u + i * 0x0040u);
        CHECK_EQ_U64(cheat_add(m, addr, (uint8_t)(baseline[addr] ^ 0xFFu), COGMASTER_CHEAT_ANY),
                     COGMASTER_STATUS_OK);
    }
    CHECK_EQ_U64(m->cheats.count, COGMASTER_CHEAT_MAX);

    for (uint32_t a = 0u; a < SWEEP_SIZE; a++) {
        uint8_t want = baseline[a];
        if (a >= 0x0100u && a <= 0x0100u + (COGMASTER_CHEAT_MAX - 1u) * 0x0040u &&
            ((a - 0x0100u) % 0x0040u) == 0u) {
            want = (uint8_t)(baseline[a] ^ 0xFFu);
        }
        uint8_t got = (uint8_t)cogmaster_peek(m, COGMASTER_SPACE_BUS, a);
        if (got != want) {
            fprintf(stderr, "sweep: address $%04X returned $%02X, expected $%02X\n", (unsigned)a,
                    (unsigned)got, (unsigned)want);
            check_failures++;
            break;
        }
    }
    CHECK_EQ_U64(m->fault_present, 0u);
    cogmaster_destroy(m);
}

/* Every address the cartridge-read funnel can never patch is refused without
   changing the table, and the fixed capacity refuses the 65th code. Each
   address bound runs on an instance where that bound is the one that fires:
   $C000 needs a 64 KiB image so cart.size (65536) is not also crossed, and
   cart.size needs a 32 KiB ROM-only image so $C000 is above both. A 32 KiB
   banked image proves $8000 stays patchable, because its mapper answers real
   ROM there through the bank table. */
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

    /* The cart.size bound on a 32 KiB ROM-only image: 32767 is accepted, 32768
       is refused although it is below $C000. */
    memset(image_32k, 0, sizeof image_32k);
    image_32k[0] = 0x76u; /* HALT */
    cogmaster *mid = load_image(image_32k, sizeof image_32k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(mid->cart.board, COGMASTER__BOARD_ROM_ONLY);
    CHECK_EQ_U64(mid->cart.size, (uint32_t)sizeof image_32k);
    CHECK_EQ_U64(cheat_add(mid, 32767u, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(mid, 32767u), 0xAA);
    CHECK_EQ_U64(cheat_add(mid, 32768u, 0xBBu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(mid->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(mid, 32767u), 0xAA);
    cogmaster_destroy(mid);

    /* A 32 KiB Codemasters image is a banked board with two pages: slot 2
       powers up on page 0, so $8000 reads real ROM and an add there is
       accepted even though 32768 is the image size. The apply bound still
       refuses $C000. */
    memset(image_32k, 0, sizeof image_32k);
    image_32k[0] = 0x11u;
    image_32k[0x7FE0u] = 2u;    /* two 16 KiB pages */
    image_32k[0x7FE3u] = 0x93u; /* a 1993 header year */
    cogmaster *cm = load_image(image_32k, sizeof image_32k, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cm->cart.board, COGMASTER__BOARD_CODEMASTERS);
    CHECK_EQ_U64(cm->cart.pages, 2u);
    CHECK_EQ_HEX(cogmaster_peek(cm, COGMASTER_SPACE_BUS, 0x8000u), 0x11);
    CHECK_EQ_U64(cheat_add(cm, 0x8000u, 0xAAu, COGMASTER_CHEAT_ANY), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(cm, 0x8000u), 0xAA);
    CHECK_EQ_U64(cheat_add(cm, 0xC000u, 0xBBu, COGMASTER_CHEAT_ANY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(cm->cheats.count, 1u);
    cogmaster_destroy(cm);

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

/* The interrupt apply point: an accepted $0038 vector (IM 0 or IM 1) writes
   every X-Terminator byte through the work-RAM seam before the guest handler's
   first instruction; an accepted IM 2 vector reads its own table and writes
   nothing. The handler copies the byte at $C100 to $C200 and halts, so the
   write order is visible: the byte is patched before the copy reads it. */
static void cheat_kind_interrupt(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u;      /* HALT */
    image[0x0038] = 0x3Au; /* LD A,($C100) */
    image[0x0039] = 0x00u;
    image[0x003A] = 0xC1u;
    image[0x003B] = 0x32u; /* LD ($C200),A */
    image[0x003C] = 0x00u;
    image[0x003D] = 0xC2u;
    image[0x003E] = 0x76u; /* HALT */

    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    m->z80.pc = 0x0100u;
    m->z80.sp = 0x8000u;
    m->z80.iff1 = 1u;
    m->z80.iff2 = 1u;
    m->z80.im = 1u;
    m->z80.int_line = 1u;

    /* Acceptance takes the $0038 vector and writes the byte before the
       handler's first instruction reads it. */
    cogmaster__z80_step(m);
    CHECK_EQ_HEX(m->z80.pc, 0x0038u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u), 0x42);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC200u), 0x00);
    cogmaster__z80_step(m); /* LD A,($C100) */
    cogmaster__z80_step(m); /* LD ($C200),A */
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC200u), 0x42);
    cogmaster_destroy(m);

    /* IM 2 reads the vector at I<<8 | $FF and never runs the $0038 handler,
       so the same code writes nothing. */
    memset(image, 0, sizeof image);
    image[0] = 0x76u;      /* HALT */
    image[0x20FF] = 0x00u; /* the vector at I<<8 | $FF points to $0300 */
    image[0x2100] = 0x03u;

    m = load_rom_only();
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    m->z80.pc = 0x0100u;
    m->z80.sp = 0x8000u;
    m->z80.i = 0x20u;
    m->z80.iff1 = 1u;
    m->z80.iff2 = 1u;
    m->z80.im = 2u;
    m->z80.int_line = 1u;

    cogmaster__z80_step(m);
    CHECK_EQ_HEX(m->z80.pc, 0x0300u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u), 0x00);
    cogmaster_destroy(m);
}

/* The one table holds all three kinds under one capacity with kind-aware
   bounds. A Pro Action Replay add is accepted only inside work RAM; an
   X-Terminator add shares that interval and its own counter; a Game Genie add
   keeps its shipped bounds and the SG RAM-window refusal, while the SG-1000
   profile refusal stays shared. A 12-byte legacy caller is a Game Genie add.
   A stored work-RAM entry is inert on the read path, and clear empties a table
   holding every kind. */
static void test_cheat_kind(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x01u;

    /* The work-RAM interval on a 16 KiB ROM-only image: $C000 and $DFFF are
       inside it, $BFFF and $E000 outside. The image is smaller than $C000, so
       the accepted adds also prove the image-size rule is Game Genie only. */
    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(cheat_add_kind(m, 0xC000u, 0x42u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_U64(cheat_add_kind(m, 0xDFFFu, 0x43u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 2u);
    CHECK_EQ_U64(cheat_add_kind(m, 0xBFFFu, 0x44u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(cheat_add_kind(m, 0xE000u, 0x45u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(m->cheats.count, 2u);

    /* A Game Genie add at $C000 is still refused, and the ROM_ONLY image-size
       rule still refuses $8000 on this 16 KiB image, while a Pro Action Replay
       add at $C000 is accepted on the same instance. */
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC000u, 0x46u, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x8000u, 0x47u, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x48u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 3u);
    cogmaster_destroy(m);

    /* On a 64 KiB image with an SG RAM window injected, a Game Genie add at
       $8000 is refused by the window while a Pro Action Replay add at $C000 is
       accepted: the window refusal is Game Genie only. */
    memset(image_64k, 0, sizeof image_64k);
    image_64k[0] = 0x76u; /* HALT */
    m = load_image(image_64k, sizeof image_64k, COGMASTER_MACHINE_SMS2);
    m->cart.sg_window = COGMASTER__SG_WINDOW_CASTLE;
    CHECK_EQ_U64(cheat_add_kind(m, 0xC000u, 0x55u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x8000u, 0x56u, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(m->cheats.count, 1u);
    cogmaster_destroy(m);

    /* The SG-1000 profile refusal stays shared: a Pro Action Replay add is
       refused exactly as a Game Genie add is. */
    memset(image_sg, 0, sizeof image_sg);
    image_sg[0] = 0x76u; /* HALT */
    m = load_image(image_sg, sizeof image_sg, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC000u, 0x57u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(m->cheats.count, 0u);
    cogmaster_destroy(m);

    /* A 12-byte legacy caller with kind 1 is a Game Genie add: it is accepted at
       $0100 and substitutes on the bus read, and refused at $C000 because the
       untagged kind reads as its zero default. */
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    image[0x0100] = 0x01u;
    m = load_rom_only();
    cogmaster_cheat legacy;
    memset(&legacy, 0, sizeof legacy);
    legacy.size = 12u;
    legacy.address = 0x0100u;
    legacy.data = 0xAAu;
    legacy.compare = COGMASTER_CHEAT_ANY;
    legacy.kind = COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &legacy), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    legacy.address = 0xC000u;
    legacy.size = 12u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &legacy), COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(m->cheats.count, 1u);
    cogmaster_destroy(m);

    /* An unknown kind and a work-RAM compare are both arguments, and neither
       adds. */
    m = load_rom_only();
    CHECK_EQ_U64(cheat_add_kind(m, 0x0100u, 0x60u, COGMASTER_CHEAT_ANY, 3u),
                 COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(m->cheats.count, 0u);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x61u, 0x01u, COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(m->cheats.count, 0u);

    /* One capacity for both kinds: 63 Game Genie entries and one Pro Action
       Replay entry fill the table, and the 65th entry of either kind is refused
       transactionally, leaving the first code's effect in place. */
    for (uint32_t i = 0u; i < COGMASTER_CHEAT_MAX - 1u; i++) {
        CHECK_EQ_U64(cheat_add_kind(m, (uint16_t)(0x1000u + i * 2u), (uint8_t)(i + 1u),
                                    COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
                     COGMASTER_STATUS_OK);
    }
    CHECK_EQ_U64(cheat_add_kind(m, 0xC000u, 0x62u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, COGMASTER_CHEAT_MAX);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x2000u, 0x70u, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x71u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_U64(m->cheats.count, COGMASTER_CHEAT_MAX);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x1000u), 0x01);

    /* A stored Pro Action Replay entry is inert: a cartridge read at its
       work-RAM address answers RAM, not the stored data, and a Game Genie
       substitution is unchanged with the Pro Action Replay entry before or
       after it in slot order. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x55u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    CHECK(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u) != 0x55);
    cogmaster_destroy(m);

    m = load_rom_only();
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x55u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    CHECK(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u) != 0x55);

    /* Clear accepts a table holding both kinds: it returns OK, empties it, and
       a fresh Pro Action Replay add still succeeds. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 0u);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC000u, 0x56u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 2u);
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 0u);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC000u, 0x57u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);

    /* The X-Terminator is the third kind: a work-RAM write admitted only inside
       $C000-$DFFF, refusing a compare, with its own counter. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC000u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);
    CHECK_EQ_U64(m->cheats.par_count, 0u);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xDFFFu, 0x43u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 2u);
    CHECK_EQ_U64(m->cheats.xt_count, 2u);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xBFFFu, 0x44u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xE000u, 0x45u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x46u, 0x01u, COGMASTER__CHEAT_KIND_X_TERMINATOR),
                 COGMASTER_STATUS_ERR_ARGUMENT);
    /* The compare refusal precedes the address bound: an out-of-range address
       with a compare is still an argument refusal, not a range refusal. */
    CHECK_EQ_U64(cheat_add_kind(m, 0xBFFFu, 0x47u, 0x01u, COGMASTER__CHEAT_KIND_X_TERMINATOR),
                 COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(m->cheats.count, 2u);
    CHECK_EQ_U64(m->cheats.xt_count, 2u);

    /* An X-Terminator entry is inert on the read funnel: work RAM holds the
       boot signature $AB at $C000, not the stored byte, and a Game Genie
       substitution beside it still runs. */
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0xAB);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);
    CHECK_EQ_U64(m->cheats.count, 3u);

    /* The Pro Action Replay frame writer leaves the X-Terminator bytes alone;
       the interrupt helper writes them. */
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0xAB);
    cogmaster__cheat_write_ram_interrupt(m);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x42);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xDFFFu), 0x43);

    /* Clear zeroes the third kind's counter too. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.xt_count, 0u);
    CHECK_EQ_U64(m->cheats.par_count, 0u);
    CHECK_EQ_U64(m->cheats.count, 0u);
    cogmaster_destroy(m);

    /* The SG-1000 profile refusal is shared with the third kind. */
    memset(image_sg, 0, sizeof image_sg);
    image_sg[0] = 0x76u; /* HALT */
    m = load_image(image_sg, sizeof image_sg, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC000u, 0x58u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(m->cheats.xt_count, 0u);
    CHECK_EQ_U64(m->cheats.count, 0u);
    cogmaster_destroy(m);

    /* One capacity holds all three kinds: 63 Game Genie entries plus one
       X-Terminator entry fill the table, and the 65th of either kind is a
       capacity refusal that bumps no counter. */
    m = load_rom_only();
    for (uint32_t i = 0u; i < COGMASTER_CHEAT_MAX - 1u; i++) {
        CHECK_EQ_U64(cheat_add_kind(m, (uint16_t)(0x1000u + i * 2u), (uint8_t)(i + 1u),
                                    COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
                     COGMASTER_STATUS_OK);
    }
    CHECK_EQ_U64(m->cheats.xt_count, 0u);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC000u, 0x63u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, COGMASTER_CHEAT_MAX);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x2000u, 0x72u, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x73u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_U64(m->cheats.count, COGMASTER_CHEAT_MAX);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x1000u), 0x01);
    cogmaster_destroy(m);

    /* Both reset kinds preserve the table and its counter; a successful load
       clears them. */
    m = load_rom_only();
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x64u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 1u);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);
    cogmaster_media reload = media_for(image, sizeof image, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cogmaster_load(m, &reload), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 0u);
    CHECK_EQ_U64(m->cheats.xt_count, 0u);
    cogmaster_destroy(m);

    cheat_kind_interrupt();
}

/* One stored Pro Action Replay entry writes its byte to work RAM on the next
   frame, at the frame origin, and nothing before it: absent before the first
   run, visible afterwards through peek and the exported RAM, restored after a
   host poke, and absent again after clear. The write records no fault, moves
   no beam, advances no counter and leaves the bus last-data byte as the last
   CPU cycle set it. A guest store to the same byte in the same frame wins,
   because it runs after the frame-origin write. */
static void test_cheat_write_frame(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */

    cogmaster *m = load_rom_only();
    uint8_t *ram = NULL;
    size_t ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK(ram_length >= 0x0101u);

    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.par_count, 1u);
    CHECK_EQ_HEX(ram[0x0100], 0x00);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u), 0x00);

    cogmaster_run_result result;
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u), 0x42);
    CHECK_EQ_HEX(ram[0x0100], 0x42);
    CHECK_EQ_HEX(m->ram[0x0100u & m->ram_mask], 0x42);
    CHECK_EQ_U64(m->fault_present, 0u);
    CHECK_EQ_U64(m->frame, 1u);

    /* The write neither records a fault, moves the beam, advances time, changes
       a counter nor touches the bus last-data byte. Leave the bus one access
       behind m->ticks, as it stands between Z80 accesses: a stray bus_sync
       inside the write would consume that delta and move the beam, and a write
       that advances no time leaves m->ticks itself unchanged. */
    m->bus.data = 0x5Au;
    m->ticks += 4u;
    uint64_t ticks = m->ticks;
    uint64_t at = m->bus.at;
    uint32_t line = m->bus.line;
    uint32_t t = m->bus.t;
    struct cogmaster__counters counters = m->counters;
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(m->bus.data, 0x5A);
    CHECK_EQ_U64(m->ticks, ticks);
    CHECK_EQ_U64(m->bus.at, at);
    CHECK_EQ_U64(m->bus.line, line);
    CHECK_EQ_U64(m->bus.t, t);
    CHECK(memcmp(&m->counters, &counters, sizeof counters) == 0);
    CHECK_EQ_U64(m->fault_present, 0u);

    /* A host poke between frames is overwritten by the next frame's write. */
    ram[0x0100] = 0x77u;
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x42);

    /* Clear stops the writes immediately: a byte poked afterwards survives. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.par_count, 0u);
    ram[0x0100] = 0x77u;
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x77);
    cogmaster_destroy(m);

    /* The write runs at the frame origin, before the frame's CPU: the guest
       stores $01 to the same work-RAM byte later in the frame, so its store
       wins and the byte is $01 at the frame boundary. A write moved after the
       CPU would leave the code's $42. */
    static const uint8_t prog[] = {0x3Eu, 0x01u, 0x32u, 0x00u, 0xC1u, 0x76u};
    memset(image_sg, 0, sizeof image_sg);
    memcpy(image_sg, prog, sizeof prog);
    cogmaster *guest = load_image(image_sg, sizeof image_sg, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cheat_add_kind(guest, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(guest, NULL), COGMASTER_STATUS_OK);
    uint8_t *guest_ram = NULL;
    size_t guest_ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(guest, &guest_ram, &guest_ram_length),
                 COGMASTER_STATUS_OK);
    CHECK(guest_ram != NULL);
    CHECK(guest_ram_length >= 0x0101u);
    CHECK_EQ_HEX(guest_ram[0x0100], 0x01);
    cogmaster_destroy(guest);
}

/* The write's selection rules: $3E bit 4 leaves work RAM deselected and the
   write lands nowhere; a window that does not cover the address does not block
   work RAM; and a window that does cover it holds the byte in the window's own
   buffer, visible through peek rather than shadowed. The last case injects the
   table entry directly, the injected-test state the window-aware seam exists
   for: a public Pro Action Replay add on an SG-1000 profile is refused. */
static void test_cheat_write_select(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */

    /* $3E bit 4 set: the RAM chip is deselected and the byte stays put. */
    cogmaster *m = load_rom_only();
    uint8_t *ram = NULL;
    size_t ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0x3Eu, 0x10u);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0x10);
    ram[0x0100] = 0x11u;
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(ram[0x0100], 0x11);
    cogmaster__bus_out(m, 0x3Eu, 0x00u);
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(ram[0x0100], 0x42);
    cogmaster_destroy(m);

    /* A Castle window covers $8000-$9FFF only, so $C000 is still work RAM. */
    memset(image_64k, 0, sizeof image_64k);
    image_64k[0] = 0x76u; /* HALT */
    m = load_image(image_64k, sizeof image_64k, COGMASTER_MACHINE_SMS2);
    m->cart.sg_window = COGMASTER__SG_WINDOW_CASTLE;
    CHECK_EQ_U64(cheat_add_kind(m, 0xC000u, 0x5Au, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    ram = NULL;
    ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(ram[0], 0x5A);
    cogmaster_destroy(m);

    /* Dahjee B's window covers $C000-$FFFF, so the byte lands in the board's
       own buffer, which is what the exported RAM returns on that profile. */
    m = load_fixture_machine("sg_board_dahjee_b.sg", COGMASTER_MACHINE_SG1000);
    if (m == NULL) {
        return;
    }
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_DAHJEE_B);
    CHECK(m->cart.ram != NULL);
    m->cheats.code[0].address = 0xC000u;
    m->cheats.code[0].data = 0x99u;
    m->cheats.code[0].compare = 0u;
    m->cheats.code[0].has_compare = 0u;
    m->cheats.code[0].kind = COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY;
    m->cheats.count = 1u;
    m->cheats.par_count = 1u;
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x99);
    ram = NULL;
    ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK_EQ_HEX(ram[0], 0x99);
    cogmaster_destroy(m);
}

/* Slot order and the kind filter: two entries at one address leave the later
   slot's byte, an adjacent address keeps its own, a Game Genie entry writes no
   RAM, the bus last-data byte and the counters do not move, the read tie-break
   is unchanged, and a cleared table writes nothing. */
static void test_cheat_write_order(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */

    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x11u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0x0100u, 0xAAu, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_GAME_GENIE),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x22u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cheat_add_kind(m, 0xC101u, 0x33u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.count, 4u);
    CHECK_EQ_U64(m->cheats.par_count, 3u);

    uint8_t *ram = NULL;
    size_t ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    m->bus.data = 0x5Au;
    uint32_t count = m->cheats.count;
    uint32_t par_count = m->cheats.par_count;
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(ram[0x0100], 0x22);
    CHECK_EQ_HEX(ram[0x0101], 0x33);
    CHECK_EQ_HEX(m->bus.data, 0x5A);
    CHECK_EQ_U64(m->fault_present, 0u);
    CHECK_EQ_U64(m->cheats.count, count);
    CHECK_EQ_U64(m->cheats.par_count, par_count);

    /* The read path's first-match tie-break did not move with the write. */
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x0100u), 0xAA);

    /* A cleared table writes nothing: a poked byte survives. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    ram[0x0100] = 0x77u;
    cogmaster__cheat_write_ram(m);
    CHECK_EQ_HEX(ram[0x0100], 0x77);
    cogmaster_destroy(m);
}

/* A state load re-applies every active Pro Action Replay entry immediately
   after the restored $3E is decoded: the patch is present with no frame
   between the load and the read, a state saved with work RAM deselected
   restores that selection and writes nothing until work RAM is selected again,
   a replayed frame leaves the byte unchanged, a second instance never inherits
   the first instance's codes, and a load with an empty table leaves every
   restored byte untouched. */
static void test_cheat_reapply(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */

    cogmaster *m = load_rom_only();
    uint8_t *ram = NULL;
    size_t ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK(ram_length >= 0x0101u);
    size_t state_size = cogmaster_state_size(m);
    CHECK(state_size > 0u);
    CHECK(state_size <= STATE_BUF);
    uint8_t ctrl0 = m->io.mem_ctrl;

    /* S0: frame 0, every RAM byte zero, no code in the table. */
    CHECK_EQ_U64(cogmaster_state_save(m, state_s0, STATE_BUF), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x00);

    CHECK_EQ_U64(cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY,
                                COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.par_count, 1u);
    CHECK_EQ_HEX(ram[0x0100], 0x00);

    /* One frame writes the byte. */
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x42);

    /* The load re-applies after the restored $3E is decoded, so the patch is
       present with no frame between the load and the read. */
    ram[0x0100] = 0x11u;
    CHECK_EQ_U64(cogmaster_state_load(m, state_s0, state_size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->io.mem_ctrl, ctrl0);
    CHECK_EQ_HEX(ram[0x0100], 0x42);

    /* A rewind is the load plus replayed frames: the byte is unchanged. */
    CHECK_EQ_U64(cogmaster_state_load(m, state_s0, state_size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x42);

    /* With $3E bit 4 set work RAM is deselected and the frame writes nothing. */
    cogmaster__bus_out(m, 0x3Eu, 0x10u);
    CHECK_EQ_U64(m->io.mem_ctrl, 0x10u);
    ram[0x0100] = 0x11u;
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x11);

    /* S1 keeps that deselection. */
    CHECK_EQ_U64(cogmaster_state_save(m, state_s1, STATE_BUF), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0x3Eu, 0x00u);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x42);

    /* Loading S1 re-applies against the restored $3E, so the deselected state
       keeps its byte until work RAM is selected again. */
    CHECK_EQ_U64(cogmaster_state_load(m, state_s1, state_size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->io.mem_ctrl, 0x10u);
    CHECK_EQ_HEX(ram[0x0100], 0x11);
    cogmaster__bus_out(m, 0x3Eu, 0x00u);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x42);

    /* Run-ahead: a second instance owns its own table and never receives the
       first instance's write. */
    cogmaster *second = load_rom_only();
    uint8_t *ram2 = NULL;
    size_t ram2_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(second, &ram2, &ram2_length), COGMASTER_STATUS_OK);
    CHECK(ram2 != NULL);
    CHECK(ram2_length >= 0x0101u);
    CHECK_EQ_U64(second->cheats.par_count, 0u);
    CHECK_EQ_U64(cogmaster_run_frame(second, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram2[0x0100], 0x00);
    CHECK_EQ_HEX(ram[0x0100], 0x42);
    cogmaster_destroy(second);

    /* A zero-count load leaves the restored bytes alone: S2 holds $55, which
       the code's own data would overwrite if a stale re-apply ran. */
    ram[0x0100] = 0x55u;
    CHECK_EQ_U64(cogmaster_state_save(m, state_s2, STATE_BUF), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.par_count, 0u);
    ram[0x0100] = 0x11u;
    CHECK_EQ_U64(cogmaster_state_load(m, state_s2, state_size), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x55);

    /* An X-Terminator entry re-applies at load too, but as a host-load write,
       not the device's interrupt. S0 restores every RAM byte zero and $3E
       zero, so a load with the entry active lands the byte with no frame. */
    /* xt-reapply-3e */
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER_CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);
    ram[0x0100] = 0x11u;
    CHECK_EQ_U64(cogmaster_state_load(m, state_s0, state_size), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], 0x42);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);

    /* The load honours the restored $3E: with bit 4 set the load restores the
       deselected byte untouched. Setting $3E before the load would be
       overwritten by the restored value, so save the deselected state first. */
    cogmaster__bus_out(m, 0x3Eu, 0x10u);
    ram[0x0100] = 0x33u;
    CHECK_EQ_U64(cogmaster_state_save(m, state_s1, STATE_BUF), COGMASTER_STATUS_OK);
    ram[0x0100] = 0x11u;
    CHECK_EQ_U64(cogmaster_state_load(m, state_s1, state_size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->io.mem_ctrl, 0x10u);
    CHECK_EQ_HEX(ram[0x0100], 0x33);

    /* The interrupt writer is a different event: once work RAM is selected it
       lands the byte directly. */
    cogmaster__bus_out(m, 0x3Eu, 0x00u);
    cogmaster__cheat_write_ram_interrupt(m);
    CHECK_EQ_HEX(ram[0x0100], 0x42);
    cogmaster_destroy(m);
}

/* The interrupt-apply gate: the $0038 write runs only when the CPU accepts the
   $0038 vector with IFF1 set and /INT asserted, from either enabled source (the
   frame interrupt at R1 bit 5, or the line interrupt at R0 bit 4), and never at
   an IM 2 vector; the shared work-RAM seam honours the $3E bit-4 deselection and
   moves no tick, beam, counter, fault or bus last-data byte. The shared seam's
   Pro Action Replay window branch is covered by bus.cheat.write_select; no
   X-Terminator window entry is reachable through the public add path because
   the SG-1000 profile is refused. */
static void test_cheat_xt_gates(void)
{
    /* xt-gates */
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */

    /* IFF1 clear: the interrupt line is high but the CPU has masked
       interrupts, so it takes no vector and the write does not run. */
    cogmaster *m = load_rom_only();
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    m->z80.pc = 0x0100u;
    m->z80.sp = 0x8000u;
    m->z80.iff1 = 0u;
    m->z80.iff2 = 0u;
    m->z80.im = 1u;
    m->z80.int_line = 1u;
    cogmaster__z80_step(m);
    CHECK(m->z80.pc != 0x0038u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u), 0x00);
    CHECK_EQ_U64(m->fault_present, 0u);
    cogmaster_destroy(m);

    /* IE0 set: the proven byte program writes VDP R1 $20 (the frame-interrupt
       enable at bit 5), enables interrupts and halts, and its $0038 handler
       reads the status port and increments $C100. The X-Terminator code at
       $C200 is written when each frame interrupt is accepted. */
    static const uint8_t ie_prog[] = {
        0xF3u, 0xEDu, 0x56u, 0x3Eu, 0x20u, 0xD3u, 0xBFu, 0x3Eu, 0x81u, 0xD3u, 0xBFu, 0xFBu, 0x76u,
        0x18u, 0xFCu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0xDBu, 0xBFu, 0x21u, 0x00u, 0xC1u, 0x34u, 0xFBu, 0xEDu, 0x4Du};
    memset(image, 0, sizeof image);
    memcpy(image, ie_prog, sizeof ie_prog);
    m = load_image(image, sizeof image, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC200u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    for (uint32_t i = 0; i < 3u; i++) {
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    }
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC200u), 0x42);
    CHECK(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u) > 0u);
    cogmaster_destroy(m);

    /* IE0 clear: the image writes R1 = 0 first (the hand-off leaves IE0 set),
       then enables interrupts and halts, so the frame flag rises but /INT
       stays low, no interrupt is accepted and the code writes nothing. */
    static const uint8_t ei_halt[] = {0x3Eu, 0x00u, 0xD3u, 0xBFu, 0x3Eu,
                                      0x81u, 0xD3u, 0xBFu, 0xFBu, 0x76u};
    memset(image, 0, sizeof image);
    memcpy(image, ei_halt, sizeof ei_halt);
    m = load_image(image, sizeof image, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC200u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    for (uint32_t i = 0; i < 3u; i++) {
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(m->z80.int_line, 0u);
    }
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC200u), 0x00);
    cogmaster_destroy(m);

    /* IE0 clear, IE1 set: the program enables only the line interrupt (R0 bit 4)
       and sets R10 to line 16. The frame flag still rises with R1 bit 5 clear,
       so the frame source never asserts /INT; the line source does, and the
       accepted $0038 vector writes the code byte all the same. */
    static const uint8_t line_prog[] = {
        0xF3u, 0xEDu, 0x56u,         /* di; im 1 */
        0x3Eu, 0x10u, 0xD3u, 0xBFu,  /* ld a,$10; out ($BF),a */
        0x3Eu, 0x80u, 0xD3u, 0xBFu,  /* ld a,$80; out ($BF),a: R0 = $10 (IE1) */
        0x3Eu, 0x00u, 0xD3u, 0xBFu,  /* ld a,0; out ($BF),a */
        0x3Eu, 0x81u, 0xD3u, 0xBFu,  /* ld a,$81; out ($BF),a: R1 = 0 (IE0 clear) */
        0x3Eu, 0x10u, 0xD3u, 0xBFu,  /* ld a,$10; out ($BF),a */
        0x3Eu, 0x8Au, 0xD3u, 0xBFu,  /* ld a,$8A; out ($BF),a: R10 = $10 (line 16) */
        0xFBu, 0x76u, 0x18u, 0xFCu}; /* ei; halt; jr $ */
    static const uint8_t line_handler[] = {
        0xDBu, 0xBFu,         /* in a,($BF): read status, clear pending */
        0x21u, 0x00u, 0xC1u,  /* ld hl,$C100 */
        0x34u,                /* inc (hl) */
        0xFBu, 0xEDu, 0x4Du}; /* ei; reti */
    memset(image, 0, sizeof image);
    memcpy(image, line_prog, sizeof line_prog);
    memcpy(image + 0x38u, line_handler, sizeof line_handler);
    m = load_image(image, sizeof image, COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC200u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    for (uint32_t i = 0; i < 3u; i++) {
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    }
    CHECK_EQ_U64(m->vdp.reg[1] & 0x20u, 0u);
    CHECK_EQ_U64(m->vdp.reg[0] & 0x10u, 0x10u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC200u), 0x42);
    CHECK(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u) > 0u);
    cogmaster_destroy(m);

    /* IM 2 reads its own vector table and never runs the $0038 handler, so the
       same code writes nothing. */
    memset(image, 0, sizeof image);
    image[0] = 0x76u;
    image[0x20FF] = 0x00u;
    image[0x2100] = 0x03u;
    m = load_rom_only();
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    m->z80.pc = 0x0100u;
    m->z80.sp = 0x8000u;
    m->z80.i = 0x20u;
    m->z80.iff1 = 1u;
    m->z80.iff2 = 1u;
    m->z80.im = 2u;
    m->z80.int_line = 1u;
    cogmaster__z80_step(m);
    CHECK_EQ_HEX(m->z80.pc, 0x0300u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u), 0x00);
    cogmaster_destroy(m);

    /* The direct writer moves no tick, beam, counter, fault or bus last-data
       byte: leave the bus one access behind m->ticks, as it stands between Z80
       accesses, and assert the byte is written while every captured value is
       unchanged. */
    memset(image, 0, sizeof image);
    image[0] = 0x76u;
    m = load_rom_only();
    CHECK_EQ_U64(
        cheat_add_kind(m, 0xC100u, 0x42u, COGMASTER_CHEAT_ANY, COGMASTER__CHEAT_KIND_X_TERMINATOR),
        COGMASTER_STATUS_OK);
    uint8_t *ram = NULL;
    size_t ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK(ram_length >= 0x0101u);
    m->bus.data = 0x5Au;
    m->ticks += 4u;
    uint64_t ticks = m->ticks;
    uint64_t at = m->bus.at;
    uint32_t line = m->bus.line;
    uint32_t t = m->bus.t;
    struct cogmaster__counters counters = m->counters;
    cogmaster__cheat_write_ram_interrupt(m);
    CHECK_EQ_HEX(ram[0x0100], 0x42);
    CHECK_EQ_HEX(m->bus.data, 0x5A);
    CHECK_EQ_U64(m->ticks, ticks);
    CHECK_EQ_U64(m->bus.at, at);
    CHECK_EQ_U64(m->bus.line, line);
    CHECK_EQ_U64(m->bus.t, t);
    CHECK(memcmp(&m->counters, &counters, sizeof counters) == 0);
    CHECK_EQ_U64(m->fault_present, 0u);

    /* $3E bit 4 deselects work RAM, so the same writer lands nowhere until the
       guest clears the bit. */
    cogmaster__bus_out(m, 0x3Eu, 0x10u);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0x10);
    ram[0x0100] = 0x11u;
    cogmaster__cheat_write_ram_interrupt(m);
    CHECK_EQ_HEX(ram[0x0100], 0x11);
    cogmaster__bus_out(m, 0x3Eu, 0x00u);
    cogmaster__cheat_write_ram_interrupt(m);
    CHECK_EQ_HEX(ram[0x0100], 0x42);
    cogmaster_destroy(m);
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        void (*run)(void);
    } cases[] = {
        {"substitutes", test_cheat_substitutes},
        {"no_match", test_cheat_no_match},
        {"cart_off", test_cheat_cart_off},
        {"peek", test_cheat_peek},
        {"no_fault", test_cheat_no_fault},
        {"cart_ram", test_cheat_cart_ram},
        {"bank", test_cheat_bank},
        {"fetch", test_cheat_fetch},
        {"sweep", test_cheat_sweep},
        {"write_frame", test_cheat_write_frame},
        {"write_select", test_cheat_write_select},
        {"write_order", test_cheat_write_order},
        {"bounds", test_cheat_bounds},
        {"kind", test_cheat_kind},
        {"tie_break", test_cheat_tie_break},
        {"sg_window_refused", test_cheat_sg_window_refused},
        {"lifecycle", test_cheat_lifecycle},
        {"reapply", test_cheat_reapply},
        {"xt_gates", test_cheat_xt_gates},
    };
    if (argc < 2) {
        fprintf(stderr, "usage: cogmaster-test-cheat <case> [fixtures]\n");
        return 2;
    }
    if (argc >= 3) {
        fixtures_dir = argv[2];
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
