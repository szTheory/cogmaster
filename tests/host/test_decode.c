/* The cheat decoder. Each case is named on the command line. The oracle is five
   worked Game Genie codes and one six-digit code, one worked Pro Action Replay
   code, every refusal vector with its own reason, and the two address bounds. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "decode.h"
#include "../check.h"

#define SENTINEL 0xAAu

static void fill_sentinel(struct cogmaster__cheat_code *code)
{
    memset(code, (int)SENTINEL, sizeof *code);
}

static void check_sentinel(const struct cogmaster__cheat_code *code)
{
    struct cogmaster__cheat_code sentinel;
    fill_sentinel(&sentinel);
    CHECK(memcmp(code, &sentinel, sizeof *code) == 0);
}

/* One successful decode: reason 0, the exact address, data, compare and
   has_compare, and the whole struct byte-identical to a zero-padded expected
   value, padding included. The caller's struct is pre-filled with the sentinel,
   so a decode that copied stack residue into the padding byte fails here even
   when the four members are right. */
static void check_vector(const char *text, uint16_t address, uint8_t data, uint8_t compare,
                         uint8_t has_compare)
{
    struct cogmaster__cheat_code code;
    struct cogmaster__cheat_code expected;
    fill_sentinel(&code);
    memset(&expected, 0, sizeof expected);
    expected.address = address;
    expected.data = data;
    expected.compare = compare;
    expected.has_compare = has_compare;
    CHECK_EQ_U64(cogmaster__cheat_decode(text, &code), COGMASTER__CHEAT_OK);
    CHECK_EQ_HEX(code.address, address);
    CHECK_EQ_HEX(code.data, data);
    CHECK_EQ_HEX(code.compare, compare);
    CHECK_EQ_U64(code.has_compare, has_compare);
    CHECK_EQ_U64(code.kind, COGMASTER__CHEAT_KIND_GAME_GENIE);
    CHECK(memcmp(&code, &expected, sizeof code) == 0);
}

/* One successful Pro Action Replay decode: reason 0, the exact address and data,
   no compare, kind 1, and the whole struct byte-identical to a zero-padded
   expected value. */
static void check_par_vector(const char *text, uint16_t address, uint8_t data)
{
    struct cogmaster__cheat_code code;
    struct cogmaster__cheat_code expected;
    fill_sentinel(&code);
    memset(&expected, 0, sizeof expected);
    expected.address = address;
    expected.data = data;
    expected.kind = COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY;
    CHECK_EQ_U64(cogmaster__cheat_decode(text, &code), COGMASTER__CHEAT_OK);
    CHECK_EQ_HEX(code.address, address);
    CHECK_EQ_HEX(code.data, data);
    CHECK_EQ_HEX(code.compare, 0u);
    CHECK_EQ_U64(code.has_compare, 0u);
    CHECK_EQ_U64(code.kind, COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY);
    CHECK(memcmp(&code, &expected, sizeof code) == 0);
}

/* One refusal: the exact reason, and the out struct byte-identical to the
   sentinel written before the call. */
static void check_refusal(const char *text, uint32_t reason)
{
    struct cogmaster__cheat_code code;
    fill_sentinel(&code);
    CHECK_EQ_U64(cogmaster__cheat_decode(text, &code), reason);
    check_sentinel(&code);
}

/* The five nine-digit worked codes and the six-digit form, the padded
   fifteen-character spelling of the first code, and a lowercase spelling. The
   padded form is the accepting side of the sixteen-character text bound: a
   decoder that stopped one character early would refuse it. */
static void vectors(void)
{
    check_vector("008-A6E-E6E", 0x18A6u, 0x00u, 0x01u, 1u);
    check_vector("008-a6e-e6e", 0x18A6u, 0x00u, 0x01u, 1u);
    check_vector("05F-AF2-888", 0xDFAFu, 0x05u, 0x00u, 0u);
    check_vector("00E-EA2-888", 0xDEEAu, 0x00u, 0x00u, 0u);
    check_vector("008-1DC-91D", 0x381Du, 0x00u, 0xDDu, 1u);
    check_vector("00D-FBF-C42", 0x0DFBu, 0x00u, 0x0Au, 1u);
    check_vector("008-A6E", 0x18A6u, 0x00u, 0x00u, 0u);
    check_vector("008   A6E   E6E", 0x18A6u, 0x00u, 0x01u, 1u);

    /* An eight-digit Pro Action Replay code decodes to kind 1: here $C826 with
       data $06, inside work RAM. */
    check_par_vector("00C82606", 0xC826u, 0x06u);
}

/* Every refusal vector with its own reason, then the closed token table. Two
   sixteen-byte buffers have no terminator: one is nine digits and seven
   cosmetic characters, the other opens with a bad digit. Both are refused as
   BAD_LENGTH, because the text bound is established before the digit and
   count gates. */
static void refusals(void)
{
    char big[4096];
    char unterminated[COGMASTER_CHEAT_TEXT_MAX];
    struct cogmaster__cheat_code code;
    static const char *const tokens[] = {"ok",         "bad_length",      "bad_digit",
                                         "bad_cloak",  "address",         "pro_action_replay",
                                         "table_full", "profile_refused", "no_content",
                                         "bad_prefix"};
    uint32_t i;
    uint32_t j;

    /* A $81DC address is outside work RAM, so an eight-digit Pro Action Replay
       code there is refused with the address reason, not the format tag. */
    check_refusal("008-1DC-91", COGMASTER__CHEAT_ERR_ADDRESS);
    /* Eight digits whose leading two are not zero carry neither format. */
    check_refusal("018-1DC-91", COGMASTER__CHEAT_ERR_BAD_PREFIX);

    check_refusal("008-A6E-E6G", COGMASTER__CHEAT_ERR_BAD_DIGIT);
    /* Eight digits also carries the PAR shape, but the digit gate runs first. */
    check_refusal("008-1DC-9G", COGMASTER__CHEAT_ERR_BAD_DIGIT);
    check_refusal("008-1DC-9?D", COGMASTER__CHEAT_ERR_BAD_DIGIT);

    check_refusal("00F-FF0-888", COGMASTER__CHEAT_ERR_ADDRESS);
    check_refusal("000-001-888", COGMASTER__CHEAT_ERR_ADDRESS);

    check_refusal("008-A6E-01F", COGMASTER__CHEAT_ERR_BAD_CLOAK);

    check_refusal("008-A6", COGMASTER__CHEAT_ERR_BAD_LENGTH);
    check_refusal("008-A6E-E6EA", COGMASTER__CHEAT_ERR_BAD_LENGTH);
    check_refusal("", COGMASTER__CHEAT_ERR_BAD_LENGTH);

    memset(big, '0', sizeof big);
    check_refusal(big, COGMASTER__CHEAT_ERR_BAD_LENGTH);

    memcpy(unterminated, "008-A6E-E6E", 11);
    memset(unterminated + 11, ' ', 5);
    check_refusal(unterminated, COGMASTER__CHEAT_ERR_BAD_LENGTH);

    /* The bound outranks a bad digit: no terminator within the read window is
       BAD_LENGTH even when the first character is not hex. */
    memset(unterminated, '0', sizeof unterminated);
    unterminated[0] = 'G';
    check_refusal(unterminated, COGMASTER__CHEAT_ERR_BAD_LENGTH);

    fill_sentinel(&code);
    CHECK_EQ_U64(cogmaster__cheat_decode(NULL, &code), COGMASTER__CHEAT_ERR_NO_CONTENT);
    check_sentinel(&code);
    CHECK_EQ_U64(cogmaster__cheat_decode("008-A6E-E6E", NULL), COGMASTER__CHEAT_ERR_NO_CONTENT);

    /* The ten tokens are non-NULL, distinct and spelled as promised; a value
       outside the closed set names nothing. */
    for (i = 0; i < 10u; i++) {
        const char *token = cogmaster__cheat_token(i);
        CHECK(token != NULL);
        CHECK(token != NULL && strcmp(token, tokens[i]) == 0);
        for (j = 0; j < i; j++) {
            const char *other = cogmaster__cheat_token(j);
            CHECK(token != NULL && other != NULL && strcmp(token, other) != 0);
        }
    }
    CHECK(cogmaster__cheat_token(10u) == NULL);
    CHECK(cogmaster__cheat_token(UINT32_MAX) == NULL);
}

/* The decoder bound is inclusive at 0xDFFF and one past it is refused. Two
   codes decode above the apply-site bound: they are decoder tests, and the add
   path in the next phase is what refuses them. */
static void bounds(void)
{
    struct cogmaster__cheat_code code;

    fill_sentinel(&code);
    CHECK_EQ_U64(cogmaster__cheat_decode("00F-FF2-888", &code), COGMASTER__CHEAT_OK);
    CHECK_EQ_HEX(code.address, COGMASTER_CHEAT_ADDR_MAX);

    check_refusal("000-001-888", COGMASTER__CHEAT_ERR_ADDRESS);

    fill_sentinel(&code);
    CHECK_EQ_U64(cogmaster__cheat_decode("05F-AF2-888", &code), COGMASTER__CHEAT_OK);
    CHECK_EQ_HEX(code.address, 0xDFAFu);
    CHECK(code.address >= COGMASTER_CHEAT_APPLY_MAX);

    fill_sentinel(&code);
    CHECK_EQ_U64(cogmaster__cheat_decode("00E-EA2-888", &code), COGMASTER__CHEAT_OK);
    CHECK_EQ_HEX(code.address, 0xDEEAu);
    CHECK(code.address >= COGMASTER_CHEAT_APPLY_MAX);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-decode <vectors|refusals|bounds>\n");
        return 2;
    }
    if (strcmp(argv[1], "vectors") == 0) {
        vectors();
    } else if (strcmp(argv[1], "refusals") == 0) {
        refusals();
    } else if (strcmp(argv[1], "bounds") == 0) {
        bounds();
    } else {
        fprintf(stderr, "usage: cogmaster-test-decode <vectors|refusals|bounds>\n");
        return 2;
    }
    CHECK_DONE();
}
