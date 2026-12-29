/* The recorded layout of state format 20, pinned per board: cogmaster-test-state-layout.

   cogmaster__state_record walks the field list that saves and loads a state, so a digest of what it
   reports is a digest of the layout: every field's name, width and bounds in order, and the state's
   size. The 64-byte header goes in by name and width alone, because its bounds follow the release
   and the instance, so a new behaviour revision or API version leaves the pins alone. The
   older-state load reads an earlier release's bytes with today's field list, which is right only
   while that list stays put under one format number.

   A new board needs a new row. A changed row needs a new state format number; the one exception is
   a re-pin for bytes that were reserved until now.

   Each board is walked on four profiles (PAL bounds the beam and the sample phase differently) by
   poking the instance: every cartridge RAM size, the FM unit off and on and every work RAM size.
   Nothing runs, and numbers enter the digest low byte first, so every platform computes the same
   value. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "state.h"
#include "../check.h"

#define MAX_FIELDS 80000u
#define HEADER_BYTES 64u
#define CART_RAM_MAX 32768u
#define IMAGE_SIZE 49152u /* three 16 KiB pages, so the bank bounds are not 0 */
#define PROFILES 4u
#define FNV_OFFSET UINT64_C(0xcbf29ce484222325)
#define FNV_PRIME UINT64_C(0x100000001b3)

/* State format 20, one row per board in board order. */
static const uint64_t pins[] = {
    UINT64_C(0x5907523066d1c26a), UINT64_C(0x056f1ac231ee5cea), UINT64_C(0x24d0592c160fe22e),
    UINT64_C(0xe9db0de3397f4dea), UINT64_C(0x70a7f046c616b5f6), UINT64_C(0x087f386cb5f86276),
    UINT64_C(0x17f73b58cf931af6), UINT64_C(0x9f68d40bc7cd4a76), UINT64_C(0x343a9aed799568f6),
    UINT64_C(0x666a4612afb1cd76), UINT64_C(0x88a074f0eb2cef84), UINT64_C(0xadb8a3d9902778ae),
    UINT64_C(0xf5abb3c2f1af36da), UINT64_C(0x5048cd2944979a76), UINT64_C(0x5fc0d0155e3252f6),
    UINT64_C(0x31b7c17f618c03ae), UINT64_C(0xd1e79c18310d8e6a), UINT64_C(0x7e4f64a9fc2a28ea),
    UINT64_C(0xcfd5ed086a97df6a), UINT64_C(0x37f5775bbc4ec6ae),
};
_Static_assert(COGMASTER_STATE_FORMAT_VERSION == 20u, "a new state format: pin every board again");
_Static_assert(sizeof pins / sizeof pins[0] == COGMASTER__BOARD_COUNT, "a new board: pin its row");

static const struct profile {
    uint32_t machine, video_mode, tv;
} profiles[PROFILES] = {
    {COGMASTER_MACHINE_SMS2, COGMASTER_VIDEO_AUTO, COGMASTER_TV_NTSC},
    {COGMASTER_MACHINE_SMS2, COGMASTER_VIDEO_AUTO, COGMASTER_TV_PAL},
    {COGMASTER_MACHINE_GG, COGMASTER_VIDEO_GG, COGMASTER_TV_NTSC},
    {COGMASTER_MACHINE_SG1000, COGMASTER_VIDEO_AUTO, COGMASTER_TV_NTSC},
};

static struct cogmaster__state_field fields[MAX_FIELDS];
static uint8_t image[IMAGE_SIZE];
static uint8_t cart_ram[CART_RAM_MAX];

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

static cogmaster *make(const struct profile *p)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    media.machine = p->machine;
    media.video_mode = p->video_mode;
    media.region = COGMASTER_REGION_EXPORT;
    media.tv = p->tv;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

static uint64_t fnv8(uint64_t h, uint8_t b)
{
    return (h ^ b) * FNV_PRIME;
}

static uint64_t number(uint64_t h, uint64_t v)
{
    for (uint32_t i = 0u; i < 8u; i++) {
        h = fnv8(h, (uint8_t)(v >> (8u * i)));
    }
    return h;
}

/* Whether two fields put the same thing in the digest. */
static int same(const struct cogmaster__state_field *a, const struct cogmaster__state_field *b)
{
    int header = a->offset < HEADER_BYTES;
    return header == (b->offset < HEADER_BYTES) && a->width == b->width &&
           (header || (a->min == b->min && a->max == b->max)) && strcmp(a->name, b->name) == 0;
}

/* h carried over m's recorded fields and state size. */
static uint64_t layout(const cogmaster *m, uint64_t h)
{
    size_t n = cogmaster__state_record(m, fields, MAX_FIELDS);
    CHECK(n > 0u && n <= MAX_FIELDS);
    if (n > MAX_FIELDS) {
        return h;
    }
    size_t run;
    for (size_t i = 0u; i < n; i += run) {
        const struct cogmaster__state_field *f = &fields[i];
        /* Equal neighbours, the RAM bytes above all, go in once with their count. */
        run = 1u;
        while (i + run < n && same(f, &fields[i + run])) {
            run++;
        }
        size_t length = strlen(f->name) + 1u;
        for (size_t c = 0u; c < length; c++) {
            h = fnv8(h, (uint8_t)f->name[c]);
        }
        h = number(h, f->width);
        if (f->offset >= HEADER_BYTES) {
            h = number(h, f->min);
            h = number(h, f->max);
        }
        h = number(h, run);
    }
    return number(h, cogmaster__state_size(m));
}

/* h carried over one board's variants on m, which is left as it was so that destroy frees what
   the load allocated. */
static uint64_t walk(cogmaster *m, uint32_t board, uint64_t h)
{
    /* 128 bytes is the Sega EEPROM's. */
    static const uint32_t ram_sizes[5] = {0u, 128u, 2048u, 8192u, CART_RAM_MAX};
    static const uint32_t work_rams[3] = {0x400u, 0x800u, COGMASTER__RAM_SIZE};
    const struct cogmaster__cart cart = m->cart;
    const uint32_t fm_unit = m->fm_unit, fm_mask = m->fm_mask, ram_length = m->ram_length;
    m->cart.board = board;
    m->cart.ram = cart_ram;
    for (size_t s = 0u; s < 5u; s++) {
        m->cart.ram_size = ram_sizes[s];
        for (uint32_t fm = 0u; fm < 2u; fm++) {
            m->fm_unit = fm;
            m->fm_mask = fm != 0u ? 3u : 0u; /* the $F2 bits, as a load sets them */
            for (size_t r = 0u; r < 3u; r++) {
                m->ram_length = work_rams[r];
                h = layout(m, h);
            }
        }
    }
    m->cart = cart;
    m->fm_unit = fm_unit;
    m->fm_mask = fm_mask;
    m->ram_length = ram_length;
    return h;
}

int main(void)
{
    static const uint8_t loop[] = {0xF3u, 0x18u, 0xFEu}; /* DI, then a jump to itself */
    memcpy(image, loop, sizeof loop);
    cogmaster *m[PROFILES];
    for (size_t p = 0u; p < PROFILES; p++) {
        m[p] = make(&profiles[p]);
    }
    if (check_failures != 0) {
        CHECK_DONE();
    }
    CHECK(cogmaster__native_gg(m[2]) && cogmaster__tms(m[3]));
    for (uint32_t board = 0u; board < COGMASTER__BOARD_COUNT; board++) {
        uint64_t h = FNV_OFFSET;
        for (size_t p = 0u; p < PROFILES; p++) {
            h = walk(m[p], board, h);
        }
        if (h != pins[board]) {
            fprintf(stderr, "board %lu: digest 0x%016llx, pinned 0x%016llx\n", (unsigned long)board,
                    (unsigned long long)h, (unsigned long long)pins[board]);
            check_failures++;
        }
    }
    for (size_t p = 0u; p < PROFILES; p++) {
        cogmaster_destroy(m[p]);
    }
    CHECK_DONE();
}
