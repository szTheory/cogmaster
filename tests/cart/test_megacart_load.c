/* The 4 MiB Megacart loader's bounds: every body that is not exactly 4 MiB, or
   4 MiB behind a 512-byte copier header, is refused without changing the
   instance or the allocator, and a jammed 4 MiB body returns from one frame
   inside the declared bound. Run as cogmaster-test-megacart-load <case>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"

#define BODY 4194304u
#define HEADER 512u
#define BLOCK 32768u
#define TICKS_PER_FRAME 179208u
#define MAX_OVERSHOOT 69u

/* One buffer holds the largest accepted image (a 4 MiB body behind a copier
   header) so every leg can be probed and loaded from it. */
static uint8_t *image;
static uint8_t instance_before[sizeof(struct cogmaster)]; /* a refusal changes nothing */
static uint32_t allocs, frees;

static void *count_alloc(void *user, size_t size)
{
    (void)user;
    allocs++;
    return malloc(size);
}

static void count_free(void *user, void *p, size_t size)
{
    (void)user;
    (void)size;
    frees++;
    free(p);
}

static void build(void)
{
    image = (uint8_t *)malloc(BODY + HEADER);
    CHECK(image != NULL);
    if (image != NULL) {
        memset(image, 0xFF, BODY + HEADER);
    }
}

static cogmaster *make_instance(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = count_alloc;
    cfg.allocator.free = count_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    return m;
}

static cogmaster_cart_info new_info(void)
{
    cogmaster_cart_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    return info;
}

static cogmaster_media image_media(const void *img, size_t n, uint32_t machine)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img;
    media.image_size = n;
    media.machine = machine;
    return media;
}

/* A refused load returns want and leaves the instance byte-identical with the
   allocator's alloc and free counts unchanged. */
static void expect_refused(const char *what, cogmaster *m, const void *img, size_t n,
                           uint32_t machine, cogmaster_status want)
{
    memcpy(instance_before, m, sizeof instance_before);
    uint32_t allocs_before = allocs;
    uint32_t frees_before = frees;
    cogmaster_media media = image_media(img, n, machine);
    cogmaster_status got = cogmaster_load(m, &media);
    if (got != want) {
        fprintf(stderr, "%s: status %d, wanted %d\n", what, (int)got, (int)want);
        check_failures++;
    }
    if (memcmp(instance_before, m, sizeof instance_before) != 0) {
        fprintf(stderr, "%s: the refused load changed the instance\n", what);
        check_failures++;
    }
    if (allocs != allocs_before || frees != frees_before) {
        fprintf(stderr, "%s: the refused load changed the allocator (%lu/%lu to %lu/%lu)\n", what,
                (unsigned long)allocs_before, (unsigned long)frees_before, (unsigned long)allocs,
                (unsigned long)frees);
        check_failures++;
    }
}

/* A truncated, oversized or wrongly sized 4 MiB body is refused, the exact
   size and its copier-header form are accepted, an exact 2 MiB body is the
   MkII Multicart and loads, a 4 MiB body is refused on every profile but the
   SC-3000, and a jammed 4 MiB body returns inside the frame bound. */
static void test_limits(void)
{
    build();
    if (image == NULL)
        return;

    /* The probe answers first, so a status is pinned before any instance. The
       strip applies only when n is 512 past a whole page, so 4 MiB - 512 is a
       body one page short, not a header in front of a 4 MiB body. */
    cogmaster_cart_info info = new_info();
    CHECK_EQ_U64(cogmaster_probe(image, BODY - 1u, &info), COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    CHECK_EQ_U64(info.image_size, BODY - 1u);
    CHECK_EQ_U64(cogmaster_probe(image, BODY + 1u, &info), COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    CHECK_EQ_U64(info.image_size, BODY + 1u);
    CHECK_EQ_U64(cogmaster_probe(image, BODY - HEADER, &info),
                 COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    CHECK_EQ_U64(info.image_size, BODY - HEADER);
    CHECK_EQ_U64(info.body_offset, 0u);
    CHECK_EQ_U64(cogmaster_probe(image, BODY + HEADER, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.image_size, BODY + HEADER);
    CHECK_EQ_U64(info.body_offset, HEADER);
    CHECK_EQ_U64(info.board, COGMASTER__BOARD_MEGACART);
    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SC3000);
    /* Exactly 2 MiB is the MkII Multicart, which loads on the SC-3000 with its own board. */
    CHECK_EQ_U64(cogmaster_probe(image, 2097152u, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.board, COGMASTER__BOARD_MULTICART);
    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SC3000);

    cogmaster *m = make_instance();
    CHECK(m != NULL);
    if (m == NULL) {
        free(image);
        image = NULL;
        return;
    }

    /* Refusals on the SC-3000: the three lengths around the exact size and the copier-strip
       boundary. */
    expect_refused("4 MiB - 1", m, image, BODY - 1u, COGMASTER_MACHINE_SC3000,
                   COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    expect_refused("4 MiB + 1", m, image, BODY + 1u, COGMASTER_MACHINE_SC3000,
                   COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    expect_refused("4 MiB - 512", m, image, BODY - HEADER, COGMASTER_MACHINE_SC3000,
                   COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE);
    /* Exactly 2 MiB is the MkII Multicart, a load on the SC-3000, not a refusal. */
    cogmaster_media multicart_media = image_media(image, 2097152u, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &multicart_media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_MULTICART);
    CHECK_EQ_U64(m->cart.size, 2097152u);
    CHECK_EQ_U64(m->cart.ram_size, 32768u);
    /* A NULL image with a 4 MiB size is an argument error, not a size. */
    expect_refused("NULL 4 MiB", m, NULL, BODY, COGMASTER_MACHINE_SC3000,
                   COGMASTER_STATUS_ERR_ARGUMENT);

    /* The 4 MiB body is the SC-3000's board alone: every other profile refuses
       it after the machine switch and before the copy. */
    static const uint32_t others[4] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_SMS1,
                                       COGMASTER_MACHINE_GG, COGMASTER_MACHINE_SG1000};
    for (size_t k = 0; k < 4u; k++) {
        expect_refused("4 MiB profile", m, image, BODY, others[k],
                       COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    }

    /* The accepted copier-header form: the body after the 512-byte header is
       what the instance copies, and the board is the Megacart. */
    cogmaster_media media = image_media(image, BODY + HEADER, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.size, BODY);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_MEGACART);
    CHECK_EQ_U64(m->cart.ram_size, 32768u);

    /* A block-0 Castle signature over the all-$FF Dahjee fill is game data on
       this board: the skipped SG-window probe leaves the RAM at 32 KiB. */
    memcpy(image + 0x1CC3u, "ASCII 1986", 10u);
    media = image_media(image, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_MEGACART);
    CHECK_EQ_U64(m->cart.ram_size, 32768u);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_NONE);

    /* While block 0 still carries that Castle signature, the machine gate before cart_copy
       refuses the body on every profile but the SC-3000, with no cartridge allocation. */
    expect_refused("signed 4 MiB on SMS2", m, image, BODY, COGMASTER_MACHINE_SMS2,
                   COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    expect_refused("signed 4 MiB on SMS1", m, image, BODY, COGMASTER_MACHINE_SMS1,
                   COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    expect_refused("signed 4 MiB on GG", m, image, BODY, COGMASTER_MACHINE_GG,
                   COGMASTER_STATUS_ERR_PROFILE_REJECTED);
    expect_refused("signed 4 MiB on SG-1000", m, image, BODY, COGMASTER_MACHINE_SG1000,
                   COGMASTER_STATUS_ERR_PROFILE_REJECTED);

    /* A hostile 4 MiB body: the reset vector in block 127 jumps to a DI; HALT
       that nothing can wake, so the frame deadline is the only way out. */
    uint8_t *block = image + (size_t)127u * BLOCK;
    block[0x0000] = 0xC3u; /* JP $0200 */
    block[0x0001] = 0x00u;
    block[0x0002] = 0x02u;
    block[0x0200] = 0xF3u; /* DI; HALT */
    block[0x0201] = 0x76u;
    media = image_media(image, BODY, COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_run_result run;
    memset(&run, 0, sizeof run);
    run.size = (uint32_t)sizeof run;
    CHECK_EQ_U64(cogmaster_run_frame(m, &run), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(run.stop, COGMASTER_STOP_FRAME);
    CHECK(run.overshoot_ticks <= MAX_OVERSHOOT);
    CHECK(m->ticks >= TICKS_PER_FRAME);
    CHECK(m->ticks <= TICKS_PER_FRAME + MAX_OVERSHOOT);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
    free(image);
    image = NULL;
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"limits", test_limits},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-megacart-load <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "unknown case %s\n", argv[1]);
    return 2;
}
