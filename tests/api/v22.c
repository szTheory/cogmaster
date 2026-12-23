/* API v22: the public keyboard matrix in cogmaster_input. This pins the grown
   60-byte struct, every offset the append leaves where it was, and the
   size-tagged read: a caller that declares 48 bytes is accepted with its pads
   decoded and its keys none, while a 60-byte caller's three key words are
   stored. A set reserved bit in the third word is refused whole and changes
   nothing. Every value here is the public surface, never src/. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

#define STATE_CAP 300000u

/* The struct as API versions 12 to 21 had it: declared here, not taken from
   the header that has since grown. */
typedef struct legacy_input {
    uint32_t size;
    uint32_t p1, p2;
    uint32_t pause, reset, start;
    uint32_t port1, port2;
    int32_t x1, y1, x2, y2;
} legacy_input;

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

static void load_sms2(cogmaster *m)
{
    static uint8_t image[16384];
    image[0] = 0x76u;
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = COGMASTER_MACHINE_SMS2;
    media.image = image;
    media.image_size = sizeof image;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
}

static void save_state(const cogmaster *m, uint8_t *buf, size_t capacity)
{
    CHECK_EQ_U64(cogmaster_state_save(m, buf, capacity), COGMASTER_STATUS_OK);
}

int main(void)
{
    CHECK_EQ_U64(COGMASTER_API_VERSION, 23u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK_EQ_U64(COGMASTER_BEHAVIOUR_REVISION, 31u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(v.api, 23u);
    CHECK_EQ_U64(v.abi, 1u);
    CHECK_EQ_U64(v.behaviour, 31u);
    CHECK_EQ_U64(v.state, 20u);

    /* The append grows the struct to 60 and moves no earlier field. The three
       key words are contiguous after y2 at 44. */
    CHECK_EQ_U64(sizeof(cogmaster_input), 60u);
    CHECK_EQ_U64(offsetof(cogmaster_input, size), 0u);
    CHECK_EQ_U64(offsetof(cogmaster_input, p1), 4u);
    CHECK_EQ_U64(offsetof(cogmaster_input, p2), 8u);
    CHECK_EQ_U64(offsetof(cogmaster_input, pause), 12u);
    CHECK_EQ_U64(offsetof(cogmaster_input, reset), 16u);
    CHECK_EQ_U64(offsetof(cogmaster_input, start), 20u);
    CHECK_EQ_U64(offsetof(cogmaster_input, port1), 24u);
    CHECK_EQ_U64(offsetof(cogmaster_input, port2), 28u);
    CHECK_EQ_U64(offsetof(cogmaster_input, x1), 32u);
    CHECK_EQ_U64(offsetof(cogmaster_input, y1), 36u);
    CHECK_EQ_U64(offsetof(cogmaster_input, x2), 40u);
    CHECK_EQ_U64(offsetof(cogmaster_input, y2), 44u);
    CHECK_EQ_U64(offsetof(cogmaster_input, keys), 48u);
    /* MSVC's C offsetof takes a member name, not a subscript (error C2057). */
    CHECK_EQ_U64(offsetof(cogmaster_input, keys) + sizeof(((cogmaster_input *)0)->keys[0]), 52u);
    CHECK_EQ_U64(offsetof(cogmaster_input, keys) + 2 * sizeof(((cogmaster_input *)0)->keys[0]),
                 56u);

    cogmaster *m = make_instance();
    if (m == NULL) {
        return 1;
    }
    load_sms2(m);

    size_t size = cogmaster_state_size(m);
    CHECK(size > 0u && size <= STATE_CAP);
    uint8_t *before = (uint8_t *)malloc(STATE_CAP);
    uint8_t *after = (uint8_t *)malloc(STATE_CAP);
    if (before == NULL || after == NULL) {
        exit(1);
    }

    /* A 48-byte caller owns no key bytes: its pads decode and its keys read as
       none, so the state equals one taken after a full-size call with zero
       keys. The legacy struct is declared here, not taken from the header. */
    CHECK_EQ_U64(sizeof(legacy_input), 48u);
    legacy_input legacy;
    memset(&legacy, 0, sizeof legacy);
    legacy.size = (uint32_t)sizeof legacy;
    legacy.p1 = 5u;
    legacy.port2 = COGMASTER_DEVICE_NONE;
    CHECK_EQ_U64(cogmaster_set_input(m, (const cogmaster_input *)(const void *)&legacy),
                 COGMASTER_STATUS_OK);
    save_state(m, before, STATE_CAP);

    cogmaster_input full;
    memset(&full, 0, sizeof full);
    full.size = (uint32_t)sizeof full;
    full.p1 = 5u;
    full.port2 = COGMASTER_DEVICE_NONE;
    CHECK_EQ_U64(cogmaster_set_input(m, &full), COGMASTER_STATUS_OK);
    save_state(m, after, STATE_CAP);
    CHECK(memcmp(before, after, size) == 0);

    /* A full-size caller's key words are stored: a set key moves the state. */
    full.keys[0] = 1u;
    CHECK_EQ_U64(cogmaster_set_input(m, &full), COGMASTER_STATUS_OK);
    save_state(m, after, STATE_CAP);
    CHECK(memcmp(before, after, size) != 0);
    full.keys[0] = 0u;

    /* The top 12 bits of the third word are reserved: a set one is refused
       whole, and the refusal leaves the pending input and the state as they
       were. */
    CHECK_EQ_U64(cogmaster_set_input(m, &full), COGMASTER_STATUS_OK);
    save_state(m, before, STATE_CAP);
    full.keys[2] = 1u << 20;
    CHECK_EQ_U64(cogmaster_set_input(m, &full), COGMASTER_STATUS_ERR_ARGUMENT);
    save_state(m, after, STATE_CAP);
    CHECK(memcmp(before, after, size) == 0);

    /* The bottom 20 bits of the third word are matrix cells, not reserved. */
    full.keys[2] = 0x000FFFFFu;
    CHECK_EQ_U64(cogmaster_set_input(m, &full), COGMASTER_STATUS_OK);

    free(before);
    free(after);
    cogmaster_destroy(m);
    CHECK_DONE();
}
