#include <stdlib.h>
#include <string.h>
#include "state.h"
#include "../check.h"

static uint8_t image[65536], saved[400000], after[400000];
static uint8_t raw[32769];
static void *allocate(void *u, size_t n)
{
    (void)u;
    return malloc(n);
}
static void release(void *u, void *p, size_t n)
{
    (void)u;
    (void)n;
    free(p);
}
static cogmaster *machine(void)
{
    cogmaster_config cfg = {0};
    cfg.size = sizeof cfg;
    cfg.allocator.alloc = allocate;
    cfg.allocator.free = release;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    if (m == NULL)
        exit(1);
    return m;
}
/* Internal unit setup exercises the actual allocator and physical mapper;
   the owned image below separately proves the public classification path. */
static void classified(cogmaster *m, uint32_t board, uint32_t knowledge, uint32_t n,
                       uint32_t geometry)
{
    cogmaster_media media = {0};
    media.size = sizeof media;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_cart_info p = {0};
    p.board = board;
    p.persistence = knowledge;
    p.persistent_size = n;
    p.persistence_geometry = geometry;
    struct cogmaster__cart c = {0};
    CHECK_EQ_U64(cogmaster__cart_copy(m, image, sizeof image, &p, &c), COGMASTER_STATUS_OK);
    cogmaster__cart_install(m, &c);
    cogmaster__mapper_reset(m, 1);
}

static cogmaster_battery battery(cogmaster *m)
{
    cogmaster_battery b = {0};
    b.size = sizeof b;
    CHECK_EQ_U64(cogmaster_get_battery(m, &b), COGMASTER_STATUS_OK);
    return b;
}
static void spans(cogmaster *m)
{
    static const uint32_t sizes[] = {8192u, 16384u, 32768u};
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        uint32_t n = sizes[i];
        classified(m, COGMASTER_BOARD_SEGA, COGMASTER_PERSISTENCE_BATTERY, n,
                   COGMASTER_GEOMETRY_SUPPORTED);
        cogmaster_battery b = battery(m);
        CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_KNOWN);
        CHECK_EQ_U64(b.length, n);
        CHECK(b.data != NULL);
        if (b.data == NULL)
            continue;
        for (uint32_t j = 0; j < n; j++)
            CHECK_EQ_HEX(b.data[j], 0xffu);
        cogmaster__bus_write(m, 0xfffcu, 8u);
        cogmaster__bus_write(m, 0x8003u, 0x11u);
        cogmaster__bus_write(m, 0xa003u, 0x22u);
        cogmaster__bus_write(m, 0xfffcu, 12u);
        cogmaster__bus_write(m, 0x8003u, 0x33u);
        CHECK_EQ_HEX(b.data[3], n == 32768u ? 0x11u : 0x33u);
        CHECK_EQ_HEX(b.data[n == 8192u ? 3u : 8195u], n == 8192u ? 0x33u : 0x22u);
        if (n == 32768u)
            CHECK_EQ_HEX(b.data[16387], 0x33u);
        for (uint32_t reset = 0; reset < 2u; reset++) {
            CHECK_EQ_U64(cogmaster_reset(m, reset), COGMASTER_STATUS_OK);
            cogmaster_battery again = battery(m);
            CHECK(again.data == b.data);
            CHECK_EQ_U64(again.length, n);
            CHECK_EQ_U64(again.generation, 3u);
            CHECK_EQ_HEX(again.data[3], n == 32768u ? 0x11u : 0x33u);
        }
    }
}
static void generations(cogmaster *m)
{
    classified(m, COGMASTER_BOARD_SEGA, COGMASTER_PERSISTENCE_BATTERY, 32768u,
               COGMASTER_GEOMETRY_SUPPORTED);
    cogmaster__bus_write(m, 0xfffcu, 8u);
    cogmaster__bus_write(m, 0x8000u, 0xffu);
    cogmaster__bus_write(m, 0x8000u, 0xffu);
    CHECK_EQ_U64(battery(m).generation, 2u);
    (void)cogmaster__bus_read(m, 0x8000u);
    cogmaster__bus_write(m, 0xfffdu, 1u);
    cogmaster__bus_write(m, 0xc001u, 1u);
    cogmaster__io_out(m, 0x3eu, 0xebu);
    cogmaster__bus_write(m, 0x8000u, 3u);
    CHECK_EQ_U64(battery(m).generation, 2u);
    size_t n = cogmaster__state_size(m);
    CHECK(n < sizeof saved);
    CHECK_EQ_U64(cogmaster__state_save(m, saved, sizeof saved), COGMASTER_STATUS_OK);
    cogmaster__io_out(m, 0x3eu, 0xabu);
    cogmaster__bus_write(m, 0x8000u, 4u);
    CHECK_EQ_U64(battery(m).generation, 3u);
    CHECK_EQ_U64(cogmaster__state_load(m, saved, n), COGMASTER_STATUS_OK);
    /* The generation is not in the blob: it only grows across loads. The saved
       span holds 0xff where the current span holds 4, so the load advances the
       counter once, from 3 to 4. */
    CHECK_EQ_U64(battery(m).generation, 4u);
    cogmaster_battery b = battery(m);
    b.size = sizeof b - 1u;
    CHECK_EQ_U64(cogmaster_get_battery(m, &b), COGMASTER_STATUS_ERR_STRUCT_SIZE);
    CHECK_EQ_U64(cogmaster__state_save(m, after, sizeof after), COGMASTER_STATUS_OK);
    CHECK(memcmp(saved, after, n) == 0);
}
static void excluded(cogmaster *m)
{
    static const uint32_t knowledge[] = {COGMASTER_PERSISTENCE_UNKNOWN, COGMASTER_PERSISTENCE_NONE,
                                         COGMASTER_PERSISTENCE_BATTERY};
    static const uint32_t expected[] = {COGMASTER_BATTERY_UNKNOWN, COGMASTER_BATTERY_NONE,
                                        COGMASTER_BATTERY_UNSUPPORTED};
    for (uint32_t i = 0; i < 3u; i++) {
        classified(m, COGMASTER_BOARD_SEGA, knowledge[i], i == 2u ? 24576u : 0u,
                   i == 2u ? COGMASTER_GEOMETRY_UNSUPPORTED : COGMASTER_GEOMETRY_NONE);
        cogmaster_battery b = battery(m);
        CHECK_EQ_U64(b.knowledge, expected[i]);
        CHECK(b.data == NULL);
        CHECK_EQ_U64(b.length, 0u);
        cogmaster__bus_write(m, 0xfffcu, 8u);
        cogmaster__bus_write(m, 0x8000u, 1u);
        CHECK_EQ_U64(battery(m).generation, 0u);
    }
    classified(m, COGMASTER_BOARD_CODEMASTERS, COGMASTER_PERSISTENCE_BATTERY, 8192u,
               COGMASTER_GEOMETRY_SUPPORTED);
    cogmaster__bus_write(m, 0x4000u, 0x80u);
    cogmaster__bus_write(m, 0xa001u, 0xffu);
    cogmaster__bus_write(m, 0xbfffu, 0x55u);
    CHECK_EQ_U64(battery(m).generation, 2u);
    CHECK_EQ_HEX(battery(m).data[8191], 0x55u);
    classified(m, COGMASTER_BOARD_CODEMASTERS, COGMASTER_PERSISTENCE_NONE, 0u,
               COGMASTER_GEOMETRY_NONE);
    cogmaster__bus_write(m, 0x4000u, 0x80u);
    cogmaster__bus_write(m, 0xa001u, 1u);
    CHECK_EQ_U64(battery(m).generation, 0u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0xa001u), 1u);
    /* A persistent extent must never replace physical address decoding. */
    classified(m, COGMASTER_BOARD_SEGA, COGMASTER_PERSISTENCE_BATTERY, 32768u,
               COGMASTER_GEOMETRY_SUPPORTED);
    m->cart.persistent_size = 8192u;
    cogmaster_battery b = battery(m);
    CHECK_EQ_U64(b.length, 8192u);
    cogmaster__bus_write(m, 0xfffcu, 8u);
    cogmaster__bus_write(m, 0xa000u, 0x77u);
    cogmaster__bus_write(m, 0xfffcu, 12u);
    cogmaster__bus_write(m, 0x8000u, 0x88u);
    CHECK_EQ_HEX(m->cart.ram[8192], 0x77u);
    CHECK_EQ_HEX(m->cart.ram[16384], 0x88u);
    CHECK_EQ_HEX(b.data[0], 0xffu);
    CHECK_EQ_U64(battery(m).generation, 0u);
}
static void fixture(cogmaster *m, const char *path)
{
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL);
    if (f == NULL)
        return;
    CHECK_EQ_U64(fread(image, 1, sizeof image, f), sizeof image);
    CHECK_EQ_U64(fclose(f), 0u);
    cogmaster_media media = {0};
    media.size = sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_battery b = battery(m);
    CHECK_EQ_U64(b.length, 32768u);
    CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_KNOWN);
    for (uint32_t i = 0; i < 8u; i++)
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK(battery(m).data == b.data);
    CHECK_EQ_HEX(b.data[0], 0xa5u);
    CHECK_EQ_HEX(b.data[1], 0x5au);
    CHECK_EQ_U64(battery(m).generation, 3u);
}

static cogmaster_status import_save(cogmaster *m, const void *data, size_t n)
{
    return cogmaster_import_battery(m, data, n);
}
static void rejected(cogmaster *m, const void *data, size_t n, cogmaster_status expected)
{
    size_t state_n = cogmaster__state_size(m);
    CHECK(state_n <= sizeof saved);
    if (state_n > sizeof saved)
        return;
    CHECK_EQ_U64(cogmaster__state_save(m, saved, sizeof saved), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(import_save(m, data, n), expected);
    CHECK_EQ_U64(cogmaster__state_save(m, after, sizeof after), COGMASTER_STATUS_OK);
    CHECK(memcmp(saved, after, state_n) == 0);
}
/* One row per board and length: a battery board takes anything up to its span and pads the
   rest; the EEPROM board takes nothing or a whole 128 bytes. Every refusal leaves the state. */
static void length_matrix(cogmaster *m)
{
    enum { OK = COGMASTER_STATUS_OK, BAD = COGMASTER_STATUS_ERR_SAVE_SIZE };
    static const struct {
        uint32_t board, span;
    } boards[] = {{COGMASTER_BOARD_SEGA, 8192u},
                  {COGMASTER_BOARD_SEGA, 16384u},
                  {COGMASTER_BOARD_SEGA, 32768u},
                  {COGMASTER_BOARD_SEGA_EEPROM, 128u}};
    static const uint32_t lengths[] = {0u, 1u, 127u, 128u, 129u, 8192u, 16384u, 32768u};
    static const uint8_t expected[4][8] = {{OK, OK, OK, OK, OK, OK, BAD, BAD},
                                           {OK, OK, OK, OK, OK, OK, OK, BAD},
                                           {OK, OK, OK, OK, OK, OK, OK, OK},
                                           {OK, BAD, BAD, OK, BAD, BAD, BAD, BAD}};
    memset(raw, 0x3c, sizeof raw);
    for (size_t b = 0; b < 4u; b++) {
        classified(m, boards[b].board, COGMASTER_PERSISTENCE_BATTERY, boards[b].span,
                   COGMASTER_GEOMETRY_SUPPORTED);
        for (size_t l = 0; l < 8u; l++) {
            const void *source = lengths[l] == 0u ? NULL : raw;
            if (expected[b][l] != OK) {
                rejected(m, source, lengths[l], (cogmaster_status)expected[b][l]);
                continue;
            }
            CHECK_EQ_U64(import_save(m, source, lengths[l]), COGMASTER_STATUS_OK);
            const uint8_t *data = battery(m).data;
            CHECK_EQ_HEX(data[0], lengths[l] == 0u ? 0xffu : 0x3cu);
            CHECK_EQ_HEX(data[boards[b].span - 1u], lengths[l] == boards[b].span ? 0x3cu : 0xffu);
        }
        /* A refusal comes before any source byte is read, so a NULL source cannot change it. */
        rejected(m, NULL, boards[b].span + 1u, COGMASTER_STATUS_ERR_SAVE_SIZE);
    }
    classified(m, COGMASTER_BOARD_SEGA_EEPROM, COGMASTER_PERSISTENCE_BATTERY, 128u,
               COGMASTER_GEOMETRY_SUPPORTED);
    rejected(m, NULL, 1u, COGMASTER_STATUS_ERR_SAVE_SIZE);
}
static void imports(cogmaster *m)
{
    static const uint32_t sizes[] = {8192u, 16384u, 32768u};
    memset(raw, 0x3c, sizeof raw);
    for (uint32_t i = 0; i < 3u; i++) {
        uint32_t n = sizes[i];
        classified(m, COGMASTER_BOARD_SEGA, COGMASTER_PERSISTENCE_BATTERY, n,
                   COGMASTER_GEOMETRY_SUPPORTED);
        cogmaster__bus_write(m, 0xfffcu, 8u);
        cogmaster__bus_write(m, 0x8000u, 0x12u);
        cogmaster_battery b = battery(m);
        size_t lengths[] = {0u, 1u, n - 1u, n};
        for (uint32_t j = 0; j < 4u; j++) {
            size_t length = lengths[j];
            memset(b.data, 0, n);
            cogmaster_status st = import_save(m, length == 0u ? NULL : raw, length);
            CHECK_EQ_U64(st, COGMASTER_STATUS_OK);
            if (st != COGMASTER_STATUS_OK)
                continue;
            for (uint32_t k = 0; k < n; k++)
                CHECK_EQ_HEX(b.data[k], k < length ? 0x3cu : 0xffu);
            CHECK_EQ_U64(battery(m).generation, 1u);
            size_t state_n = cogmaster__state_size(m);
            CHECK_EQ_U64(cogmaster__state_save(m, saved, sizeof saved), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(import_save(m, length == 0u ? NULL : raw, length), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(cogmaster__state_save(m, after, sizeof after), COGMASTER_STATUS_OK);
            CHECK(memcmp(saved, after, state_n) == 0);
        }
        rejected(m, raw, n + 1u, COGMASTER_STATUS_ERR_SAVE_SIZE);
        rejected(m, raw, SIZE_MAX, COGMASTER_STATUS_ERR_SAVE_SIZE);
        rejected(m, NULL, 1u, COGMASTER_STATUS_ERR_ARGUMENT);
        /* A frontend may import from the already exposed span, including an overlap. */
        CHECK_EQ_U64(import_save(m, b.data + 1u, n - 1u), COGMASTER_STATUS_OK);
        CHECK_EQ_HEX(b.data[n - 1u], 0xffu);
    }
    length_matrix(m);
    classified(m, COGMASTER_BOARD_SEGA, COGMASTER_PERSISTENCE_BATTERY, 32768u,
               COGMASTER_GEOMETRY_SUPPORTED);
    m->cart.persistent_size = 8192u;
    memset(m->cart.ram, 0x77, m->cart.ram_size);
    CHECK_EQ_U64(import_save(m, raw, 1u), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(m->cart.ram[0], 0x3cu);
    CHECK_EQ_HEX(m->cart.ram[8191], 0xffu);
    CHECK_EQ_HEX(m->cart.ram[8192], 0x77u);
    CHECK_EQ_HEX(m->cart.ram[32767], 0x77u);
    CHECK_EQ_U64(battery(m).generation, 0u);
    for (uint32_t knowledge = 0; knowledge < 3u; knowledge++) {
        classified(m, COGMASTER_BOARD_SEGA, knowledge, knowledge == 2u ? 24576u : 0u,
                   knowledge == 2u ? COGMASTER_GEOMETRY_UNSUPPORTED : COGMASTER_GEOMETRY_NONE);
        rejected(m, raw, 0u,
                 knowledge == 1u ? COGMASTER_STATUS_ERR_NO_CONTENT
                                 : COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
        rejected(m, raw, SIZE_MAX,
                 knowledge == 1u ? COGMASTER_STATUS_ERR_NO_CONTENT
                                 : COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
    }
}
static void continuation(cogmaster *m, const char *path)
{
    fixture(m, path);
    memset(raw, 0xff, sizeof raw);
    raw[0] = 0xa5u;
    raw[1] = 0x5au;
    const uint32_t profiles[] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_GG};
    for (size_t i = 0; i < sizeof profiles / sizeof profiles[0]; i++) {
        cogmaster_media media = {0};
        media.size = sizeof media;
        media.machine = profiles[i];
        media.video_mode =
            profiles[i] == COGMASTER_MACHINE_GG ? COGMASTER_VIDEO_GG : COGMASTER_VIDEO_SMS;
        media.image = image;
        media.image_size = sizeof image;
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
        cogmaster_battery b = battery(m);
        CHECK_EQ_U64(b.generation, 0u);
        /* Frontend-style direct restoration is also generation-neutral. */
        memcpy(b.data, raw, b.length);
        CHECK_EQ_U64(battery(m).generation, 0u);
        for (uint32_t reset = 0; reset < 2u; reset++) {
            uint32_t previous = reset == COGMASTER_RESET_SOFT ? 7u : 19u;
            raw[2] = (uint8_t)previous;
            uint64_t generation = battery(m).generation;
            CHECK_EQ_U64(import_save(m, raw, 32768u), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(import_save(m, raw, 32768u), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(battery(m).generation, generation);
            CHECK_EQ_U64(cogmaster_reset(m, reset), COGMASTER_STATUS_OK);
            cogmaster_battery again = battery(m);
            CHECK(again.data == b.data);
            CHECK_EQ_U64(again.length, b.length);
            CHECK_EQ_U64(again.generation, generation);
            CHECK(memcmp(again.data, raw, b.length) == 0);
            for (uint32_t frame = 0; frame < 8u; frame++)
                CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xc112u), previous);
            CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xc113u), previous + 1u);
            CHECK(battery(m).data == b.data);
            CHECK_EQ_U64(battery(m).generation, generation + 1u);
        }
    }
}

/* DI; LD SP,$DFF0; open cartridge RAM bank 0; add one to byte $8000 and copy the result to
   $C000; open bank 1; write $5A to $8000; loop. The image has no ROM header and no store site
   of another board's registers, so it probes as an unidentified Sega board. */
static const uint8_t guest[] = {0xF3, 0x31, 0xF0, 0xDF, 0x3E, 0x08, 0x32, 0xFC, 0xFF, 0x3A, 0x00,
                                0x80, 0x3C, 0x32, 0x00, 0x80, 0x32, 0x00, 0xC0, 0x3E, 0x0C, 0x32,
                                0xFC, 0xFF, 0x3E, 0x5A, 0x32, 0x00, 0x80, 0x18, 0xFE};
static void build_guest(void)
{
    memset(image, 0, sizeof image);
    memcpy(image, guest, sizeof guest);
}
static cogmaster_media guest_media(uint32_t profile, uint32_t opted)
{
    cogmaster_media media = {0};
    media.size = sizeof media;
    media.machine = profile;
    media.image = image;
    media.image_size = sizeof image;
    media.unidentified_battery = opted;
    return media;
}
static void load_guest(cogmaster *m, uint32_t profile, uint32_t opted)
{
    cogmaster_media media = guest_media(profile, opted);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
}
static void two_frames(cogmaster *m)
{
    for (uint32_t i = 0; i < 2u; i++)
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
}
static void assumed(cogmaster *m)
{
    build_guest();
    cogmaster_cart_info info = {0};
    info.size = sizeof info;
    CHECK_EQ_U64(cogmaster_probe(image, sizeof image, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.identified, 0u);
    CHECK_EQ_U64(info.board, COGMASTER_BOARD_SEGA);

    load_guest(m, COGMASTER_MACHINE_SMS2, 1u);
    cogmaster_battery b = battery(m);
    CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_ASSUMED);
    CHECK_EQ_U64(b.length, 32768u);
    CHECK_EQ_U64(b.generation, 0u);
    CHECK(b.data != NULL);
    if (b.data == NULL || b.length != 32768u)
        return;
    for (uint32_t i = 0; i < b.length; i++)
        CHECK_EQ_HEX(b.data[i], 0xffu);
    two_frames(m);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xc000u), 0x00u);
    CHECK_EQ_HEX(b.data[0], 0x00u);
    CHECK_EQ_HEX(b.data[16384], 0x5au);
    CHECK(battery(m).generation > 0u);
    memcpy(raw, b.data, b.length);

    /* The host stores the span and imports it into a new instance; the game reads it. */
    cogmaster *again = machine();
    load_guest(again, COGMASTER_MACHINE_SMS2, 1u);
    CHECK_EQ_U64(cogmaster_import_battery(again, raw, 32768u), COGMASTER_STATUS_OK);
    two_frames(again);
    CHECK_EQ_HEX(cogmaster_peek(again, COGMASTER_SPACE_BUS, 0xc000u), 0x01u);
    b = battery(again);
    CHECK(b.data != NULL);
    if (b.data != NULL)
        CHECK_EQ_HEX(b.data[0], 0x01u);
    cogmaster_destroy(again);

    /* A host that did not ask sees no span, and cartridge RAM still starts at 00. */
    load_guest(m, COGMASTER_MACHINE_SMS2, 0u);
    b = battery(m);
    CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_UNKNOWN);
    CHECK(b.data == NULL);
    CHECK_EQ_U64(b.length, 0u);
    CHECK_EQ_U64(cogmaster_import_battery(m, raw, 32768u), COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
    two_frames(m);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xc000u), 0x01u);
}

/* A load with the field set and one without give the same battery answer and the same saved
   state, from power-on and after two frames. */
static void same_either_way(cogmaster *m, cogmaster_media media, uint32_t knowledge)
{
    cogmaster *plain = machine();
    media.unidentified_battery = 1u;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    media.unidentified_battery = 0u;
    CHECK_EQ_U64(cogmaster_load(plain, &media), COGMASTER_STATUS_OK);
    for (uint32_t pass = 0; pass < 2u; pass++) {
        if (pass != 0u) {
            two_frames(m);
            two_frames(plain);
        }
        cogmaster_battery with = battery(m), without = battery(plain);
        CHECK_EQ_U64(with.knowledge, knowledge);
        CHECK_EQ_U64(without.knowledge, knowledge);
        CHECK_EQ_U64(with.length, without.length);
        size_t n = cogmaster_state_size(m);
        CHECK_EQ_U64(cogmaster_state_size(plain), n);
        CHECK(n != 0u && n <= sizeof saved);
        if (n == 0u || n > sizeof saved)
            break;
        CHECK_EQ_U64(cogmaster_state_save(m, saved, n), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_save(plain, after, n), COGMASTER_STATUS_OK);
        CHECK(memcmp(saved, after, n) == 0);
    }
    cogmaster_destroy(plain);
}
static void expect_probe(const uint8_t *body, size_t n, uint32_t identified, uint32_t board)
{
    cogmaster_cart_info info = {0};
    info.size = sizeof info;
    CHECK_EQ_U64(cogmaster_probe(body, n, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.identified, identified);
    CHECK_EQ_U64(info.board, board);
}
static void expect_assumed(cogmaster *m)
{
    cogmaster_battery b = battery(m);
    CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_ASSUMED);
    CHECK_EQ_U64(b.length, 32768u);
    CHECK(b.data != NULL);
    if (b.data == NULL || b.length != 32768u)
        return;
    for (uint32_t i = 0; i < b.length; i++)
        CHECK_EQ_HEX(b.data[i], 0xffu);
}
/* The rule itself: a row the table knows is left as it is, whatever it says about saving. */
static void identified_rows(void)
{
    static const uint32_t rows[][3] = {
        {COGMASTER_PERSISTENCE_NONE, 0u, COGMASTER_GEOMETRY_NONE},
        {COGMASTER_PERSISTENCE_BATTERY, 8192u, COGMASTER_GEOMETRY_SUPPORTED},
        {COGMASTER_PERSISTENCE_BATTERY, 24576u, COGMASTER_GEOMETRY_UNSUPPORTED}};
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        cogmaster_cart_info p, before;
        memset(&p, 0, sizeof p);
        p.identified = 1u;
        p.board = COGMASTER_BOARD_SEGA;
        p.persistence = rows[i][0];
        p.persistent_size = rows[i][1];
        p.persistence_geometry = rows[i][2];
        memcpy(&before, &p, sizeof p);
        CHECK_EQ_U64(cogmaster__battery_assume(&p, COGMASTER_MACHINE_SMS2), 0u);
        CHECK(memcmp(&p, &before, sizeof p) == 0);
    }
}
static void assumed_scope(cogmaster *m, const char *path)
{
    static const uint32_t covered[] = {COGMASTER_MACHINE_AUTO, COGMASTER_MACHINE_SMS1,
                                       COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_GG};
    build_guest();
    for (size_t i = 0; i < sizeof covered / sizeof covered[0]; i++) {
        load_guest(m, covered[i], 1u);
        expect_assumed(m);
    }
    /* One byte over 48 KiB is on the Sega board; 48 KiB has no cartridge RAM at all. */
    cogmaster_media media = guest_media(COGMASTER_MACHINE_SMS2, 1u);
    media.image_size = 49153u;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    expect_assumed(m);
    expect_probe(image, 49152u, 0u, COGMASTER_BOARD_ROM_ONLY);
    media.image_size = 49152u;
    same_either_way(m, media, COGMASTER_BATTERY_UNKNOWN);

    same_either_way(m, guest_media(COGMASTER_MACHINE_SG1000, 0u), COGMASTER_BATTERY_UNKNOWN);
    same_either_way(m, guest_media(COGMASTER_MACHINE_SC3000, 0u), COGMASTER_BATTERY_UNKNOWN);

    /* The field ends where an older header's struct did, or two bytes into it. */
    const uint32_t covers_none = (uint32_t)offsetof(cogmaster_media, unidentified_battery);
    for (uint32_t past = 0; past <= 2u; past += 2u) {
        media = guest_media(COGMASTER_MACHINE_SMS2, 1u);
        media.size = covers_none + past;
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(battery(m).knowledge, COGMASTER_BATTERY_UNKNOWN);
    }

    load_guest(m, COGMASTER_MACHINE_SMS2, 1u);
    cogmaster_battery held = battery(m);
    static const uint32_t refused[] = {2u, UINT32_MAX};
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
        media = guest_media(COGMASTER_MACHINE_SMS2, refused[i]);
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
        cogmaster_battery b = battery(m);
        CHECK(b.data == held.data);
        CHECK_EQ_U64(b.length, held.length);
    }

    identified_rows();

    cogmaster_media card = {0};
    card.size = sizeof card;
    same_either_way(m, card, COGMASTER_BATTERY_NONE);

    static const uint8_t codemasters[16] = {0x04u, 0x15u, 0x06u, 0x94u, 0x12u,
                                            0x30u, 0x34u, 0x12u, 0xCCu, 0xEDu};
    memset(image, 0, sizeof image);
    memcpy(image + 0x7FE0u, codemasters, sizeof codemasters);
    expect_probe(image, sizeof image, 0u, COGMASTER_BOARD_CODEMASTERS);
    same_either_way(m, guest_media(COGMASTER_MACHINE_SMS2, 0u), COGMASTER_BATTERY_UNKNOWN);

    /* The owned battery fixture is in the table, so it stays a known span. */
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL);
    if (f == NULL)
        return;
    CHECK_EQ_U64(fread(image, 1, sizeof image, f), sizeof image);
    CHECK_EQ_U64(fclose(f), 0u);
    expect_probe(image, sizeof image, 1u, COGMASTER_BOARD_SEGA);
    same_either_way(m, guest_media(COGMASTER_MACHINE_SMS2, 0u), COGMASTER_BATTERY_KNOWN);
    CHECK_EQ_U64(battery(m).length, 32768u);
}

typedef cogmaster_status (*state_loader)(cogmaster *, const void *, size_t);

/* The option is media, not state: states cross it both ways through both load calls. */
static void assumed_states(cogmaster *m)
{
    static const state_loader loads[] = {cogmaster_state_load, cogmaster_state_load_older};
    cogmaster *plain = machine();
    build_guest();
    load_guest(plain, COGMASTER_MACHINE_SMS2, 0u);
    size_t n = cogmaster_state_size(plain);
    CHECK(n != 0u && n <= sizeof saved);
    if (n == 0u || n > sizeof saved) {
        cogmaster_destroy(plain);
        return;
    }

    /* Made without the field, before any frame: its cartridge RAM is all 00, so loading it over a
       fresh span of FF moves the generation once with no game write. */
    CHECK_EQ_U64(cogmaster_state_save(plain, saved, n), COGMASTER_STATUS_OK);
    for (size_t i = 0; i < sizeof loads / sizeof loads[0]; i++) {
        load_guest(m, COGMASTER_MACHINE_SMS2, 1u);
        CHECK_EQ_U64(cogmaster_state_size(m), n);
        CHECK_EQ_U64(battery(m).generation, 0u);
        CHECK_EQ_U64(loads[i](m, saved, n), COGMASTER_STATUS_OK);
        cogmaster_battery b = battery(m);
        CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_ASSUMED);
        CHECK_EQ_U64(b.generation, 1u);
        CHECK(b.data != NULL);
        for (uint32_t j = 0; b.data != NULL && j < b.length; j++)
            CHECK_EQ_HEX(b.data[j], 0x00u);
        CHECK_EQ_U64(loads[i](m, saved, n), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(battery(m).generation, 1u);
    }

    /* The same state as an earlier revision wrote it: only the older call takes it. */
    memcpy(after, saved, n);
    for (uint32_t i = 0; i < 4u; i++)
        after[16u + i] = (uint8_t)((uint32_t)COGMASTER_STATE_OLDEST_BEHAVIOUR >> (8u * i));
    cogmaster__state_seal(after, n);
    load_guest(m, COGMASTER_MACHINE_SMS2, 1u);
    CHECK_EQ_U64(cogmaster_state_load(m, after, n), COGMASTER_STATUS_ERR_STATE_VERSION);
    CHECK_EQ_U64(battery(m).generation, 0u);
    CHECK_EQ_U64(cogmaster_state_load_older(m, after, n), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(battery(m).generation, 1u);

    /* Made with the field, after the game wrote both banks. */
    load_guest(m, COGMASTER_MACHINE_SMS2, 1u);
    two_frames(m);
    cogmaster_battery b = battery(m);
    CHECK(b.data != NULL);
    if (b.data == NULL || b.length != 32768u) {
        cogmaster_destroy(plain);
        return;
    }
    memcpy(raw, b.data, b.length);
    CHECK_EQ_U64(cogmaster_state_save(m, saved, n), COGMASTER_STATUS_OK);
    for (size_t i = 0; i < sizeof loads / sizeof loads[0]; i++) {
        load_guest(plain, COGMASTER_MACHINE_SMS2, 0u);
        CHECK_EQ_U64(loads[i](plain, saved, n), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(battery(plain).knowledge, COGMASTER_BATTERY_UNKNOWN);
        CHECK_EQ_U64(cogmaster_state_save(plain, after, n), COGMASTER_STATUS_OK);
        CHECK(memcmp(saved, after, n) == 0);

        memset(b.data, 0x3c, b.length);
        uint64_t generation = battery(m).generation;
        CHECK_EQ_U64(loads[i](m, saved, n), COGMASTER_STATUS_OK);
        CHECK(memcmp(b.data, raw, b.length) == 0);
        CHECK_EQ_U64(battery(m).generation, generation + 1u);
    }
    cogmaster_destroy(plain);
}

int main(int argc, char **argv)
{
    cogmaster *m = machine();
    CHECK_EQ_U64(cogmaster_import_battery(m, NULL, 0u), COGMASTER_STATUS_ERR_NO_CONTENT);
    if (argc == 3 && strcmp(argv[1], "continuation") == 0)
        continuation(m, argv[2]);
    else if (argc == 2 && strcmp(argv[1], "assumed") == 0)
        assumed(m);
    else if (argc == 2 && strcmp(argv[1], "assumed_states") == 0)
        assumed_states(m);
    else if (argc == 3 && strcmp(argv[1], "assumed_scope") == 0)
        assumed_scope(m, argv[2]);
    else if (argc == 3)
        fixture(m, argv[2]);
    else if (argc == 2 && strcmp(argv[1], "import") == 0)
        imports(m);
    else if (argc == 2 && strcmp(argv[1], "spans") == 0)
        spans(m);
    else if (argc == 2 && strcmp(argv[1], "excluded") == 0)
        excluded(m);
    else
        generations(m);

    cogmaster_destroy(m);
    CHECK_DONE();
}
