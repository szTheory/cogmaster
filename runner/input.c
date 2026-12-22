/* Fixed-size parsing; no allocation, locale or unbounded string conversion. */
#include <string.h>
#include "input.h"

static int input_hex(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* Parses the ten bytes " x1=+DDDDD" at line + at: a space, the two-letter name, '=', a sign that
   is always given, and five decimal digits. The value must lie in -32767..32767. Returns 0 for any
   other bytes. */
static int input_axis(const char *line, size_t at, const char *name, int32_t *out)
{
    const char *p = line + at;
    if (p[0] != ' ' || p[1] != name[0] || p[2] != name[1] || p[3] != '=' ||
        (p[4] != '+' && p[4] != '-')) {
        return 0;
    }
    int32_t v = 0;
    for (size_t i = 5u; i < 10u; i++) {
        if (p[i] < '0' || p[i] > '9') {
            return 0;
        }
        v = v * 10 + (p[i] - '0');
    }
    if (v > 32767) {
        return 0;
    }
    *out = p[4] == '-' ? -v : v;
    return 1;
}

/* Parses " keys=" and exactly 21 hex digits at p: 84 bits, row-major and most significant first,
   so digit 0 is bits 83-80 and digit 20 is bits 3-0. Word 2 holds bits 64-83, so its top twelve
   bits stay 0 and the reserved tail is never set. Returns 0 for any other bytes. */
static int input_keys(const char *p, uint32_t keys[3])
{
    if (memcmp(p, " keys=", 6u) != 0) {
        return 0;
    }
    p += 6;
    uint32_t word[3] = {0u, 0u, 0u};
    for (size_t i = 0u; i < 21u; i++) {
        int v = input_hex(p[i]);
        if (v < 0) {
            return 0;
        }
        /* The first five digits fill word 2 (20 bits), the next eight word 1, the last eight word
         * 0. */
        size_t w = i < 5u ? 2u : (i < 13u ? 1u : 0u);
        word[w] = word[w] << 4 | (uint32_t)v;
    }
    keys[0] = word[0];
    keys[1] = word[1];
    keys[2] = word[2];
    return 1;
}

int cogmaster__input_read(FILE *f, cogmaster_input *out)
{
    char line[128];
    size_t n = 0u;
    int ch;
    while ((ch = fgetc(f)) != EOF) {
        if (ch == 0 || n + 1u >= sizeof line) {
            return 2;
        }
        line[n++] = (char)ch;
        if (ch == '\n') {
            break;
        }
    }
    if (ferror(f)) {
        return 1;
    }
    line[n] = '\0';
    if (n != 0u && line[n - 1u] == '\n') {
        n--;
        if (n != 0u && line[n - 1u] == '\r') {
            n--;
        }
    } else if (!feof(f)) {
        return 2;
    }
    int has_axes = n == 75u || n == 102u;
    int has_keys = n == 62u || n == 102u;
    if ((n != 35u && n != 62u && n != 75u && n != 102u) || memcmp(line, "p1=", 3u) != 0 ||
        memcmp(line + 5u, " p2=", 4u) != 0 || memcmp(line + 11u, " pause=", 7u) != 0 ||
        memcmp(line + 19u, " reset=", 7u) != 0 || memcmp(line + 27u, " start=", 7u) != 0) {
        return 2;
    }
    int a = input_hex(line[3]), b = input_hex(line[4]);
    int c = input_hex(line[9]), d = input_hex(line[10]);
    if (a < 0 || b < 0 || c < 0 || d < 0 || a > 3 || c > 3 ||
        (line[18] != '0' && line[18] != '1') || (line[26] != '0' && line[26] != '1') ||
        (line[34] != '0' && line[34] != '1')) {
        return 2;
    }
    cogmaster_input in = {0};
    in.size = sizeof in;
    if (has_axes &&
        (!input_axis(line, 35u, "x1", &in.x1) || !input_axis(line, 45u, "y1", &in.y1) ||
         !input_axis(line, 55u, "x2", &in.x2) || !input_axis(line, 65u, "y2", &in.y2))) {
        return 2;
    }
    if (has_keys && !input_keys(line + (has_axes ? 75u : 35u), in.keys)) {
        return 2;
    }
    in.p1 = (uint32_t)(a * 16 + b);
    in.p2 = (uint32_t)(c * 16 + d);
    in.pause = (uint32_t)(line[18] - '0');
    in.reset = (uint32_t)(line[26] - '0');
    in.start = (uint32_t)(line[34] - '0');
    *out = in;
    return 0;
}

/* Only a Sports Pad moves on both axes and a Paddle on x alone (its y is accepted and ignored by
   the core); a pad or an empty port takes no motion. A Light Phaser takes a field aim: 0 0 for no
   aim, otherwise x 1 to 256 and y 1 to 240. The core would park a pair with one zero; the runner
   refuses it so a typo is loud. */
static int input_motion_ok(uint32_t device, int32_t x, int32_t y)
{
    if (device == COGMASTER_DEVICE_LIGHT_PHASER) {
        return (x == 0 && y == 0) || (x >= 1 && x <= 256 && y >= 1 && y <= 240);
    }
    return device == COGMASTER_DEVICE_SPORTS_PAD || device == COGMASTER_DEVICE_PADDLE ||
           (x == 0 && y == 0);
}

int cogmaster__input_validate(FILE *f, uint32_t frames, uint32_t port1, uint32_t port2,
                              int *bad_port)
{
    cogmaster_input in;
    *bad_port = 0;
    for (uint64_t i = 0u; i < frames; i++) {
        int rc = cogmaster__input_read(f, &in);
        if (rc != 0) {
            return rc;
        }
        if (!input_motion_ok(port1, in.x1, in.y1)) {
            *bad_port = 1;
            return 2;
        }
        if (!input_motion_ok(port2, in.x2, in.y2)) {
            *bad_port = 2;
            return 2;
        }
    }
    int c = fgetc(f);
    if (ferror(f)) {
        return 1;
    }
    if (c != EOF) {
        return 2;
    }
    return fseek(f, 0, SEEK_SET) == 0 ? 0 : 1;
}
