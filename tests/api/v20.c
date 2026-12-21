/* API v20: the BIOS size in cogmaster_info. This pins the grown 80-byte struct,
   every offset the append leaves where it was, and the size-tagged read: a
   caller that declares 76 bytes receives its 76 bytes and reads nothing at
   offset 76, while an 80-byte caller reads 0 under fast boot or the exact
   loaded image size. Every value here is the public surface, never src/. */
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

static cogmaster *new_instance(void)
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

static void load_media(cogmaster *m, const cogmaster_media *media)
{
    CHECK_EQ_U64(cogmaster_load(m, media), COGMASTER_STATUS_OK);
}

int main(void)
{
    CHECK_EQ_U64(COGMASTER_API_VERSION, 20u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK_EQ_U64(COGMASTER_BEHAVIOUR_REVISION, 28u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 19u);

    /* The append grows the struct to 80 and moves no earlier field: every
       offset the previous layout pinned stays where it was. */
    CHECK_EQ_U64(sizeof(cogmaster_info), 80u);
    CHECK_EQ_U64(offsetof(cogmaster_info, size), 0u);
    CHECK_EQ_U64(offsetof(cogmaster_info, machine), 4u);
    CHECK_EQ_U64(offsetof(cogmaster_info, crop_w), 8u);
    CHECK_EQ_U64(offsetof(cogmaster_info, crop_h), 12u);
    CHECK_EQ_U64(offsetof(cogmaster_info, field_w), 16u);
    CHECK_EQ_U64(offsetof(cogmaster_info, field_h), 20u);
    CHECK_EQ_U64(offsetof(cogmaster_info, max_w), 24u);
    CHECK_EQ_U64(offsetof(cogmaster_info, max_h), 28u);
    CHECK_EQ_U64(offsetof(cogmaster_info, fps_num), 32u);
    CHECK_EQ_U64(offsetof(cogmaster_info, fps_den), 36u);
    CHECK_EQ_U64(offsetof(cogmaster_info, par_num), 40u);
    CHECK_EQ_U64(offsetof(cogmaster_info, par_den), 44u);
    CHECK_EQ_U64(offsetof(cogmaster_info, region), 48u);
    CHECK_EQ_U64(offsetof(cogmaster_info, tv), 52u);
    CHECK_EQ_U64(offsetof(cogmaster_info, video_mode), 56u);
    CHECK_EQ_U64(offsetof(cogmaster_info, audio_channels), 60u);
    CHECK_EQ_U64(offsetof(cogmaster_info, fm), 64u);
    CHECK_EQ_U64(offsetof(cogmaster_info, default_port1), 68u);
    CHECK_EQ_U64(offsetof(cogmaster_info, default_port2), 72u);
    CHECK_EQ_U64(offsetof(cogmaster_info, bios_size), 76u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(v.api, 20u);
    CHECK_EQ_U64(v.abi, 1u);
    CHECK_EQ_U64(v.behaviour, 28u);
    CHECK_EQ_U64(v.state, 19u);

    /* A 16 KiB ROM-only image: HALT at $0000. Fast boot reports no BIOS. */
    static uint8_t image[16384];
    image[0] = 0x76u;
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = COGMASTER_MACHINE_SMS2;
    media.image = image;
    media.image_size = sizeof image;

    cogmaster *m = new_instance();
    if (m == NULL) {
        return 1;
    }
    load_media(m, &media);
    cogmaster_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.bios_size, 0u);
    cogmaster_destroy(m);

    /* A BIOS-only boot of each accepted size reports the exact image size: the
       three Master System images on the Master System 2 and the 1 KiB image on
       the Game Gear, each proved through the same public bios_size field. */
    static uint8_t bios_1k[1024];
    static uint8_t bios_8k[8192];
    static uint8_t bios_128k[131072];
    static uint8_t bios_256k[262144];
    bios_1k[0] = 0x76u;
    bios_8k[0] = 0x76u;
    bios_128k[0] = 0x76u;
    bios_256k[0] = 0x76u;
    const struct {
        const uint8_t *bios;
        size_t size;
        uint32_t machine;
    } sizes[] = {
        {bios_8k, sizeof bios_8k, COGMASTER_MACHINE_SMS2},
        {bios_128k, sizeof bios_128k, COGMASTER_MACHINE_SMS2},
        {bios_256k, sizeof bios_256k, COGMASTER_MACHINE_SMS2},
        {bios_1k, sizeof bios_1k, COGMASTER_MACHINE_GG},
    };
    for (size_t i = 0u; i < sizeof sizes / sizeof sizes[0]; i++) {
        cogmaster_media bios_only;
        memset(&bios_only, 0, sizeof bios_only);
        bios_only.size = (uint32_t)sizeof bios_only;
        bios_only.machine = sizes[i].machine;
        bios_only.bios = sizes[i].bios;
        bios_only.bios_size = sizes[i].size;
        m = new_instance();
        if (m == NULL) {
            return 1;
        }
        load_media(m, &bios_only);
        memset(&info, 0, sizeof info);
        info.size = (uint32_t)sizeof info;
        CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(info.bios_size, sizes[i].size);
        cogmaster_destroy(m);
    }

    /* The size tag is the contract: a 76-byte caller receives its 76 bytes and
       the byte at offset 76 is untouched, while an 80-byte caller reads the
       field. The poison is filled first so an overwrite is visible. */
    cogmaster_media large;
    memset(&large, 0, sizeof large);
    large.size = (uint32_t)sizeof large;
    large.machine = COGMASTER_MACHINE_SMS2;
    large.bios = bios_256k;
    large.bios_size = sizeof bios_256k;
    m = new_instance();
    if (m == NULL) {
        return 1;
    }
    load_media(m, &large);
    cogmaster_info poison;
    memset(&poison, 0xA5, sizeof poison);
    poison.size = 76u;
    CHECK_EQ_U64(cogmaster_get_info(m, &poison), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(((const uint8_t *)&poison)[76], 0xA5u);
    memset(&poison, 0xA5, sizeof poison);
    poison.size = (uint32_t)sizeof poison;
    CHECK_EQ_U64(cogmaster_get_info(m, &poison), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(poison.bios_size, 262144u);
    cogmaster_destroy(m);

    CHECK_DONE();
}
