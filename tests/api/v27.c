/* API v27: the older-state load, the check that answers for it without loading, and the oldest
   behaviour revision they take, at compile time and in cogmaster_versions. This holds API 27,
   behaviour revision 34 and an oldest revision of 30 as floors and pins ABI 1 and state format 20.
   A state an older release wrote is proved in tests/core/test_state_older.c; here the calls take
   this build's own state and answer for their arguments. Every value here is the public surface,
   never src/. */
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
    CHECK(COGMASTER_API_VERSION >= 27u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 34u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);
    CHECK(COGMASTER_STATE_OLDEST_BEHAVIOUR >= 30);
    CHECK(COGMASTER_STATE_OLDEST_BEHAVIOUR <= COGMASTER_BEHAVIOUR_REVISION);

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
    uint8_t byte = 0u;
    CHECK_EQ_U64(cogmaster_state_load_older(NULL, &byte, 1u), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_state_load_older(m, NULL, 1u), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_state_load_older(m, &byte, 1u), COGMASTER_STATUS_ERR_NO_CONTENT);
    /* The revision is written before any check, and is 0 where there is no state header. */
    uint32_t behaviour = 7u;
    CHECK_EQ_U64(cogmaster_state_check(NULL, NULL, 0u, &behaviour), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(behaviour, 0u);
    behaviour = 7u;
    CHECK_EQ_U64(cogmaster_state_check(m, &byte, 1u, &behaviour), COGMASTER_STATUS_ERR_NO_CONTENT);
    CHECK_EQ_U64(behaviour, 0u);

    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    size_t size = cogmaster_state_size(m);
    uint8_t *state = (uint8_t *)malloc(size);
    if (state == NULL) {
        return 1;
    }
    CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_load_older(m, state, size), COGMASTER_STATUS_OK);
    behaviour = 0u;
    CHECK_EQ_U64(cogmaster_state_check(m, state, size, &behaviour), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(behaviour, COGMASTER_BEHAVIOUR_REVISION);
    CHECK_EQ_U64(cogmaster_state_check(m, state, size, NULL), COGMASTER_STATUS_OK);
    behaviour = 0u;
    CHECK_EQ_U64(cogmaster_state_check(NULL, state, size, &behaviour),
                 COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(behaviour, COGMASTER_BEHAVIOUR_REVISION);
    free(state);
    cogmaster_destroy(m);

    /* The appended field, and a caller of the first released 32 bytes. */
    CHECK(sizeof(cogmaster_versions) >= 36u);
    CHECK_EQ_U64(offsetof(cogmaster_versions, state_oldest_behaviour), 32u);
    cogmaster_versions v;
    memset(&v, 0, sizeof v);
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK(v.api >= 27u);
    CHECK_EQ_U64(v.state_oldest_behaviour, COGMASTER_STATE_OLDEST_BEHAVIOUR);
    memset(&v, 0xA5, sizeof v);
    v.size = 32u;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(v.state, 20u);
    CHECK_EQ_HEX(v.state_oldest_behaviour, 0xA5A5A5A5u);

    CHECK_DONE();
}
