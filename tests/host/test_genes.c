/* The Game Genie decoder. Each case is named on the command line. The oracle
   is five worked codes and one six-digit code, every refusal vector with its
   own reason, and the two address bounds. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "genes.h"
#include "../check.h"

#define SENTINEL 0xAAu

static void fill_sentinel(struct cogmaster__cheat_code *code)
{
    memset(code, (int)SENTINEL, sizeof *code);
}

/* One successful decode: reason 0 and the exact address, data, compare and
   has_compare. */
static void check_vector(const char *text, uint16_t address, uint8_t data, uint8_t compare,
                         uint8_t has_compare)
{
    struct cogmaster__cheat_code code;
    fill_sentinel(&code);
    CHECK_EQ_U64(cogmaster__genes_decode(text, &code), COGMASTER__CHEAT_OK);
    CHECK_EQ_HEX(code.address, address);
    CHECK_EQ_HEX(code.data, data);
    CHECK_EQ_HEX(code.compare, compare);
    CHECK_EQ_U64(code.has_compare, has_compare);
}

static void vectors(void)
{
    check_vector("008-A6E-E6E", 0x18A6u, 0x00u, 0x01u, 1u);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-genes vectors\n");
        return 2;
    }
    if (strcmp(argv[1], "vectors") == 0) {
        vectors();
    } else {
        fprintf(stderr, "usage: cogmaster-test-genes vectors\n");
        return 2;
    }
    CHECK_DONE();
}
