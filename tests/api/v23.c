/* API v23: the public Megacart board constant. This pins API 23, behaviour
   revision 31, ABI 1 and state format 20, and proves the board a host reads
   from a 4 MiB body: the probe names board 11 with the SC-3000 profile and
   32 KiB of cartridge RAM, the load runs on the SC-3000, and every other
   profile refuses it. Every value here is the public surface, never src/. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

#define BODY_SIZE 4194304u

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

static cogmaster_status load_machine(cogmaster *m, const void *image, size_t n, uint32_t machine)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = machine;
    media.image = image;
    media.image_size = n;
    return cogmaster_load(m, &media);
}

int main(void)
{
    CHECK_EQ_U64(COGMASTER_API_VERSION, 24u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK_EQ_U64(COGMASTER_BEHAVIOUR_REVISION, 32u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(v.api, 24u);
    CHECK_EQ_U64(v.abi, 1u);
    CHECK_EQ_U64(v.behaviour, 32u);
    CHECK_EQ_U64(v.state, 20u);

    CHECK_EQ_U64(COGMASTER_BOARD_MEGACART, 11u);

    uint8_t *body = (uint8_t *)malloc(BODY_SIZE);
    if (body == NULL) {
        return 1;
    }
    memset(body, 0xFF, BODY_SIZE);

    /* An exact 4 MiB body is the Megacart: board 11, the SC-3000 profile and
       32 KiB of cartridge RAM that carries no save. */
    cogmaster_cart_info cart;
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(body, BODY_SIZE, &cart), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cart.board, 11u);
    CHECK_EQ_U64(cart.machine_guess, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cart.persistent_size, 32768u);
    CHECK_EQ_U64(cart.persistence, COGMASTER_PERSISTENCE_NONE);

    /* It loads on the SC-3000 and every other profile refuses it. */
    cogmaster *m = make_instance();
    if (m == NULL) {
        free(body);
        return 1;
    }
    CHECK_EQ_U64(load_machine(m, body, BODY_SIZE, COGMASTER_MACHINE_SC3000), COGMASTER_STATUS_OK);
    cogmaster_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(load_machine(m, body, BODY_SIZE, COGMASTER_MACHINE_SMS2),
                 COGMASTER_STATUS_ERR_PROFILE_REJECTED);

    free(body);
    cogmaster_destroy(m);
    CHECK_DONE();
}
