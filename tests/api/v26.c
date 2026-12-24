/* API v26: the public SG-1000 Card Catcher board constant. This pins API 26, behaviour revision
   34, ABI 1 and state format 20. The board is reachable only through its owned fixture's hash, so
   a constructed body cannot probe to it: its map ($0000-$7FFF from the card and $8000-$BFFF
   reading $FF) is proved against the built fixture in tests/cart/test_cardcatcher.c, and this
   case pins the constant and the version pair. Every value here is the public surface, never
   src/. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

#define BODY_SIZE 65536u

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

    CHECK_EQ_U64(COGMASTER_BOARD_CARDCATCHER, 16u);

    /* No constructed body probes to the board: a 64 KiB body of $FF has no fixture hash and is
       not identified as the Card Catcher. */
    uint8_t *body = (uint8_t *)malloc(BODY_SIZE);
    if (body == NULL) {
        return 1;
    }
    memset(body, 0xFF, BODY_SIZE);
    cogmaster_cart_info cart;
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    (void)cogmaster_probe(body, BODY_SIZE, &cart);
    CHECK(cart.board != COGMASTER_BOARD_CARDCATCHER);
    free(body);

    CHECK_DONE();
}
