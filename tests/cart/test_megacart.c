/* The SC-3000's 4 MiB Megacart: a body of exactly 4 MiB is identified by its size, loads with its
   own 32 KiB of cartridge RAM, selects block 127 at power-on and holds the latch across a soft
   reset; the catalogue's 4 MiB row names the same board through the hash path, which a test cannot
   reach with a constructed body. Run as cogmaster-test-megacart <case>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "cartdb.h"
#include "internal.h"
#include "../check.h"
#include "../core/state_size.h"

#define BODY 4194304u
#define BLOCK 32768u
#define BLOCKS 128u
#define STAMP 0x100u
#define TEXT 0x110u
#define TEXT_LEN 12u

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
   one copier header past the body so the 4,194,816-byte form can be probed without reading past
   it. */
static void build(void)
{
    body = (uint8_t *)malloc(BODY + 512u);
    CHECK(body != NULL);
    if (body == NULL)
        return;
    memset(body, 0xFF, BODY + 512u);
    for (uint32_t b = 0; b < BLOCKS; b++) {
        uint8_t *p = body + (size_t)b * BLOCK;
        p[0] = (uint8_t)b;
        p[STAMP] = (uint8_t)b;
        p[STAMP + 1u] = (uint8_t)~b;
        p[STAMP + 2u] = (uint8_t)(b >> 6);
        memcpy(p + TEXT, "megacart-4m", TEXT_LEN);
    }
}

/* A row's SHA-1 as twenty bytes, found in the regenerated table. */
static const struct cogmaster__cart_fact *find_hex(const char *hex)
{
    uint8_t digest[20];
    for (size_t i = 0; i < 20u; i++) {
        unsigned int v = 0;
        for (size_t j = 0; j < 2u; j++) {
            char c = hex[2u * i + j];
            v = v * 16u + (unsigned int)(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        digest[i] = (uint8_t)v;
    }
    return cogmaster__cartdb_find(digest);
}

static cogmaster_cart_info new_info(void)
{
    cogmaster_cart_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    return info;
}

/* A fresh instance running the constructed 4 MiB body on the SC-3000. */
static cogmaster *load_megacart(void)
{
    cogmaster *m = make_instance();
    CHECK(m != NULL);
    if (m == NULL)
        return NULL;
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = body;
    media.image_size = BODY;
    media.machine = COGMASTER_MACHINE_SC3000;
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
    CHECK_EQ_U64(cogmaster__bus_read(m, STAMP + 2u), (uint8_t)(block >> 6));
    CHECK_EQ_U64(m->cart.rom[block << 15], (uint8_t)block);
}

/* A 4 MiB body probes and loads as the Megacart, its power-on reset selects block 127, and a soft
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
    CHECK_EQ_U64(info.board, COGMASTER__BOARD_MEGACART);
    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);
    CHECK_EQ_U64(info.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(info.region_guess, 0);
    CHECK_EQ_U64(info.persistent_size, 32768u);
    CHECK_EQ_U64(info.persistence, COGMASTER_PERSISTENCE_NONE);
    CHECK_EQ_U64(info.persistence_geometry, COGMASTER_GEOMETRY_NONE);

    cogmaster *m = make_instance();
    CHECK(m != NULL);
    if (m == NULL) {
        free(body);
        return;
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = body;
    media.image_size = BODY;
    media.machine = COGMASTER_MACHINE_SC3000;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.size, BODY);
    CHECK_EQ_U64(m->cart.ram_size, 32768u);
    CHECK_EQ_U64(m->cart.pages, 256u);
    /* The Megacart's own RAM is 32 KiB and its block 0 is game data, so no SG-1000 signature probe
       ran over it. */
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_NONE);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 127u);
    CHECK_EQ_U64(m->cart.rom[0x3F8000u], 127u);
    /* $8000 is the first byte of the board's 32 KiB RAM, which loads zero-filled. */
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x8000u), 0x00u);

    /* Power-on selects block 127 again; a soft reset holds the latch, because the 74LS373 has no
       reset line. The latch value is set directly: the I/O write that sets it is a later plan. */
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 127u);
    m->mapper.ctrl = 0x05u;
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 5u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 5u);
    CHECK_EQ_U64(m->cart.rom[0x05u * BLOCK], 5u);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;

    /* The hash path a constructed body cannot reach: the 4 MiB row's board is the Megacart, and
       the two 2 MiB rows are the named Multicart refusal. */
    const struct cogmaster__cart_fact *row = find_hex("17c226646d937845caa1af0dac356f0ee1fa9677");
    CHECK(row != NULL);
    if (row != NULL) {
        cogmaster_cart_info megacart = new_info();
        CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &megacart), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(megacart.board, COGMASTER__BOARD_MEGACART);
        CHECK_EQ_U64(megacart.board_source, COGMASTER_BOARD_SOURCE_DB);
        CHECK_EQ_U64(megacart.machine_guess, COGMASTER_MACHINE_SC3000);
        CHECK_EQ_U64(megacart.persistent_size, 32768u);
        CHECK_EQ_U64(megacart.persistence_geometry, COGMASTER_GEOMETRY_NONE);
    }
    static const char *const multicart[2] = {"4a75f6c24978a01cea70c068a3b0b3f8d60fe590",
                                             "faff64ade6ef21e6673793d2d7b9603447bd5a01"};
    for (size_t k = 0; k < 2u; k++) {
        row = find_hex(multicart[k]);
        CHECK(row != NULL);
        if (row == NULL)
            continue;
        cogmaster_cart_info refused = new_info();
        CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &refused),
                     COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
        CHECK_EQ_U64(refused.unsupported_id, 23u);
        CHECK(strncmp(refused.unsupported_reason, "multicart: ", 11u) == 0);
    }
}

/* The block window and the RAM window: D4-D0 are the low five block bits, D6 is A20 and D7 selects
   the EPROM half, so D5 is unused, $40 adds 32, $80 and $C0 add 64 and 96, and the top of each
   field reads 31, 63 and 127. The block window is bounded by the image, and the board's 32 KiB of
   RAM answers $8000-$FFFF below the mapper's reach. */
static void test_window(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster *m = load_megacart();
    if (m == NULL) {
        free(body);
        return;
    }
    static const struct {
        uint8_t latch;
        uint32_t block;
    } matrix[] = {
        {0x00u, 0u},  {0x20u, 0u},  {0x40u, 32u}, {0x80u, 64u},  {0xC0u, 96u},
        {0x1Fu, 31u}, {0x3Fu, 31u}, {0x7Fu, 63u}, {0xFFu, 127u},
    };
    for (size_t k = 0; k < sizeof matrix / sizeof matrix[0]; k++) {
        cogmaster__io_out(m, 0xE0u, matrix[k].latch);
        CHECK_EQ_U64(m->mapper.ctrl, matrix[k].latch);
        check_block(m, matrix[k].block);
    }
    /* The board's 32 KiB of RAM answers $8000-$FFFF: the lower half at $8000-$BFFF and the upper
       half at $C000-$FFFF, so the two halves hold different bytes and $C800 is not a 2 KiB mirror
       of $C000 (the vendor page's "32KB of RAM from $8000 to $FFFF"; MAME
       src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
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

    /* The device poke and peek paths answer the same byte as a CPU read. */
    cogmaster__bus_poke_ram(m, 0xC123u, 0x99u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xC123u), 0x99u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC123u), 0x99u);

    /* The window is not gated by $3E: with work RAM turned off, $C123 still answers the board. */
    m->io.mem_ctrl |= 0x10u;
    cogmaster__bus_decode(m);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xC123u), 0x99u);
    m->io.mem_ctrl &= (uint8_t)~0x10u;
    cogmaster__bus_decode(m);

    /* The board shadows the console's 2 KiB rather than merging with it: a board write leaves the
       console's own byte untouched. */
    m->ram[0xC123u & m->ram_mask] = 0xAAu;
    cogmaster__bus_write(m, 0xC123u, 0x11u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0xC123u), 0x11u);
    CHECK_EQ_U64(m->ram[0xC123u & m->ram_mask], 0xAAu);

    /* An SMS2 and an SG-1000 test-card instance answer $C123 from their own work RAM, not the
       board's. */
    static const uint32_t other_machines[2] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_SG1000};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *o = make_instance();
        CHECK(o != NULL);
        if (o == NULL)
            continue;
        cogmaster_media media;
        memset(&media, 0, sizeof media);
        media.size = (uint32_t)sizeof media;
        media.machine = other_machines[k];
        CHECK_EQ_U64(cogmaster_load(o, &media), COGMASTER_STATUS_OK);
        cogmaster__bus_write(o, 0xC123u, 0x42u);
        CHECK_EQ_U64(cogmaster__bus_read(o, 0xC123u), 0x42u);
        cogmaster_destroy(o);
    }

    /* Block 127 reads the image's last byte; block 0 reads its own stamp. */
    cogmaster__io_out(m, 0xE0u, 0xFFu);
    m->cart.rom[BODY - 1u] = 0xA5u;
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x7FFFu), 0xA5u);
    cogmaster__io_out(m, 0xE0u, 0x00u);
    check_block(m, 0u);

    /* The image bound: reduced to exactly the block-127 base, $0000 sits on the boundary and the
       arm returns $FF, as it does at $7FFF even though the buffer holds $A5. */
    cogmaster__io_out(m, 0xE0u, 0xFFu);
    m->cart.size = 0x3F8000u;
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 0xFFu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x7FFFu), 0xFFu);
    m->cart.size = BODY;
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 127u);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x7FFFu), 0xA5u);

    /* The accessor returns the board's 32 KiB, and its pointer is stable across both resets and a
       state round-trip. */
    uint8_t *ram = NULL;
    size_t len = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &len), COGMASTER_STATUS_OK);
    uint8_t *const first = ram;
    CHECK(ram == m->cart.ram);
    CHECK_EQ_U64(len, 32768u);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &len), COGMASTER_STATUS_OK);
    CHECK(ram == first);
    CHECK_EQ_U64(len, 32768u);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &len), COGMASTER_STATUS_OK);
    CHECK(ram == first);
    size_t ssize = cogmaster_state_size(m);
    CHECK(ssize > 0u);
    uint8_t *sbuf = ssize != 0u ? (uint8_t *)malloc(ssize) : NULL;
    CHECK(sbuf != NULL);
    if (sbuf != NULL) {
        CHECK_EQ_U64(cogmaster_state_save(m, sbuf, ssize), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(m, sbuf, ssize), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &len), COGMASTER_STATUS_OK);
        CHECK(ram == m->cart.ram);
        CHECK_EQ_U64(len, 32768u);
        free(sbuf);
    }

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* Power-on selects block 127 and a power reset returns it there; a soft reset holds the latch,
   because the 74LS373 has no reset line; and a saved latch loads back at format 20. */
static void test_reset(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster *m = load_megacart();
    if (m == NULL) {
        free(body);
        return;
    }
    cogmaster__io_out(m, 0xE0u, 0x05u);
    CHECK_EQ_U64(m->mapper.ctrl, 5u);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    check_block(m, 127u);

    cogmaster__io_out(m, 0xE0u, 0x05u);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 5u);
    check_block(m, 5u);

    size_t size = cogmaster_state_size(m);
    CHECK(size > 0u);
    uint8_t *buf = size != 0u ? (uint8_t *)malloc(size) : NULL;
    CHECK(buf != NULL);
    if (buf != NULL) {
        CHECK_EQ_U64(cogmaster_state_save(m, buf, size), COGMASTER_STATUS_OK);
        /* The header's format version is two little-endian bytes at offset 8. */
        CHECK_EQ_U64(buf[8], 20u);
        CHECK_EQ_U64(buf[9], 0u);
        cogmaster__io_out(m, 0xE0u, 0x00u);
        CHECK_EQ_U64(m->mapper.ctrl, 0u);
        CHECK_EQ_U64(cogmaster_state_load(m, buf, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(m->mapper.ctrl, 5u);
        check_block(m, 5u);
        free(buf);
    }
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* The block latch is an I/O write: any port $E0-$FF on the SC-3000 stores the raw byte with no
   fault and no unmapped count, $DF stays the PPI, a memory write to $00E0 never latches, and an
   SG-1000 has no latch at all. */
static void test_latch(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster *m = make_instance();
    CHECK(m != NULL);
    if (m == NULL) {
        free(body);
        return;
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = body;
    media.image_size = BODY;
    media.machine = COGMASTER_MACHINE_SC3000;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);

    uint32_t before = m->diag_stats.unmapped_writes;
    cogmaster__io_out(m, 0xE0u, 0x05u);
    CHECK_EQ_U64(m->mapper.ctrl, 5u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    cogmaster_fault f;
    memset(&f, 0, sizeof f);
    f.size = (uint32_t)sizeof f;
    CHECK_EQ_U64(cogmaster_get_fault(m, &f), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(f.present, 0u);
    cogmaster__io_out(m, 0xFFu, 0xFFu);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    CHECK_EQ_U64(cogmaster__bus_read(m, 0x0000u), 127u);
    /* $DF is the PPI, below the latch's range. */
    cogmaster__io_out(m, 0xDFu, 0x00u);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    /* A memory write reaches the mapper, whose Megacart arm changes nothing below $C000. */
    cogmaster__bus_write(m, 0x00E0u, 0x07u);
    CHECK_EQ_U64(m->mapper.ctrl, 0xFFu);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    cogmaster_destroy(m);

    /* The SG-1000 family decodes no I/O latch: the same write counts as an unmapped write and
       leaves the latch alone. */
    static uint8_t plain[1024];
    cogmaster *sg = make_instance();
    CHECK(sg != NULL);
    if (sg != NULL) {
        memset(&media, 0, sizeof media);
        media.size = (uint32_t)sizeof media;
        media.image = plain;
        media.image_size = sizeof plain;
        media.machine = COGMASTER_MACHINE_SG1000;
        CHECK_EQ_U64(cogmaster_load(sg, &media), COGMASTER_STATUS_OK);
        before = sg->diag_stats.unmapped_writes;
        cogmaster__io_out(sg, 0xE0u, 0x05u);
        CHECK_EQ_U64(sg->mapper.ctrl, 0u);
        CHECK_EQ_U64(sg->diag_stats.unmapped_writes, before + 1u);
        cogmaster_destroy(sg);
    }
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* Every length at and around the two exact sizes has one pinned answer, and a 4 MiB body is
   refused on every profile but the SC-3000 before anything is allocated. */
static void test_refusals(void)
{
    build();
    if (body == NULL)
        return;
    static const struct {
        size_t n;
        cogmaster_status want;
        uint32_t slot;
    } matrix[] = {
        {1048577u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE, 0u},
        {2097151u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE, 0u},
        {2097152u, COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD, 23u},
        {2097153u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE, 0u},
        {4194303u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE, 0u},
        {4194304u, COGMASTER_STATUS_OK, 0u},
        {4194305u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE, 0u},
        {4194816u, COGMASTER_STATUS_OK, 0u},
        {4194817u, COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE, 0u},
    };
    for (size_t k = 0; k < sizeof matrix / sizeof matrix[0]; k++) {
        cogmaster_cart_info info = new_info();
        CHECK_EQ_U64(cogmaster_probe(body, matrix[k].n, &info), matrix[k].want);
        if (matrix[k].want == COGMASTER_STATUS_OK) {
            CHECK_EQ_U64(info.board, COGMASTER__BOARD_MEGACART);
            continue;
        }
        CHECK_EQ_U64(info.board, 0u);
        CHECK_EQ_U64(info.unsupported_id, matrix[k].slot);
    }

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
        cogmaster_media media;
        memset(&media, 0, sizeof media);
        media.size = (uint32_t)sizeof media;
        media.image = body;
        media.image_size = BODY;
        media.machine = others[k];
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
        CHECK_EQ_U64(allocs, before);
    }
    /* The SC-3000 loads the same body; a 2 MiB body is then refused by name without allocating. */
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = body;
    media.image_size = BODY;
    media.machine = COGMASTER_MACHINE_SC3000;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    uint32_t before = allocs;
    media.image_size = 2097152u;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
    CHECK_EQ_U64(allocs, before);
    CHECK_EQ_U64(m->cart.size, BODY);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

/* The Megacart's state: the measured size, the block latch and the whole 32 KiB of cartridge RAM
   round-trip at format 20, a state saved on one board loads on another, and a Megacart state is
   refused on a plain SC-3000. */
static void test_state(void)
{
    build();
    if (body == NULL)
        return;
    cogmaster *m = load_megacart();
    if (m == NULL) {
        free(body);
        return;
    }
    size_t size = cogmaster_state_size(m);
    CHECK_EQ_U64(size, STATE_MEGACART_SIZE);
    static uint8_t state[STATE_MEGACART_SIZE];
    if (size > sizeof state) {
        /* A size change must fail here, not overrun the buffer below. */
        CHECK(size <= sizeof state);
        cogmaster_destroy(m);
        free(body);
        return;
    }
    static uint8_t saved[BLOCK];
    static const uint8_t latches[4] = {0x00u, 0x05u, 0x40u, 0xFFu};
    static const uint32_t blocks[4] = {0u, 5u, 32u, 127u};
    uint8_t last_latch = 0u;
    uint32_t last_block = 0u;
    for (size_t k = 0; k < 4u; k++) {
        uint8_t v = latches[k];
        cogmaster__io_out(m, 0xE0u, v);
        CHECK_EQ_U64(m->mapper.ctrl, v);
        for (uint32_t i = 0; i < BLOCK; i++)
            cogmaster__bus_write(m, (uint16_t)(0x8000u + i), (uint8_t)(i * 7u + v));
        memcpy(saved, m->cart.ram, BLOCK);
        CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
        /* A different latch and a window clobbered at every address, then the saved state back. */
        cogmaster__io_out(m, 0xE0u, (uint8_t)(v ^ 0x3Fu));
        for (uint32_t i = 0; i < BLOCK; i++)
            cogmaster__bus_write(m, (uint16_t)(0x8000u + i), (uint8_t)(i * 13u + 0x5Au));
        uint8_t *before = NULL;
        size_t before_len = 0;
        CHECK_EQ_U64(cogmaster_get_system_ram(m, &before, &before_len), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(m, state, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(m->mapper.ctrl, v);
        check_block(m, blocks[k]);
        CHECK(memcmp(m->cart.ram, saved, BLOCK) == 0);
        /* The accessor's pointer is the board's RAM buffer and the load does not move it. */
        uint8_t *after = NULL;
        size_t after_len = 0;
        CHECK_EQ_U64(cogmaster_get_system_ram(m, &after, &after_len), COGMASTER_STATUS_OK);
        CHECK(after == before);
        CHECK_EQ_U64(after_len, 32768u);
        last_latch = v;
        last_block = blocks[k];
    }
    /* A state saved on one Megacart loads on another: the latch, the selected block and the window
       come back unchanged. */
    cogmaster *m2 = load_megacart();
    if (m2 != NULL) {
        CHECK_EQ_U64(cogmaster_state_load(m2, state, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(m2->mapper.ctrl, last_latch);
        check_block(m2, last_block);
        CHECK_EQ_U64(cogmaster__bus_read(m2, 0x8000u), saved[0]);
        CHECK_EQ_U64(cogmaster__bus_read(m2, 0xC123u), saved[0xC123u - 0x8000u]);
    }
    /* Persistence NONE with a 32 KiB size: the accessor exposes no battery and an import has no
       content. */
    CHECK_EQ_U64(m->cart.persistent_size, 32768u);
    CHECK_EQ_U64(m->cart.persistence, COGMASTER_PERSISTENCE_NONE);
    CHECK_EQ_U64(m->cart.persistence_geometry, COGMASTER_GEOMETRY_NONE);
    cogmaster_battery b;
    memset(&b, 0, sizeof b);
    b.size = (uint32_t)sizeof b;
    CHECK_EQ_U64(cogmaster_get_battery(m, &b), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_NONE);
    CHECK_EQ_U64(b.length, 0u);
    CHECK(b.data == NULL);
    uint8_t byte = 0u;
    CHECK_EQ_U64(cogmaster_import_battery(m, &byte, 1u), COGMASTER_STATUS_ERR_NO_CONTENT);
    /* The same state is refused on a plain SC-3000: the size check carries the board's RAM. */
    cogmaster *sc = make_instance();
    if (sc != NULL) {
        cogmaster_media media;
        memset(&media, 0, sizeof media);
        media.size = (uint32_t)sizeof media;
        media.machine = COGMASTER_MACHINE_SC3000;
        CHECK_EQ_U64(cogmaster_load(sc, &media), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(sc, state, size), COGMASTER_STATUS_ERR_STATE_SIZE);
        cogmaster_destroy(sc);
    }
    cogmaster_destroy(m);
    if (m2 != NULL)
        cogmaster_destroy(m2);
    CHECK_EQ_U64(allocs, frees);
    free(body);
    body = NULL;
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"latch", test_latch}, {"load", test_load},   {"refusals", test_refusals},
    {"reset", test_reset}, {"state", test_state}, {"window", test_window},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-megacart <case>\n");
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
