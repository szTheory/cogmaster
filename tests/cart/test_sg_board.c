/* The SG-1000 RAM-window boards selected from the owned fixtures: hash-first from the regenerated
   table and the documented scan fallback, with each family's window read back through the bus.
   Run as cogmaster-test-sg-board <fixtures dir>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"

#define IMAGE_SIZE 32768u
#define WINDOW_8K 8192u
#define WINDOW_OTHELLO 2048u

static uint8_t image[IMAGE_SIZE];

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

/* Reads <dir>/<name>.sg into image; returns its length or 0. */
static size_t read_image(const char *dir, const char *name)
{
    char path[4096];
    int written = snprintf(path, sizeof path, "%s/%s.sg", dir, name);
    if (written < 0 || (size_t)written >= sizeof path) {
        fprintf(stderr, "fixtures path too long: %s/%s.sg\n", dir, name);
        return 0u;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        return 0u;
    }
    size_t n = fread(image, 1, sizeof image, file);
    int extra = fgetc(file);
    fclose(file);
    if (n != sizeof image || extra != EOF) {
        fprintf(stderr, "%s: wanted %u bytes, got %lu\n", path, (unsigned)IMAGE_SIZE,
                (unsigned long)n);
        return 0u;
    }
    return n;
}

static cogmaster *make_sg(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    if (m == NULL) {
        exit(1);
    }
    return m;
}

static cogmaster_media sg_media(size_t size)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = size;
    media.machine = COGMASTER_MACHINE_SG1000;
    return media;
}

/* The table names the image: the probe reports the ROM-only board with board_source DB. */
static void expect_registered(const char *dir, const char *name)
{
    size_t n = read_image(dir, name);
    CHECK(n != 0u);
    if (n == 0u)
        return;
    cogmaster_cart_info p;
    memset(&p, 0, sizeof p);
    p.size = (uint32_t)sizeof p;
    CHECK_EQ_U64(cogmaster_probe(image, n, &p), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(p.identified, 1u);
    CHECK_EQ_U64(p.board_source, COGMASTER_BOARD_SOURCE_DB);
    CHECK_EQ_U64(p.machine_guess, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(p.board, COGMASTER_BOARD_ROM_ONLY);
    CHECK_EQ_U64(p.video_mode, COGMASTER_VIDEO_SMS);
}

/* Loads <dir>/<name>.sg as SG-1000 and runs one frame, so the board's own program has run too. */
static cogmaster *load_and_run(const char *dir, const char *name)
{
    size_t n = read_image(dir, name);
    CHECK(n != 0u);
    if (n == 0u)
        return NULL;
    cogmaster_media media = sg_media(n);
    cogmaster *m = make_sg();
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_SG1000);
    cogmaster_run_result result;
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
    return m;
}

/* The Castle's 8 KiB window answers $8000-$9FFF and holds its bytes; $A000 is outside it. */
static void test_castle(const char *dir)
{
    expect_registered(dir, "sg_board_castle");
    cogmaster *m = load_and_run(dir, "sg_board_castle");
    if (m == NULL)
        return;
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_CASTLE);
    CHECK_EQ_U64(m->cart.ram_size, WINDOW_8K);
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 0x11);
    cogmaster__bus_write(m, 0x9FFFu, 0x22u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x9FFFu), 0x22);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 0x11);
    /* The Castle window leaves $C000-$FFFF on the machine's 1 KiB work RAM, and
       the accessor keeps reporting that RAM at 1024 bytes. */
    uint8_t *host = NULL;
    size_t host_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &host, &host_len), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(host_len, 1024u);
    if (host != NULL && host_len == 1024u) {
        host[0] = 0x66u;
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x66);
    }
    cogmaster_destroy(m);
}

/* Othello's 2 KiB buffer is selected only by its table row (it has no signature) and mirrors every
   2 KiB through $8000-$9FFF. */
static void test_othello(const char *dir)
{
    expect_registered(dir, "sg_board_othello");
    cogmaster *m = load_and_run(dir, "sg_board_othello");
    if (m == NULL)
        return;
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_OTHELLO);
    CHECK_EQ_U64(m->cart.ram_size, WINDOW_OTHELLO);
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 0x11);
    /* $8800 is the same 2 KiB offset: the buffer mirrors through the whole 8 KiB span. */
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8800u), 0x11);
    cogmaster__bus_write(m, 0x9FFFu, 0x22u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x9FFFu), 0x22);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x87FFu), 0x22);
    /* Othello's $8000-$9FFF window leaves the $C000-$FFFF work RAM and its
       accessor unchanged at 1 KiB. */
    uint8_t *host = NULL;
    size_t host_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &host, &host_len), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(host_len, 1024u);
    if (host != NULL && host_len == 1024u) {
        host[0] = 0x66u;
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x66);
    }
    cogmaster_destroy(m);
}

/* Dahjee A answers $2000-$3FFF from 8 KiB and leaves $C000-$FFFF on the machine's 1 KiB mirror. */
static void test_dahjee_a(const char *dir)
{
    expect_registered(dir, "sg_board_dahjee_a");
    cogmaster *m = load_and_run(dir, "sg_board_dahjee_a");
    if (m == NULL)
        return;
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_DAHJEE_A);
    CHECK_EQ_U64(m->cart.ram_size, WINDOW_8K);
    cogmaster__bus_write(m, 0x2000u, 0x11u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0x11);
    cogmaster__bus_write(m, 0x3FFFu, 0x22u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x3FFFu), 0x22);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0x11);
    /* $C000 is still the machine's 1 KiB work RAM, so $C400 aliases $C000. */
    cogmaster__bus_write(m, 0xC000u, 0x33u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x33);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x33);
    cogmaster_destroy(m);
}

/* Dahjee B's 8 KiB window replaces the machine's 1 KiB mirror over $C000-$FFFF, so $C000 and $C400
   hold separate bytes. */
static void test_dahjee_b(const char *dir)
{
    expect_registered(dir, "sg_board_dahjee_b");
    cogmaster *m = load_and_run(dir, "sg_board_dahjee_b");
    if (m == NULL)
        return;
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_DAHJEE_B);
    CHECK_EQ_U64(m->cart.ram_size, WINDOW_8K);
    cogmaster__bus_write(m, 0xC000u, 0x33u);
    cogmaster__bus_write(m, 0xC400u, 0x44u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x33);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x44);
    cogmaster__bus_write(m, 0xFFFFu, 0x55u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xFFFFu), 0x55);
    cogmaster_destroy(m);
}

/* An image with The Castle signature that no table row names is selected by the documented scan,
   and its 8 KiB window answers $8000-$9FFF. */
static void test_scan(const char *dir)
{
    size_t n = read_image(dir, "sg_board_scan");
    CHECK(n != 0u);
    if (n == 0u)
        return;
    cogmaster_cart_info p;
    memset(&p, 0, sizeof p);
    p.size = (uint32_t)sizeof p;
    CHECK_EQ_U64(cogmaster_probe(image, n, &p), COGMASTER_STATUS_OK);
    /* The scan decided: the image is not in the table. */
    CHECK_EQ_U64(p.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    cogmaster *m = load_and_run(dir, "sg_board_scan");
    if (m == NULL)
        return;
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_CASTLE);
    cogmaster__bus_write(m, 0x8000u, 0x11u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 0x11);
    cogmaster_destroy(m);
}

/* The tie image carries The Castle signature and the Dahjee A stores and fill at once; the copy
   refuses it before anything is allocated. */
static void test_tie(const char *dir)
{
    size_t n = read_image(dir, "sg_board_tie");
    CHECK(n != 0u);
    if (n == 0u)
        return;
    cogmaster_media media = sg_media(n);
    cogmaster *m = make_sg();
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
    cogmaster_destroy(m);
}

/* A deterministic pseudo-random body: the control that arbitrary data must not
   select a RAM-window board. */
static void fill_random(uint32_t seed)
{
    uint32_t s = seed;
    for (size_t i = 0; i < IMAGE_SIZE; i++) {
        s = s * 1664525u + 1013904223u;
        image[i] = (uint8_t)(s >> 24);
    }
}

/* Loads the prepared body as SG-1000 and checks the window it selected. */
static void expect_window(uint32_t kind, uint32_t ram)
{
    cogmaster_media media = sg_media(IMAGE_SIZE);
    cogmaster *m = make_sg();
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.sg_window, kind);
    CHECK_EQ_U64(m->cart.ram_size, ram);
    cogmaster_destroy(m);
}

/* An arbitrary body must keep the machine's 1 KiB mirror: the Dahjee B probe's
   threshold is far above the count a random 32 KiB body produces. */
static void test_random_control(void)
{
    for (uint32_t seed = 1u; seed <= 64u; seed++) {
        fill_random(seed * 2654435761u);
        expect_window(COGMASTER__SG_WINDOW_NONE, 0u);
    }
}

/* Eleven data triples that decode as LD (nn),A into $D000 are data, not a
   program: a low store count alone must not select Dahjee B. */
static void test_data_triples_control(void)
{
    memset(image, 0, sizeof image);
    for (size_t k = 0; k < 11u; k++) {
        image[0x3000u + 3u * k] = 0x32u;
        image[0x3000u + 3u * k + 1u] = 0x00u;
        image[0x3000u + 3u * k + 2u] = 0xD0u;
    }
    expect_window(COGMASTER__SG_WINDOW_NONE, 0u);
}

/* The same data plus The Castle signature selects Castle, not a tie: the weak
   Dahjee B count is not corroborated and must not refuse the image. */
static void test_data_triples_castle_control(void)
{
    static const char sig[10] = {'A', 'S', 'C', 'I', 'I', ' ', '1', '9', '8', '6'};
    memset(image, 0, sizeof image);
    for (size_t k = 0; k < 11u; k++) {
        image[0x3000u + 3u * k] = 0x32u;
        image[0x3000u + 3u * k + 1u] = 0x00u;
        image[0x3000u + 3u * k + 2u] = 0xD0u;
    }
    memcpy(image + 0x1CC3u, sig, sizeof sig);
    expect_window(COGMASTER__SG_WINDOW_CASTLE, WINDOW_8K);
}

/* A bounded run of 64 absolute stores into $D000 is the corroboration the
   Dahjee B probe asks for, so the tightened count still selects the board. */
static void test_store_run_selects_b(void)
{
    memset(image, 0, sizeof image);
    for (size_t k = 0; k < 64u; k++) {
        image[0x100u + 3u * k] = 0x32u;
        image[0x100u + 3u * k + 1u] = 0x00u;
        image[0x100u + 3u * k + 2u] = 0xD0u;
    }
    expect_window(COGMASTER__SG_WINDOW_DAHJEE_B, WINDOW_8K);
}

/* The Dahjee span counters read every absolute store form, not only $32: a
   bounded run of LD (nn),HL and ED LD (nn),rr stores counts too. */
static void test_scan_store_opcodes(void)
{
    struct cogmaster__scan scan;
    size_t i = 0u;
    memset(image, 0, sizeof image);
    for (size_t k = 0; k < 4u; k++) {
        image[i++] = 0x32u;
        image[i++] = 0x00u;
        image[i++] = 0xD0u;
    }
    for (size_t k = 0; k < 4u; k++) {
        image[i++] = 0x22u;
        image[i++] = 0x00u;
        image[i++] = 0xE0u;
    }
    for (size_t k = 0; k < 4u; k++) {
        image[i++] = 0xEDu;
        image[i++] = 0x63u;
        image[i++] = 0x00u;
        image[i++] = 0xF0u;
    }
    cogmaster__cart_scan(image, i, &scan);
    CHECK_EQ_U64(scan.dahjee_b, 12u);
    CHECK_EQ_U64(scan.dahjee_a, 0u);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-sg-board <fixtures dir>\n");
        return 2;
    }
    test_castle(argv[1]);
    test_othello(argv[1]);
    test_dahjee_a(argv[1]);
    test_dahjee_b(argv[1]);
    test_scan(argv[1]);
    test_tie(argv[1]);
    test_random_control();
    test_data_triples_control();
    test_data_triples_castle_control();
    test_store_run_selects_b();
    test_scan_store_opcodes();
    CHECK_DONE();
}
