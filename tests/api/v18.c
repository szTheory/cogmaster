/* API v18: the size-tagged cheat struct grows a kind field. This pins the
   16-byte layout, both kind constants and the version as a lower bound, then
   proves the size tag
   is the only encoding contract: the same 16-byte object adds as a Pro Action
   Replay code at $C000 with size 16 and is refused as a Game Genie range error
   with size 12, because kind then reads as its zero default. It also pins the
   admission order: kind validation runs after capacity and the profile refusal.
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

int main(void)
{
    CHECK(COGMASTER_API_VERSION >= 18u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    /* Behaviour is a floor at 26, the revision this feature last shipped at,
       because it predates the 27 bump; state stays exact because it does not
       move. */
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 26u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    CHECK_EQ_U64(COGMASTER_CHEAT_KIND_GAME_GENIE, 0u);
    CHECK_EQ_U64(COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY, 1u);

    CHECK_EQ_U64(offsetof(cogmaster_cheat, size), 0u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, address), 4u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, compare), 6u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, data), 8u);
    CHECK_EQ_U64(offsetof(cogmaster_cheat, kind), 12u);
    CHECK_EQ_U64(sizeof(cogmaster_cheat), 16u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK(v.api >= 18u);
    CHECK(v.behaviour >= 26u);
    CHECK_EQ_U64(v.state, 20u);

    /* A 16 KiB ROM-only image: HALT at $0000. */
    static uint8_t image[16384];
    image[0] = 0x76u;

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

    /* A 16-byte Pro Action Replay code at $C000 is accepted. */
    cogmaster_cheat par;
    memset(&par, 0, sizeof par);
    par.size = (uint32_t)sizeof par;
    par.address = 0xC000u;
    par.compare = COGMASTER_CHEAT_ANY;
    par.data = 0x42u;
    par.kind = COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par), COGMASTER_STATUS_OK);

    /* The same bytes with a 12-byte tag read kind as zero, so $C000 is a Game
       Genie range error rather than an accepted Pro Action Replay add. This is
       the public proof the size tag gates the kind read. */
    par.size = 12u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par), COGMASTER_STATUS_ERR_CHEAT_RANGE);

    /* A 12-byte tag is also the legacy Game Genie caller: a low address adds. */
    par.size = 12u;
    par.address = 0x0100u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par), COGMASTER_STATUS_OK);

    /* Kind validation runs after capacity and the profile refusal, so a
       malformed kind does not pre-empt the shipped status order. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);

    /* 63 entries leave one slot. An unknown kind at a legal address is an
       argument refusal and consumes no slot, so the next add still fits and the
       one after that is full. An unknown kind on the full table then reports
       capacity first. */
    for (uint32_t i = 0u; i < 63u; i++) {
        cogmaster_cheat fill;
        memset(&fill, 0, sizeof fill);
        fill.size = (uint32_t)sizeof fill;
        fill.address = (uint16_t)(0x1000u + i * 2u);
        fill.compare = COGMASTER_CHEAT_ANY;
        fill.data = (uint8_t)(i + 1u);
        CHECK_EQ_U64(cogmaster_cheat_add(m, &fill), COGMASTER_STATUS_OK);
    }
    cogmaster_cheat unknown;
    memset(&unknown, 0, sizeof unknown);
    unknown.size = (uint32_t)sizeof unknown;
    unknown.address = 0x0100u;
    unknown.compare = COGMASTER_CHEAT_ANY;
    unknown.data = 0x90u;
    unknown.kind = 3u;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &unknown), COGMASTER_STATUS_ERR_ARGUMENT);

    cogmaster_cheat last;
    memset(&last, 0, sizeof last);
    last.size = (uint32_t)sizeof last;
    last.address = 0x1080u;
    last.compare = COGMASTER_CHEAT_ANY;
    last.data = 0xEEu;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &last), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_cheat_add(m, &last), COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_U64(cogmaster_cheat_add(m, &unknown), COGMASTER_STATUS_ERR_CHEAT_FULL);
    CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x1000u), 0x01u);

    /* A Pro Action Replay struct carrying a compare is an argument refusal, and
       a valid add still fits afterwards. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    cogmaster_cheat par_compare;
    memset(&par_compare, 0, sizeof par_compare);
    par_compare.size = (uint32_t)sizeof par_compare;
    par_compare.address = 0xC100u;
    par_compare.compare = 0x01u;
    par_compare.data = 0x55u;
    par_compare.kind = COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par_compare), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par), COGMASTER_STATUS_OK);

    cogmaster_destroy(m);

    /* On an SG-1000 the shared profile refusal precedes kind validation, so an
       unknown kind reports a range refusal rather than an argument refusal. The
       profile refuses every kind, so nothing can have been added. */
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

    unknown.address = 0xC000u;
    CHECK_EQ_U64(cogmaster_cheat_add(sgm, &unknown), COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(cogmaster_cheat_add(sgm, &par_compare), COGMASTER_STATUS_ERR_CHEAT_RANGE);
    cogmaster_destroy(sgm);

    CHECK_DONE();
}
