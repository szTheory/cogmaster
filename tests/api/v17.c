/* API v17: the read-substitution registration surface. The size-tagged
   cogmaster_cheat struct, its two entry points and the two appended refusal
   statuses, with the table's fixed capacity and the add-time bounds proven
   through the public API. Every name the version adds is used here. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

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

static cogmaster *make_instance(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    return m;
}

static cogmaster_status load_rom_only(cogmaster *m, const void *image, size_t n)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = n;
    return cogmaster_load(m, &media);
}

static cogmaster_status load_sg(cogmaster *m, const void *image, size_t n)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = COGMASTER_MACHINE_SG1000;
    media.image = image;
    media.image_size = n;
    return cogmaster_load(m, &media);
}

int main(void)
{
    CHECK(COGMASTER_API_VERSION >= 17u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 26u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);
    CHECK_EQ_U64(COGMASTER_STATUS_ERR_CHEAT_FULL, 13u);
    CHECK_EQ_U64(COGMASTER_STATUS_ERR_CHEAT_RANGE, 14u);
    CHECK_EQ_U64(COGMASTER_CHEAT_ANY, 0x100u);

    /* The versions twin that v14-v16 carry. The API is at least 17; behaviour
       is a floor at 26, the revision this feature last shipped at, because it
       predates the 27 bump; state stays exact because it does not move. */
    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK(v.api >= 17u);
    CHECK(v.behaviour >= 26u);
    CHECK_EQ_U64(v.state, 20u);

    CHECK_EQ_U64(offsetof(cogmaster_cheat, size), 0u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, address), 4u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, compare), 6u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, data), 8u);
    CHECK(sizeof(cogmaster_cheat) >= 12u);

    /* A 16 KiB ROM-only image: HALT at $0000 and $01 at $0100. */
    static uint8_t image[16384];
    image[0] = 0x76u;
    image[0x0100] = 0x01u;

    cogmaster_cheat code;
    memset(&code, 0, sizeof code);
    code.size = (uint32_t)sizeof code;
    code.address = 0x0100u;
    code.compare = 0x01u;
    code.data = 0xAAu;

    cogmaster *m = make_instance();
    if (m == NULL) {
        return 1;
    }

    /* Before any load the table has nothing to attach to. */
    CHECK_EQ_U64(cogmaster_cheat_add(m, &code), COGMASTER_STATUS_ERR_NO_CONTENT);

    CHECK_EQ_U64(load_rom_only(m, image, sizeof image), COGMASTER_STATUS_OK);

    /* The compare byte matches the original byte, so the read substitutes. */
    CHECK_EQ_U64(cogmaster_cheat_add(m, &code), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0xAAu);

    /* A code with no compare byte always substitutes. */
    cogmaster_cheat any;
    memset(&any, 0, sizeof any);
    any.size = (uint32_t)sizeof any;
    any.address = 0x0102u;
    any.compare = COGMASTER_CHEAT_ANY;
    any.data = 0xBBu;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &any), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0102u), 0xBBu);

    /* Clearing restores the original bytes; clearing an empty table is OK. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0x01u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0102u), 0x00u);
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);

    /* The four documented refusals. */
    CHECK_EQ_U64(cogmaster_cheat_add(NULL, &code), COGMASTER_STATUS_ERR_ARGUMENT);
    cogmaster_cheat short_size = code;
    /* 11 is one below the first released 12-byte size, so a caller built
       against API 17 is refused as a struct-size error even after the struct
       grows. */
    short_size.size = 11u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &short_size), COGMASTER_STATUS_ERR_STRUCT_SIZE);
    cogmaster_cheat bad_compare = code;
    bad_compare.compare = 0x101u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &bad_compare), COGMASTER_STATUS_ERR_ARGUMENT);

    cogmaster_destroy(m);

    /* A fresh 64 KiB image accepts 64 codes and refuses the 65th. */
    static uint8_t big[65536];
    big[0] = 0x76u;
    cogmaster *full = make_instance();
    if (full == NULL) {
        return 1;
    }
    CHECK_EQ_U64(load_rom_only(full, big, sizeof big), COGMASTER_STATUS_OK);
    for (uint32_t i = 0u; i < 64u; i++) {
        cogmaster_cheat fill;
        memset(&fill, 0, sizeof fill);
        fill.size = (uint32_t)sizeof fill;
        fill.address = (uint16_t)i;
        fill.compare = COGMASTER_CHEAT_ANY;
        fill.data = (uint8_t)i;
        CHECK_EQ_U64(cogmaster_cheat_add(full, &fill), COGMASTER_STATUS_OK);
    }
    CHECK_EQ_U64(cogmaster_cheat_add(full, &code), COGMASTER_STATUS_ERR_CHEAT_FULL);
    cogmaster_destroy(full);

    /* The SG-1000 has no cartridge-read funnel to patch. */
    static uint8_t sg[1024];
    sg[0] = 0x76u;
    cogmaster *sgm = make_instance();
    if (sgm == NULL) {
        return 1;
    }
    CHECK_EQ_U64(load_sg(sgm, sg, sizeof sg), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_cheat_add(sgm, &code), COGMASTER_STATUS_ERR_CHEAT_RANGE);
    cogmaster_destroy(sgm);

    CHECK_DONE();
}
