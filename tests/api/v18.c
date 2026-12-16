/* API v18: the size-tagged cheat struct grows a kind field. This pins the
   16-byte layout, both kind constants and the version, then proves the size tag
   is the only encoding contract: the same 16-byte object adds as a Pro Action
   Replay code at $C000 with size 16 and is refused as a Game Genie range error
   with size 12, because kind then reads as its zero default. Every name the
   version adds is used here. */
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
    CHECK_EQ_U64(COGMASTER_API_VERSION, 18u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK_EQ_U64(COGMASTER_BEHAVIOUR_REVISION, 22u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 19u);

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
    CHECK_EQ_U64(v.api, 18u);
    CHECK_EQ_U64(v.behaviour, 22u);
    CHECK_EQ_U64(v.state, 19u);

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

    cogmaster_destroy(m);

    CHECK_DONE();
}
