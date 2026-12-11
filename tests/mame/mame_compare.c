/* Dot-by-dot comparison of two raw 8-bit RGB pictures for the report-only MAME
   sg1000 lane. Both files hold one three-byte RGB triple per dot, no header.

   Each triple is mapped to one of the sixteen TMS9918A palette entries before
   the pictures are compared, so a channel-order or quantisation difference in
   how an emulator writes its PNG is not mistaken for a picture difference:
     - MAME's snapshot writes the palette's 8-bit triple;
     - cogmaster-run's --png writes each four-bit RGB444 channel times 0x11.
   A dot that matches neither form of any entry is named as a difference.

   The palette facts are copied from tests/fixtures/legacy.c, which records them
   from MAME's BSD-3 src/devices/video/tms9928a.cpp at pin 1d7a454ed79e. This
   tool includes no core header. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct tms_rgb {
    uint8_t r, g, b;
};

static const struct tms_rgb tms_triples[16] = {
    {0, 0, 0},     {0, 0, 0},       {33, 200, 66},   {94, 220, 120},
    {84, 85, 237}, {125, 118, 252}, {212, 82, 77},   {66, 235, 245},
    {252, 85, 84}, {255, 121, 120}, {212, 193, 84},  {230, 206, 128},
    {33, 176, 59}, {201, 91, 186},  {204, 204, 204}, {255, 255, 255},
};

/* The entry a triple names, or -1 when it names none. An entry matches its own
   8-bit triple and the RGB444 expansion cogmaster-run writes (each channel of
   the high nibble times 0x11). Entries 0 and 1 are both black, so black maps to
   0 either way; nothing else collides. */
static int palette_index(uint8_t r, uint8_t g, uint8_t b)
{
    for (unsigned i = 0u; i < 16u; i++) {
        const struct tms_rgb *c = &tms_triples[i];
        uint8_t er = (uint8_t)(((c->r >> 4) & 15u) * 0x11u);
        uint8_t eg = (uint8_t)(((c->g >> 4) & 15u) * 0x11u);
        uint8_t eb = (uint8_t)(((c->b >> 4) & 15u) * 0x11u);
        if ((r == c->r && g == c->g && b == c->b) || (r == er && g == eg && b == eb))
            return (int)i;
    }
    return -1;
}

/* Compares two pictures of `pixels` dots and `width` dots a row. Prints the
   first differing dot and returns 0 on a match, 1 on a difference, 2 on an
   argument error. */
static int compare_rgb(const uint8_t *a, const uint8_t *b, size_t pixels, size_t width,
                       size_t *diff_dot)
{
    if (width == 0u || pixels == 0u || pixels % width != 0u) {
        fputs("mame_compare: bad picture size\n", stderr);
        return 2;
    }
    for (size_t i = 0u; i < pixels; i++) {
        const uint8_t *pa = a + 3u * i, *pb = b + 3u * i;
        int ia = palette_index(pa[0], pa[1], pa[2]);
        int ib = palette_index(pb[0], pb[1], pb[2]);
        if (ia < 0 || ib < 0) {
            *diff_dot = i;
            printf("first difference at %lu,%lu: %s is not a TMS palette triple\n",
                   (unsigned long)(i % width), (unsigned long)(i / width),
                   ia < 0 ? "the first picture" : "the second picture");
            return 1;
        }
        if (ia != ib) {
            *diff_dot = i;
            printf("first difference at %lu,%lu: palette entry %d, expected %d\n",
                   (unsigned long)(i % width), (unsigned long)(i / width), ib, ia);
            return 1;
        }
    }
    printf("%lux%lu, every dot equal\n", (unsigned long)width, (unsigned long)(pixels / width));
    return 0;
}

/* Reads a raw RGB file into a fresh buffer. Bounded to one 8 MiB picture. */
static uint8_t *read_rgb(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "mame_compare: cannot read %s\n", path);
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    long end = ftell(file);
    if (end <= 0 || end > 8 * 1024 * 1024 || (size_t)end % 3u != 0u ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        fprintf(stderr, "mame_compare: %s is not a raw RGB picture\n", path);
        return NULL;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)end);
    if (buf == NULL || fread(buf, 1u, (size_t)end, file) != (size_t)end) {
        free(buf);
        fclose(file);
        fprintf(stderr, "mame_compare: cannot read %s\n", path);
        return NULL;
    }
    fclose(file);
    *size = (size_t)end;
    return buf;
}

/* Two small in-memory pictures prove a match, a one-dot mismatch and a flip
   control, and that the runner's RGB444 expansion maps to the same entry. */
static int self_test(void)
{
    static uint8_t pic[8][3];
    static uint8_t same[8][3];
    static uint8_t expanded[8][3];
    static uint8_t flip[8][3];
    for (unsigned i = 0u; i < 8u; i++) {
        const struct tms_rgb *c = &tms_triples[2u + i];
        pic[i][0] = c->r;
        pic[i][1] = c->g;
        pic[i][2] = c->b;
        same[i][0] = c->r;
        same[i][1] = c->g;
        same[i][2] = c->b;
        flip[i][0] = c->r;
        flip[i][1] = c->g;
        flip[i][2] = c->b;
        expanded[i][0] = (uint8_t)(((c->r >> 4) & 15u) * 0x11u);
        expanded[i][1] = (uint8_t)(((c->g >> 4) & 15u) * 0x11u);
        expanded[i][2] = (uint8_t)(((c->b >> 4) & 15u) * 0x11u);
    }
    int failures = 0;
    size_t dot = (size_t)-1;
    if (compare_rgb(&pic[0][0], &same[0][0], 8u, 4u, &dot) != 0)
        failures++;
    if (compare_rgb(&pic[0][0], &expanded[0][0], 8u, 4u, &dot) != 0)
        failures++;
    same[3][0] = tms_triples[15].r;
    same[3][1] = tms_triples[15].g;
    same[3][2] = tms_triples[15].b;
    /* The mismatch names dot 3 (row 0, column 3 of a four-dot row). */
    if (compare_rgb(&pic[0][0], &same[0][0], 8u, 4u, &dot) != 1 || dot != 3u)
        failures++;
    /* The flip control: only dot 5 is no palette colour at all. */
    flip[5][0] = 1;
    flip[5][1] = 2;
    flip[5][2] = 3;
    if (compare_rgb(&pic[0][0], &flip[0][0], 8u, 4u, &dot) != 1 || dot != 5u)
        failures++;
    if (failures != 0) {
        fprintf(stderr, "mame_compare self-test: %d failures\n", failures);
        return 1;
    }
    puts("mame_compare self-test: match, expansion, mismatch and flip controls pass");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--self-test") == 0)
        return self_test();
    if (argc != 3) {
        fputs("usage: mame_compare FIRST.rgb SECOND.rgb | mame_compare --self-test\n", stderr);
        return 2;
    }
    size_t a_size = 0u, b_size = 0u;
    uint8_t *a = read_rgb(argv[1], &a_size);
    uint8_t *b = read_rgb(argv[2], &b_size);
    int rc = 2;
    if (a != NULL && b != NULL) {
        if (a_size != b_size) {
            printf("size differs: %lu and %lu dots\n", (unsigned long)(a_size / 3u),
                   (unsigned long)(b_size / 3u));
            rc = 1;
        } else {
            size_t pixels = a_size / 3u;
            size_t width = pixels % 256u == 0u ? 256u : pixels;
            size_t dot = (size_t)-1;
            rc = compare_rgb(a, b, pixels, width, &dot);
        }
    }
    free(a);
    free(b);
    return rc;
}
