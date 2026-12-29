/* API v28: a host may ask for a battery span on a cartridge the table does not identify, with
   cogmaster_media.unidentified_battery, and reads that span as COGMASTER_BATTERY_ASSUMED. This
   holds API 28 and behaviour revision 34 as floors and pins ABI 1, state format 20 and where the
   field sits. What the span covers is proved in tests/mapper/test_battery.c; here the field is
   stored or refused. Every value here is the public surface, never src/. */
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
    CHECK(COGMASTER_API_VERSION >= 28u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 34u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);
    CHECK_EQ_U64(COGMASTER_BATTERY_ASSUMED, 4u);

    const size_t p = sizeof(void *);
    CHECK_EQ_U64(offsetof(cogmaster_media, unidentified_battery), p == 8u ? 72u : 40u);
    CHECK(sizeof(cogmaster_media) >= (p == 8u ? 80u : 44u));
#if UINTPTR_MAX > UINT32_MAX
    CHECK_EQ_U64(offsetof(cogmaster_media, reserved4), 76u);
#endif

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
    media.unidentified_battery = 1u;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_battery b;
    memset(&b, 0, sizeof b);
    b.size = (uint32_t)sizeof b;
    CHECK_EQ_U64(cogmaster_get_battery(m, &b), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(b.knowledge, COGMASTER_BATTERY_NONE);

    media.unidentified_battery = 2u;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    cogmaster_destroy(m);

    CHECK_DONE();
}
