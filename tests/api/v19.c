/* API v19: the third cheat kind, an X-Terminator work-RAM write. This pins the
   new constant and the unchanged 16-byte layout, then proves the 12- and
   16-byte caller semantics: a 16-byte kind-2 add is admitted only inside
   $C000-$DFFF and refuses a compare, a 12-byte caller still reads kind 0 and
   keeps the shipped Game Genie and Pro Action Replay meanings, and the capacity
   and profile refusals keep their order. Every name the version adds is used
   here. */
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

int main(void)
{
    /* API is a floor at 19, the version this feature first appeared at; a
       later API bump keeps this file's meaning. Behaviour is a floor at 26,
       the revision this feature last shipped at, because it predates the 27
       bump; state stays exact. */
    CHECK(COGMASTER_API_VERSION >= 19u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 26u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    CHECK_EQ_U64(COGMASTER_CHEAT_KIND_GAME_GENIE, 0u);
    CHECK_EQ_U64(COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY, 1u);
    CHECK_EQ_U64(COGMASTER_CHEAT_KIND_X_TERMINATOR, 2u);

    CHECK_EQ_U64(offsetof(cogmaster_cheat, size), 0u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, address), 4u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, compare), 6u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, data), 8u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, kind), 12u);
    CHECK_EQ_U64(sizeof(cogmaster_cheat), 16u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK(v.api >= 19u);
    CHECK(v.behaviour >= 26u);
    CHECK_EQ_U64(v.state, 20u);

    /* A 16 KiB ROM-only image: HALT at $0000 and a cartridge byte at $0100. */
    static uint8_t image[16384];
    image[0] = 0x76u;
    image[0x0100] = 0x01u;

    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    if (m == NULL) {
        return 1;
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);

    /* A 16-byte X-Terminator code is admitted inside $C000-$DFFF only, and a
       compare is an argument refusal. */
    cogmaster_cheat xt;
    memset(&xt, 0, sizeof xt);
    xt.size = (uint32_t)sizeof xt;
    xt.address = 0xC000u;
    xt.compare = COGMASTER_CHEAT_ANY;
    xt.data = 0x42u;
    xt.kind = COGMASTER_CHEAT_KIND_X_TERMINATOR;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &xt), COGMASTER_STATUS_OK);

    xt.address = 0xBFFFu;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &xt), COGMASTER_STATUS_ERR_CHEAT_RANGE);
    xt.address = 0xE000u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &xt), COGMASTER_STATUS_ERR_CHEAT_RANGE);

    xt.address = 0xC100u;
    xt.compare = 0x01u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &xt), COGMASTER_STATUS_ERR_ARGUMENT);
    xt.compare = COGMASTER_CHEAT_ANY;

    /* A 16-byte Pro Action Replay code keeps its shipped meaning: $C000 adds
       and a compare is an argument refusal. */
    cogmaster_cheat par;
    memset(&par, 0, sizeof par);
    par.size = (uint32_t)sizeof par;
    par.address = 0xC000u;
    par.compare = COGMASTER_CHEAT_ANY;
    par.data = 0x43u;
    par.kind = COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par), COGMASTER_STATUS_OK);
    par.compare = 0x01u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par), COGMASTER_STATUS_ERR_ARGUMENT);

    /* A 16-byte Game Genie code substitutes a cartridge read and is still
       refused at $C000. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    cogmaster_cheat gg;
    memset(&gg, 0, sizeof gg);
    gg.size = (uint32_t)sizeof gg;
    gg.address = 0x0100u;
    gg.compare = COGMASTER_CHEAT_ANY;
    gg.data = 0xAAu;
    gg.kind = COGMASTER_CHEAT_KIND_GAME_GENIE;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &gg), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0xAA);
    gg.address = 0xC000u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &gg), COGMASTER_STATUS_ERR_CHEAT_RANGE);

    /* A 12-byte caller reads kind as zero: the same bytes add as a Game Genie
       at $0100 and are a Game Genie range refusal at $C000, even though the
       untagged kind field would name a work-RAM kind. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    cogmaster_cheat legacy;
    memset(&legacy, 0, sizeof legacy);
    legacy.size = 12u;
    legacy.address = 0x0100u;
    legacy.compare = COGMASTER_CHEAT_ANY;
    legacy.data = 0xABu;
    legacy.kind = COGMASTER_CHEAT_KIND_X_TERMINATOR;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &legacy), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0100u), 0xAB);
    legacy.address = 0xC000u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &legacy), COGMASTER_STATUS_ERR_CHEAT_RANGE);

    /* Kind validation runs after capacity: an unknown kind is an argument
       refusal while a slot remains and a capacity refusal when the table is
       full, and one capacity holds all three kinds. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    cogmaster_cheat unknown;
    memset(&unknown, 0, sizeof unknown);
    unknown.size = (uint32_t)sizeof unknown;
    unknown.address = 0x0100u;
    unknown.compare = COGMASTER_CHEAT_ANY;
    unknown.data = 0x90u;
    unknown.kind = 3u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &unknown), COGMASTER_STATUS_ERR_ARGUMENT);

    for (uint32_t i = 0u; i < 63u; i++) {
        cogmaster_cheat fill;
        memset(&fill, 0, sizeof fill);
        fill.size = (uint32_t)sizeof fill;
        fill.address = (uint16_t)(0x1000u + i * 2u);
        fill.compare = COGMASTER_CHEAT_ANY;
        fill.data = (uint8_t)(i + 1u);
        fill.kind = COGMASTER_CHEAT_KIND_GAME_GENIE;
        CHECK_EQ_U64(cogmaster_cheat_add(m, &fill), COGMASTER_STATUS_OK);
    }
    xt.address = 0xC100u;
    xt.compare = COGMASTER_CHEAT_ANY;
    xt.data = 0x62u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &xt), COGMASTER_STATUS_OK);

    CHECK_EQ_U64(cogmaster_cheat_add(m, &unknown), COGMASTER_STATUS_ERR_CHEAT_FULL);
    gg.address = 0x1080u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &gg), COGMASTER_STATUS_ERR_CHEAT_FULL);
    xt.address = 0xC200u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &xt), COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x1000u), 0x01);

    cogmaster_destroy(m);

    /* On an SG-1000 the shared profile refusal precedes kind validation and
       refuses every kind, so an X-Terminator add reports a range refusal. */
    static uint8_t sg[1024];
    sg[0] = 0x76u;

    cogmaster *sgm = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &sgm), COGMASTER_STATUS_OK);
    if (sgm == NULL) {
        return 1;
    }
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = COGMASTER_MACHINE_SG1000;
    media.image = sg;
    media.image_size = sizeof sg;
    CHECK_EQ_U64(cogmaster_load(sgm, &media), COGMASTER_STATUS_OK);

    xt.address = 0xC000u;
    CHECK_EQ_U64(cogmaster_cheat_add(sgm, &xt), COGMASTER_STATUS_ERR_CHEAT_RANGE);
    cogmaster_destroy(sgm);

    CHECK_DONE();
}
