/* API v21: the SC-3000 machine value, its load path and the 2 KiB work RAM.
   An SC-3000 image loads as machine 5 through the public API, reports the
   SG-1000 family's video, audio and FM profile, exposes 2 KiB of work RAM, and
   refuses the profiles the console did not have. Every name the version adds is
   used here. */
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

static cogmaster_status load_sc(cogmaster *m, const void *image, size_t n, cogmaster_media *media)
{
    memset(media, 0, sizeof *media);
    media->size = (uint32_t)sizeof *media;
    media->machine = COGMASTER_MACHINE_SC3000;
    media->image = image;
    media->image_size = n;
    return cogmaster_load(m, media);
}

int main(void)
{
    CHECK_EQ_U64(COGMASTER_API_VERSION, 26u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK_EQ_U64(COGMASTER_BEHAVIOUR_REVISION, 34u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(v.api, 26u);
    CHECK_EQ_U64(v.abi, 1u);
    CHECK_EQ_U64(v.behaviour, 34u);
    CHECK_EQ_U64(v.state, 20u);

    CHECK_EQ_U64(COGMASTER_MACHINE_SC3000, 5u);

    /* A 2 KiB HALT image: the CPU stops and the frame runs to its deadline. */
    static uint8_t image[2048];
    image[0] = 0x76u;

    cogmaster *m = make_instance();
    if (m == NULL) {
        return 1;
    }
    cogmaster_media media;
    CHECK_EQ_U64(load_sc(m, image, sizeof image, &media), COGMASTER_STATUS_OK);

    cogmaster_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);
    CHECK_EQ_U64(info.audio_channels, 1u);
    CHECK_EQ_U64(info.fm, COGMASTER_FM_OFF);
    CHECK_EQ_U64(info.bios_size, 0u);

    /* 2 KiB of work RAM, mirrored every 2 KiB through $FFFF. */
    uint8_t *ram = NULL;
    size_t ram_length = 0;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK_EQ_U64(ram_length, 2048u);

    /* The console had no BIOS, no FM unit and no Game Gear video mode; each is
       refused and leaves the instance as it was. PAL is accepted on the export
       console and refused on a Japanese one. */
    static uint8_t bios[8192];
    CHECK_EQ_U64(load_sc(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.bios = bios;
    media.bios_size = sizeof bios;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(load_sc(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.fm = COGMASTER_FM_ON;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(load_sc(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.video_mode = COGMASTER_VIDEO_GG;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(load_sc(m, image, sizeof image, &media), COGMASTER_STATUS_OK);
    media.tv = COGMASTER_TV_PAL;
    media.region = COGMASTER_REGION_EXPORT;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    media.region = COGMASTER_REGION_JAPAN;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SC3000);

    cogmaster_destroy(m);
    CHECK_DONE();
}
