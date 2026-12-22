#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv)
{
    uint8_t b[262144];
    if (argc != 3 && !(argc == 4 && strcmp(argv[3], "gg") == 0))
        return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f)
        return 2;
    size_t n = fread(b, 1, sizeof b, f);
    int bad = fclose(f) != 0;
    if (bad || n == sizeof b || memcmp(b, "2VSB\2\0\0\0", 8))
        return 1;
    /* Each frame record carries its own entry count: the frontend writes one
       8-byte entry per input device it tracks, and that count grows when the
       core polls the keyboard (14 becomes 76). Read it from the file instead of
       pinning a layout the core is free to extend; a count is accepted only when
       all 13 frames agree with it, so a corrupt file still finds none. */
    size_t count = 0u, stride = 0u, start = 0u;
    for (size_t candidate = 1u; candidate <= 200u && count == 0u; candidate++) {
        size_t s = 8u + candidate * 8u;
        if (n < 13u * s)
            continue;
        size_t at = n - (13u * s - 4u), frame = 0u;
        for (; frame < 13u; frame++) {
            size_t off = at + frame * s;
            if (b[off] || b[off + 1u] != (uint8_t)candidate || b[off + 2u] ||
                b[off + 3u + candidate * 8u] != 102u)
                break;
        }
        if (frame == 13u) {
            count = candidate;
            stride = s;
            start = at;
        }
    }
    if (count == 0u)
        return 1;
    for (size_t frame = 0; frame < 13; frame++) {
        size_t off = start + frame * stride;
        if (b[off] || b[off + 1] != count || b[off + 2] || b[off + 3u + count * 8u] != 102)
            return 1;
        for (size_t i = off + 3; i < off + 3u + count * 8u; i += 8) {
            if (b[i + 6] || b[i + 7])
                return 1;
            if (!b[i] && b[i + 1] == 1 && !b[i + 2] && b[i + 4] == (argc == 4 ? 3u : 0u) &&
                !b[i + 5]) {
                b[i + 6] = (uint8_t)(frame == 4 || frame == 5 || frame == 7);
            }
        }
    }
    f = fopen(argv[2], "wb");
    if (!f)
        return 2;
    bad = fwrite(b, 1, n, f) != n;
    return fclose(f) != 0 || bad;
}
