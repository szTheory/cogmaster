/* API v16: the SG-1000 machine value and its load path, with the three
   version numbers. An SG-1000 image loads as machine 4 through the public
   API and every profile combination the console did not have is refused.
   Every name the version adds is used here. */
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

static cogmaster_status load_sg(cogmaster *m, const void *image, size_t n, cogmaster_media *media)
{
    memset(media, 0, sizeof *media);
    media->size = (uint32_t)sizeof *media;
    media->machine = COGMASTER_MACHINE_SG1000;
    media->image = image;
    media->image_size = n;
    return cogmaster_load(m, media);
}

int main(void)
{
    CHECK(COGMASTER_API_VERSION >= 16u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 20u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK(cogmaster_get_versions(&v) == COGMASTER_STATUS_OK);
    CHECK(v.api >= 16u);
    CHECK(v.behaviour >= 20u);
    CHECK_EQ_U64(v.state, 20u);

    CHECK_EQ_U64(COGMASTER_MACHINE_SG1000, 4u);

    /* A 1 KiB HALT image: the CPU stops and the frame runs to its deadline. */
    static uint8_t image[1024];
    image[0] = 0x76u;

    cogmaster *m = make_instance();
    if (m == NULL) {
        return 1;
    }
    cogmaster_media media;
    CHECK_EQ_U64(load_sg(m, image, sizeof image, &media), COGMASTER_STATUS_OK);

    cogmaster_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);
    CHECK_EQ_U64(info.fm, COGMASTER_FM_OFF);
    CHECK_EQ_U64(info.audio_channels, 1u);
    CHECK_EQ_U64(info.region, COGMASTER_REGION_EXPORT);
    CHECK_EQ_U64(info.tv, COGMASTER_TV_NTSC);

    /* 1 KiB of work RAM, mirrored through $FFFF, and a fast boot that
       leaves it zeroed with no $AB byte. */
    uint8_t *ram = NULL;
    size_t ram_length = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK_EQ_U64(ram_length, 1024u);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0u);

    /* The console had no FM unit, no BIOS and no Game Gear video mode; each
       is refused and leaves the instance as it was. API 21 lifted the PAL
       refusal (PAL + EXPORT is the SC-3000's television); the v21 twin pins
       the current refusal matrix. */
    static uint8_t bios[8192];
    CHECK_EQ_U64(load_sg(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.tv = COGMASTER_TV_PAL;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(load_sg(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.fm = COGMASTER_FM_ON;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(load_sg(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.bios = bios;
    media.bios_size = sizeof bios;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(load_sg(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.video_mode = COGMASTER_VIDEO_GG;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SG1000);

    cogmaster_destroy(m);
    CHECK_DONE();
}
