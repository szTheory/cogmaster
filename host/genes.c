/* Host Game Genie decoder. Faults prevented: a code string read without a
   bound (the caller's buffer may have no terminator within 16 bytes), a
   locale-dependent digit test, a refusal that still writes the caller's out
   struct, and a wrong gate order that names one refusal for another. Nothing
   here makes an instance, reads a clock, allocates or prints. */
#include <stddef.h>
#include <string.h>

#include "genes.h"

/* One hex digit, 0 to 15, else -1. Written out rather than calling a
   locale-sensitive character-class function. */
static int genes_nibble(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

/* The Game Genie substitution, in our own words from the described rule (the
   SMS Power Development/Game Genie facts page and US Patent 5,112,051, an
   interfacing device for a computer games system, claim 22). The first two
   digits are the data byte. The last four address digits are read with the
   fourth moved to the front and its four bits inverted. For a nine-digit code
   the last three digits carry the cloak and the compare. The seventh and
   eighth digits xor to 0x8 (compare on) or 0x0 (compare off); any other value
   is refused. The reference byte is the seventh digit and the ninth digit,
   ror8(N,2) ^ 0xBA. Six digits carry no compare. The model accepts addresses
   up to $DFFF; $E000-$FFFF (the RAM mirror and mapper registers) is refused as
   a model choice, though the format can encode it. */
uint32_t cogmaster__genes_decode(const char *text, struct cogmaster__cheat_code *out)
{
    uint8_t c[9];
    uint32_t n = 0;
    uint32_t i = 0;
    uint32_t address;
    uint32_t data;
    int bad_digit = 0;
    int too_many = 0;
    struct cogmaster__cheat_code code;

    /* Zero the whole object, padding included. The four members leave one
       trailing padding byte, so a whole-struct copy of an uninitialized local
       would carry stack residue into the caller's value and make two decodes
       of the same text differ byte for byte. */
    memset(&code, 0, sizeof code);

    if (text == NULL || out == NULL) {
        return COGMASTER__CHEAT_ERR_NO_CONTENT;
    }

    /* The text bound is established before any content gate: a buffer with no
       terminator within the bound is refused as BAD_LENGTH whatever it holds.
       A bad digit and a tenth digit are recorded and the scan continues, so
       the bound is known before either is named. */
    for (i = 0; i < COGMASTER_CHEAT_TEXT_MAX; i++) {
        char ch = text[i];
        int v;
        if (ch == '\0') {
            break;
        }
        if (ch == '-' || ch == ' ') {
            continue;
        }
        v = genes_nibble(ch);
        if (v < 0) {
            bad_digit = 1;
            continue;
        }
        if (n == 9u) {
            too_many = 1;
            continue;
        }
        c[n] = (uint8_t)v;
        n++;
    }
    /* A loop that reached the bound found no terminator, so the string may
       run on past everything we are willing to read. */
    if (i == COGMASTER_CHEAT_TEXT_MAX) {
        return COGMASTER__CHEAT_ERR_BAD_LENGTH;
    }
    if (bad_digit != 0) {
        return COGMASTER__CHEAT_ERR_BAD_DIGIT;
    }
    if (too_many != 0) {
        return COGMASTER__CHEAT_ERR_BAD_LENGTH;
    }

    if (n == 8u) {
        return COGMASTER__CHEAT_ERR_PRO_ACTION_REPLAY;
    }
    if (n != 6u && n != 9u) {
        return COGMASTER__CHEAT_ERR_BAD_LENGTH;
    }

    data = ((uint32_t)c[0] << 4) | (uint32_t)c[1];
    address = (((uint32_t)c[5] ^ 0x0Fu) << 12) | ((uint32_t)c[2] << 8) | ((uint32_t)c[3] << 4) |
              (uint32_t)c[4];
    code.address = (uint16_t)address;
    code.data = (uint8_t)data;
    code.compare = 0u;
    code.has_compare = 0u;

    if (n == 9u) {
        uint32_t cloak = (uint32_t)(c[6] ^ c[7]);
        if (cloak == 0x08u) {
            uint32_t nn = ((uint32_t)c[6] << 4) | (uint32_t)c[8];
            uint32_t rotated = ((nn >> 2) | (nn << 6)) & 0xFFu;
            code.compare = (uint8_t)(rotated ^ 0xBAu);
            code.has_compare = 1u;
        } else if (cloak != 0x00u) {
            return COGMASTER__CHEAT_ERR_BAD_CLOAK;
        }
    }

    if (address > COGMASTER_CHEAT_ADDR_MAX) {
        return COGMASTER__CHEAT_ERR_ADDRESS;
    }

    *out = code;
    return COGMASTER__CHEAT_OK;
}

const char *cogmaster__genes_token(uint32_t reason)
{
    switch (reason) {
    case COGMASTER__CHEAT_OK:
        return "ok";
    case COGMASTER__CHEAT_ERR_BAD_LENGTH:
        return "bad_length";
    case COGMASTER__CHEAT_ERR_BAD_DIGIT:
        return "bad_digit";
    case COGMASTER__CHEAT_ERR_BAD_CLOAK:
        return "bad_cloak";
    case COGMASTER__CHEAT_ERR_ADDRESS:
        return "address";
    case COGMASTER__CHEAT_ERR_PRO_ACTION_REPLAY:
        return "pro_action_replay";
    case COGMASTER__CHEAT_ERR_TABLE_FULL:
        return "table_full";
    case COGMASTER__CHEAT_ERR_PROFILE_REFUSED:
        return "profile_refused";
    case COGMASTER__CHEAT_ERR_NO_CONTENT:
        return "no_content";
    default:
        return NULL;
    }
}
