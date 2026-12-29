/* API v26: the public SG-1000 Card Catcher, SC-3000 BASIC Level 3 and Music Editor, and SG-1000
   Terebi Oekaki board constants. This holds API 26 and behaviour revision 34 as floors and pins
   ABI 1 and state format 20. The Card Catcher is reachable only through its owned fixture's hash,
   so a constructed body cannot probe to it: its map ($0000-$7FFF from the card and $8000-$BFFF
   reading $FF) is proved against the built fixture in tests/cart/test_cardcatcher.c, and this case
   pins the constant and holds the version floors. BASIC Level 3 is decided by its 29-byte
   signature, the Music Editor by "PIANO"/"music", and the Terebi by "annakmn", so constructed
   bodies probe to each here. Every value here is the public surface, never src/. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

#define BODY_SIZE 65536u

int main(void)
{
    CHECK(COGMASTER_API_VERSION >= 26u);
    CHECK_EQ_U64(COGMASTER_ABI_VERSION, 1u);
    CHECK(COGMASTER_BEHAVIOUR_REVISION >= 34u);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    cogmaster_versions v = {0};
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK(v.api >= 26u);
    CHECK_EQ_U64(v.abi, 1u);
    CHECK(v.behaviour >= 34u);
    CHECK_EQ_U64(v.state, 20u);

    CHECK_EQ_U64(COGMASTER_BOARD_CARDCATCHER, 16u);
    CHECK_EQ_U64(COGMASTER_BOARD_BASIC_L3, 17u);
    CHECK_EQ_U64(COGMASTER_BOARD_MUSIC_EDITOR, 18u);
    CHECK_EQ_U64(COGMASTER_BOARD_TEREBI, 19u);

    /* No constructed body probes to the Card Catcher: a 64 KiB body of $FF has no fixture hash and
       is not identified as the Card Catcher. */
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

    /* A 32 KiB headerless body carrying the 29 signature bytes at $6A20 probes as BASIC Level 3 on
       the SC-3000 by default, so a host can select the board from the bytes alone. */
    uint8_t *basic = (uint8_t *)malloc(32768u);
    if (basic == NULL) {
        return 1;
    }
    memset(basic, 0xFF, 32768u);
    static const char signature[] = "SC-3000 BASIC Level 3 ver 1.0";
    memcpy(basic + 0x6A20u, signature, sizeof signature - 1u);
    cogmaster_cart_info level3;
    memset(&level3, 0, sizeof level3);
    level3.size = (uint32_t)sizeof level3;
    CHECK_EQ_U64(cogmaster_probe(basic, 32768u, &level3), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(level3.board, COGMASTER_BOARD_BASIC_L3);
    CHECK_EQ_U64(level3.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(level3.machine_guess, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(level3.video_mode, COGMASTER_VIDEO_SMS);
    free(basic);

    /* A 32 KiB headerless body carrying "PIANO" at $0841 probes as the Music Editor on the SC-3000
       by default; the other spelling, "music", matches the same signature. */
    uint8_t *music = (uint8_t *)malloc(32768u);
    if (music == NULL) {
        return 1;
    }
    memset(music, 0xFF, 32768u);
    memcpy(music + 0x0841u, "PIANO", 5u);
    cogmaster_cart_info editor;
    memset(&editor, 0, sizeof editor);
    editor.size = (uint32_t)sizeof editor;
    CHECK_EQ_U64(cogmaster_probe(music, 32768u, &editor), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(editor.board, COGMASTER_BOARD_MUSIC_EDITOR);
    CHECK_EQ_U64(editor.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(editor.machine_guess, COGMASTER_MACHINE_SC3000);
    memcpy(music + 0x0841u, "music", 5u);
    memset(&editor, 0, sizeof editor);
    editor.size = (uint32_t)sizeof editor;
    CHECK_EQ_U64(cogmaster_probe(music, 32768u, &editor), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(editor.board, COGMASTER_BOARD_MUSIC_EDITOR);
    free(music);

    /* An 8 KiB headerless body carrying "annakmn" at $13B3 probes as the Terebi Oekaki on the
       SG-1000 by default: the board is an SG-1000 board, so the signature names SG-1000 rather
       than the SC-3000 the two SC-3000 signatures do. */
    uint8_t *terebi = (uint8_t *)malloc(8192u);
    if (terebi == NULL) {
        return 1;
    }
    memset(terebi, 0xFF, 8192u);
    memcpy(terebi + 0x13B3u, "annakmn", 7u);
    cogmaster_cart_info tablet;
    memset(&tablet, 0, sizeof tablet);
    tablet.size = (uint32_t)sizeof tablet;
    CHECK_EQ_U64(cogmaster_probe(terebi, 8192u, &tablet), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(tablet.board, COGMASTER_BOARD_TEREBI);
    CHECK_EQ_U64(tablet.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(tablet.machine_guess, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(tablet.video_mode, COGMASTER_VIDEO_SMS);
    free(terebi);

    CHECK_DONE();
}
