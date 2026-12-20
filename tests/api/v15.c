/* API v15: the public saved-state surface over a caller-owned buffer and the
   writable system-RAM accessor, with three appended refusal statuses. Every
   struct size and offset is pinned again unchanged here. Every name the
   version adds is used here. */
#include <stddef.h>
#include <stdint.h>
#include "cogmaster.h"
#include "../check.h"

int main(void)
{
    CHECK(COGMASTER_API_VERSION >= 15u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 19u);
    CHECK(COGMASTER_STATE_FORMAT_VERSION >= 18u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK(cogmaster_get_versions(&v) == COGMASTER_STATUS_OK);
    CHECK(v.api >= 15u);
    CHECK(v.behaviour >= 19u);
    CHECK(v.state >= 18u);

    CHECK_EQ_U64(COGMASTER_STATUS_ERR_STATE_SIZE, 10u);
    CHECK_EQ_U64(COGMASTER_STATUS_ERR_STATE_VERSION, 11u);
    CHECK_EQ_U64(COGMASTER_STATUS_ERR_STATE_CORRUPT, 12u);

    CHECK_EQ_U64(cogmaster_state_size(NULL), 0u);
    CHECK_EQ_U64(cogmaster_state_save(NULL, NULL, 0u), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_state_load(NULL, NULL, 0u), COGMASTER_STATUS_ERR_ARGUMENT);
    uint8_t *ram = (uint8_t *)(uintptr_t)1u;
    size_t length = 1u;
    CHECK_EQ_U64(cogmaster_get_system_ram(NULL, &ram, &length), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK(ram == NULL);
    CHECK_EQ_U64(length, 0u);

    const size_t p = sizeof(void *);
    CHECK_EQ_U64(offsetof(cogmaster_media, video_mode), p == 8u ? 40u : 24u);
    CHECK_EQ_U64(offsetof(cogmaster_media, fm), p == 8u ? 48u : 28u);
    CHECK_EQ_U64(offsetof(cogmaster_media, bios), p == 8u ? 56u : 32u);
    CHECK_EQ_U64(offsetof(cogmaster_media, bios_size), p == 8u ? 64u : 36u);
    CHECK_EQ_U64(sizeof(cogmaster_media), p == 8u ? 72u : 40u);
#if UINTPTR_MAX > UINT32_MAX
    cogmaster_media pad = {0};
    CHECK_EQ_U64(offsetof(cogmaster_media, reserved3), 52u);
    CHECK_EQ_U64(pad.reserved3, 0u);
#endif

    CHECK_EQ_U64(sizeof(cogmaster_input), 48u);
    CHECK_EQ_U64(sizeof(cogmaster_run_result), 24u);
    /* The API 20 append grows the struct to 80; every earlier offset stays. */
    CHECK_EQ_U64(sizeof(cogmaster_info), 80u);
    CHECK_EQ_U64(sizeof(cogmaster_cart_info), 536u);
    CHECK_DONE();
}
