/* Dot-by-dot comparison of two raw 8-bit RGB pictures for the report-only MAME
   comparison lane (SG-1000 and Game Gear). Both files hold one three-byte RGB
   triple per dot, no header. The row width comes from --width N when given,
   else from the known geometries (256x192 and 160x144), else from the old
   256-or-pixels inference; 160x144 is 23,040 dots, also a multiple of 256, so
   the geometry must be checked first.

   The palette mode decides how a triple is read. The default tms mode maps
   each triple to one of the sixteen TMS9918A palette entries, so a channel-order
   or quantisation difference in how an emulator writes its PNG is not mistaken
   for a picture difference:
     - MAME's snapshot writes the palette's 8-bit triple;
     - cogmaster-run's --png writes each four-bit RGB444 channel times 0x11.
   A dot that matches neither form of any entry is named as a difference. The
   Game Gear's own palette is not the TMS9918A's, so --palette rgb444 compares
   the 12-bit values directly: both writers expand each four-bit channel by
   0x11, so that comparison is exact. A dot whose channels are not a nibble
   times 0x11 is named as a difference.

   The Master System's colour is six bits, two per channel, and neither of the
   modes above reads it: --palette sms maps a triple to the six-bit index
   instead. cogmaster writes each two-bit channel c as the four-bit value 5c,
   which the PNG expands by 0x11 to 0, 85, 170 or 255. MAME's 315-5124 writes
   its measured ramp instead: 0, 78, 160 or 238 on red and green, and 0, 98,
   160 or 238 on blue (MAME's BSD-3 src/devices/video/315_5124.cpp at pin
   1d7a454ed79e, level[] and blue_level[]). The mode decodes both encodings to
   the same index, so the comparison is symmetric, and names a channel that is
   neither as not an SMS colour.

   The TMS palette facts are copied from tests/fixtures/legacy.c, which records
   them from MAME's BSD-3 src/devices/video/tms9928a.cpp at pin 1d7a454ed79e.
   This tool includes no core header. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum palette_mode { PALETTE_TMS, PALETTE_RGB444, PALETTE_SMS };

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

/* A triple the runner's RGB444 expansion can produce: each channel is a nibble
   times 0x11. The Game Gear's own palette is such a triple; the TMS9918A's fixed
   sixteen are not all of them. Returns 0 and fills `value` when the triple is
   exact, -1 otherwise. */
static int rgb444_value(uint8_t r, uint8_t g, uint8_t b, uint16_t *value)
{
    if (r % 0x11u != 0u || g % 0x11u != 0u || b % 0x11u != 0u)
        return -1;
    *value = (uint16_t)((r / 0x11u) | ((g / 0x11u) << 4) | ((b / 0x11u) << 8));
    return 0;
}

/* One two-bit SMS channel from its 8-bit level, or -1 when the level is
   neither writer's. The core's levels are 0, 85, 170 and 255; MAME's measured
   ramp is 0, 78, 160 and 238 on red and green, and 0, 98, 160 and 238 on blue.
   The shared levels 0, 160 and 238 (and the core's own on blue) decode the
   same either way, so one rule reads both pictures. */
static int sms_level(uint8_t c, int blue)
{
    switch (c) {
    case 0:
        return 0;
    case 85:
        return 1;
    case 170:
        return 2;
    case 255:
        return 3;
    case 78:
        return blue ? -1 : 1;
    case 98:
        return blue ? 1 : -1;
    case 160:
        return 2;
    case 238:
        return 3;
    default:
        return -1;
    }
}

/* The packed six-bit SMS index of a triple (red shifted four, green two, blue
   zero), or -1 when a channel is not an SMS level. */
static int sms_index(uint8_t r, uint8_t g, uint8_t b)
{
    int ir = sms_level(r, 0);
    int ig = sms_level(g, 0);
    int ib = sms_level(b, 1);
    if (ir < 0 || ig < 0 || ib < 0)
        return -1;
    return (ir << 4) | (ig << 2) | ib;
}

/* What one comparison found: the row width it used, the row count, and the
   first differing dot (SIZE_MAX when every dot matched). The self-test reads
   the width here, so a picture misread as another geometry fails on its
   assertion rather than only in the printed line. */
struct compare_result {
    size_t width;
    size_t height;
    size_t diff_dot;
};

/* Resolves the row width for a picture of `pixels` dots. An explicit width
   wins when it divides the picture. Otherwise the known geometries decide
   before the width main has always inferred, because 160x144 is 23,040 dots
   and 23,040 is also a multiple of 256. */
static int picture_width(size_t pixels, long explicit_width, size_t *width)
{
    if (explicit_width >= 0) {
        if (explicit_width == 0 || pixels % (size_t)explicit_width != 0u) {
            fprintf(stderr, "mame_compare: width %ld does not divide %lu dots\n", explicit_width,
                    (unsigned long)pixels);
            return 2;
        }
        *width = (size_t)explicit_width;
        return 0;
    }
    if (pixels == 256u * 192u)
        *width = 256u;
    else if (pixels == 160u * 144u)
        *width = 160u;
    else
        *width = pixels % 256u == 0u ? 256u : pixels;
    return 0;
}

/* Compares two pictures of `pixels` dots and `width` dots a row in `mode`.
   Prints the first differing dot and returns 0 on a match, 1 on a difference,
   2 on an argument error. */
static int compare_rgb(const uint8_t *a, const uint8_t *b, size_t pixels, size_t width,
                       enum palette_mode mode, struct compare_result *result)
{
    result->width = width;
    result->height = 0u;
    result->diff_dot = (size_t)-1;
    if (width == 0u || pixels == 0u || pixels % width != 0u) {
        fputs("mame_compare: bad picture size\n", stderr);
        return 2;
    }
    result->height = pixels / width;
    for (size_t i = 0u; i < pixels; i++) {
        const uint8_t *pa = a + 3u * i, *pb = b + 3u * i;
        if (mode == PALETTE_RGB444) {
            uint16_t va = 0u, vb = 0u;
            int oka = rgb444_value(pa[0], pa[1], pa[2], &va);
            int okb = rgb444_value(pb[0], pb[1], pb[2], &vb);
            if (oka != 0 || okb != 0) {
                result->diff_dot = i;
                printf("first difference at %lu,%lu: %s is not an RGB444 colour\n",
                       (unsigned long)(i % width), (unsigned long)(i / width),
                       oka != 0 ? "the first picture" : "the second picture");
                return 1;
            }
            if (va != vb) {
                result->diff_dot = i;
                printf("first difference at %lu,%lu: RGB444 0x%03x, expected 0x%03x\n",
                       (unsigned long)(i % width), (unsigned long)(i / width), (unsigned)vb,
                       (unsigned)va);
                return 1;
            }
            continue;
        }
        if (mode == PALETTE_SMS) {
            int ia = sms_index(pa[0], pa[1], pa[2]);
            int ib = sms_index(pb[0], pb[1], pb[2]);
            if (ia < 0 || ib < 0) {
                result->diff_dot = i;
                printf("first difference at %lu,%lu: %s is not an SMS colour\n",
                       (unsigned long)(i % width), (unsigned long)(i / width),
                       ia < 0 ? "the first picture" : "the second picture");
                return 1;
            }
            if (ia != ib) {
                result->diff_dot = i;
                printf("first difference at %lu,%lu: SMS index %d, expected %d\n",
                       (unsigned long)(i % width), (unsigned long)(i / width), ib, ia);
                return 1;
            }
            continue;
        }
        int ia = palette_index(pa[0], pa[1], pa[2]);
        int ib = palette_index(pb[0], pb[1], pb[2]);
        if (ia < 0 || ib < 0) {
            result->diff_dot = i;
            printf("first difference at %lu,%lu: %s is not a TMS palette triple\n",
                   (unsigned long)(i % width), (unsigned long)(i / width),
                   ia < 0 ? "the first picture" : "the second picture");
            return 1;
        }
        if (ia != ib) {
            result->diff_dot = i;
            printf("first difference at %lu,%lu: palette entry %d, expected %d\n",
                   (unsigned long)(i % width), (unsigned long)(i / width), ib, ia);
            return 1;
        }
    }
    printf("%lux%lu, every dot equal\n", (unsigned long)result->width,
           (unsigned long)result->height);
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

/* The core's six-bit SMS encoding: each two-bit channel times five, which the
   PNG expands by 0x11 to 0, 85, 170 or 255. */
static void sms_core_rgb(unsigned index, uint8_t *rgb)
{
    rgb[0] = (uint8_t)(((index >> 4) & 3u) * 85u);
    rgb[1] = (uint8_t)(((index >> 2) & 3u) * 85u);
    rgb[2] = (uint8_t)((index & 3u) * 85u);
}

/* MAME's measured 315-5124 ramp: 0, 78, 160, 238 on red and green; 0, 98,
   160, 238 on blue. */
static void sms_mame_rgb(unsigned index, uint8_t *rgb)
{
    static const uint8_t rg[4] = {0, 78, 160, 238};
    static const uint8_t bl[4] = {0, 98, 160, 238};
    rgb[0] = rg[(index >> 4) & 3u];
    rgb[1] = rg[(index >> 2) & 3u];
    rgb[2] = bl[index & 3u];
}

/* Two small in-memory pictures prove a match, a one-dot mismatch and a flip
   control, and that the runner's RGB444 expansion maps to the same entry. A
   full Game Gear picture, filled from Game Gear palette colours rather than
   TMS9918A ones, proves the 160x144 geometry is read as 160 dots a row, not
   256, that a reference shifted one dot left fails naming dot 0, and that the
   rgb444 mode matches where the tms mode cannot. */
static int self_test(void)
{
    static uint8_t pic[8][3];
    static uint8_t same[8][3];
    static uint8_t expanded[8][3];
    static uint8_t flip[8][3];
    /* Fourteen Game Gear palette values: each channel is a nibble times 0x11,
       and none is one of the sixteen TMS9918A entries. */
    static const struct tms_rgb gg_triples[14] = {
        {85, 0, 0},   {0, 170, 0}, {0, 0, 255},  {255, 255, 0}, {0, 85, 85},
        {85, 0, 85},  {85, 85, 0}, {255, 0, 0},  {0, 255, 0},   {0, 0, 85},
        {85, 85, 85}, {170, 0, 0}, {0, 170, 85}, {170, 0, 170},
    };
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
    struct compare_result result;
    if (compare_rgb(&pic[0][0], &same[0][0], 8u, 4u, PALETTE_TMS, &result) != 0)
        failures++;
    if (compare_rgb(&pic[0][0], &expanded[0][0], 8u, 4u, PALETTE_TMS, &result) != 0)
        failures++;
    same[3][0] = tms_triples[15].r;
    same[3][1] = tms_triples[15].g;
    same[3][2] = tms_triples[15].b;
    /* The mismatch names dot 3 (row 0, column 3 of a four-dot row). */
    if (compare_rgb(&pic[0][0], &same[0][0], 8u, 4u, PALETTE_TMS, &result) != 1 ||
        result.diff_dot != 3u)
        failures++;
    /* The flip control: only dot 5 is no palette colour at all. */
    flip[5][0] = 1;
    flip[5][1] = 2;
    flip[5][2] = 3;
    if (compare_rgb(&pic[0][0], &flip[0][0], 8u, 4u, PALETTE_TMS, &result) != 1 ||
        result.diff_dot != 5u)
        failures++;

    /* The Game Gear geometry: 160 x 144 is 23,040 dots, and 23,040 is also a
       multiple of 256, so a width-blind inference reads it as 90 rows of 256. */
    const size_t gg_pixels = 160u * 144u;
    uint8_t *gg = (uint8_t *)malloc(3u * gg_pixels);
    uint8_t *gg_copy = (uint8_t *)malloc(3u * gg_pixels);
    uint8_t *gg_shift = (uint8_t *)malloc(3u * gg_pixels);
    if (gg == NULL || gg_copy == NULL || gg_shift == NULL) {
        free(gg);
        free(gg_copy);
        free(gg_shift);
        fputs("mame_compare self-test: out of memory\n", stderr);
        return 1;
    }
    for (size_t i = 0u; i < gg_pixels; i++) {
        const struct tms_rgb *c = &gg_triples[i % 14u];
        size_t column = i % 160u;
        size_t source = column + 1u < 160u ? i + 1u : i - column;
        const struct tms_rgb *s = &gg_triples[source % 14u];
        gg[3u * i + 0u] = c->r;
        gg[3u * i + 1u] = c->g;
        gg[3u * i + 2u] = c->b;
        gg_copy[3u * i + 0u] = c->r;
        gg_copy[3u * i + 1u] = c->g;
        gg_copy[3u * i + 2u] = c->b;
        gg_shift[3u * i + 0u] = s->r;
        gg_shift[3u * i + 1u] = s->g;
        gg_shift[3u * i + 2u] = s->b;
    }
    size_t width = 0u;
    if (picture_width(gg_pixels, -1, &width) != 0 || width != 160u)
        failures++;
    if (compare_rgb(gg, gg_copy, gg_pixels, 160u, PALETTE_RGB444, &result) != 0 ||
        result.width != 160u || result.height != 144u)
        failures++;
    /* The same Game Gear picture is not readable as a TMS9918A palette picture,
       so this control fails if the rgb444 mode above is dropped. */
    if (compare_rgb(gg, gg_copy, gg_pixels, 160u, PALETTE_TMS, &result) != 1 ||
        result.diff_dot != 0u)
        failures++;
    if (compare_rgb(gg, gg_shift, gg_pixels, 160u, PALETTE_RGB444, &result) != 1 ||
        result.diff_dot != 0u)
        failures++;
    else
        puts("mame_compare self-test: one-dot shift control names dot 0,0");
    if (picture_width(gg_pixels, 256, &width) != 0 || width != 256u)
        failures++;
    if (picture_width(gg_pixels, 7, &width) != 2)
        failures++;
    free(gg);
    free(gg_copy);
    free(gg_shift);

    /* The Master System's six-bit palette: a 256x192 picture in the core's
       encoding and the same indices in MAME's measured ramp must match in sms
       mode, while a one-dot shift fails naming dot 0 and a channel neither
       writer produces is named as not an SMS colour. */
    const size_t sms_pixels = 256u * 192u;
    uint8_t *sms_core = (uint8_t *)malloc(3u * sms_pixels);
    uint8_t *sms_mame = (uint8_t *)malloc(3u * sms_pixels);
    uint8_t *sms_shift = (uint8_t *)malloc(3u * sms_pixels);
    uint8_t *sms_bad = (uint8_t *)malloc(3u * sms_pixels);
    if (sms_core == NULL || sms_mame == NULL || sms_shift == NULL || sms_bad == NULL) {
        free(sms_core);
        free(sms_mame);
        free(sms_shift);
        free(sms_bad);
        fputs("mame_compare self-test: out of memory\n", stderr);
        return 1;
    }
    for (size_t i = 0u; i < sms_pixels; i++) {
        unsigned index = (unsigned)((i * 7u + 1u) & 63u);
        unsigned next = (unsigned)(((i + 1u) * 7u + 1u) & 63u);
        sms_core_rgb(index, &sms_core[3u * i]);
        sms_mame_rgb(index, &sms_mame[3u * i]);
        sms_mame_rgb(next, &sms_shift[3u * i]);
        sms_mame_rgb(index, &sms_bad[3u * i]);
    }
    /* Dot 5's green channel is neither the core's nor MAME's level. */
    sms_bad[3u * 5u + 1u] = 120u;
    if (compare_rgb(sms_core, sms_mame, sms_pixels, 256u, PALETTE_SMS, &result) != 0 ||
        result.width != 256u || result.height != 192u)
        failures++;
    if (compare_rgb(sms_core, sms_shift, sms_pixels, 256u, PALETTE_SMS, &result) != 1 ||
        result.diff_dot != 0u)
        failures++;
    if (compare_rgb(sms_core, sms_bad, sms_pixels, 256u, PALETTE_SMS, &result) != 1 ||
        result.diff_dot != 5u)
        failures++;
    /* The pair is not readable as TMS9918A entries, so this control fails if
       the sms mode above is dropped. */
    if (compare_rgb(sms_core, sms_mame, sms_pixels, 256u, PALETTE_TMS, &result) != 1 ||
        result.diff_dot != 0u)
        failures++;
    free(sms_core);
    free(sms_mame);
    free(sms_shift);
    free(sms_bad);

    if (failures != 0) {
        fprintf(stderr, "mame_compare self-test: %d failures\n", failures);
        return 1;
    }
    puts("mame_compare self-test: the SMS palette mode matches the core and MAME encodings, "
         "names a one-index shift at dot 0,0 and an unreadable channel, and the tms mode "
         "cannot read the pair");
    puts("mame_compare self-test: match, expansion, mismatch, flip, the Game Gear palette, "
         "one-dot shift and width controls pass");
    return 0;
}

/* Parses a positive width no larger than one picture row. */
static long parse_width(const char *text)
{
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value <= 0 || value > 8192)
        return -1;
    return value;
}

/* Parses a palette mode name, or -1 when it names none. */
static int parse_palette(const char *text)
{
    if (strcmp(text, "tms") == 0)
        return PALETTE_TMS;
    if (strcmp(text, "rgb444") == 0)
        return PALETTE_RGB444;
    if (strcmp(text, "sms") == 0)
        return PALETTE_SMS;
    return -1;
}

static void usage(void)
{
    fputs("usage: mame_compare [--width N] [--palette tms|rgb444|sms] FIRST.rgb SECOND.rgb | "
          "mame_compare --self-test\n",
          stderr);
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--self-test") == 0)
        return self_test();
    long explicit_width = -1;
    int palette = PALETTE_TMS;
    int first = 1;
    while (first < argc && argv[first][0] == '-') {
        if (strcmp(argv[first], "--width") == 0 && first + 1 < argc) {
            explicit_width = parse_width(argv[first + 1]);
            if (explicit_width < 0) {
                usage();
                return 2;
            }
            first += 2;
        } else if (strcmp(argv[first], "--palette") == 0 && first + 1 < argc) {
            palette = parse_palette(argv[first + 1]);
            if (palette < 0) {
                usage();
                return 2;
            }
            first += 2;
        } else {
            usage();
            return 2;
        }
    }
    if (argc != first + 2) {
        usage();
        return 2;
    }
    size_t a_size = 0u, b_size = 0u;
    uint8_t *a = read_rgb(argv[first], &a_size);
    uint8_t *b = read_rgb(argv[first + 1], &b_size);
    int rc = 2;
    if (a != NULL && b != NULL) {
        if (a_size != b_size) {
            printf("size differs: %lu and %lu dots\n", (unsigned long)(a_size / 3u),
                   (unsigned long)(b_size / 3u));
            rc = 1;
        } else {
            size_t pixels = a_size / 3u;
            size_t width = 0u;
            struct compare_result result;
            if (picture_width(pixels, explicit_width, &width) != 0) {
                rc = 2;
            } else {
                rc = compare_rgb(a, b, pixels, width, (enum palette_mode)palette, &result);
            }
        }
    }
    free(a);
    free(b);
    return rc;
}
