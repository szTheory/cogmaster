/* The internal state visitor, the first-fault record and reset over the
   test card and over a loaded image: cogmaster-test-state <case>. The tests
   call the visitor and the fault recorder directly, beside the public
   API-15 path. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "state.h"
#include "state_size.h"
#include "../check.h"

#define BUF 393216u        /* includes the emitted RGB444 field and cartridge RAM */
#define MAX_FIELDS 240000u /* memory bytes plus emitted pixels and bounded scalar state */
#define IMAGE_SIZE 1024u
#define TICKS_PER_FRAME 179208u
#define POISON 0xA5u
#define TAG_BUF 8192u

static uint8_t good[BUF];
static uint8_t bad[BUF];
static uint8_t before[BUF];
static uint8_t after[BUF];
static struct cogmaster__state_field fields[MAX_FIELDS];
static uint8_t tag_buf[TAG_BUF];
static uint8_t tag_before[TAG_BUF];
static uint16_t pixels[256u * 240u];
static uint16_t pixels_b[256u * 240u];
static int16_t pcm_a[COGMASTER__AUDIO_MAX_FRAMES * 2u];
static int16_t pcm_b[COGMASTER__AUDIO_MAX_FRAMES * 2u];
static uint8_t snapshot[sizeof(struct cogmaster)];
static uint8_t img_loop[IMAGE_SIZE];
static uint8_t img_halt[IMAGE_SIZE];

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

static cogmaster_config make_config(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    return cfg;
}

/* A new instance of the profile running the 1 KiB image img, or the test
   card when img is NULL, with the FM unit as fm says. */
static cogmaster *make_fm_with(const uint8_t *img, uint32_t machine, uint32_t region, uint32_t tv,
                               uint32_t fm)
{
    cogmaster_config cfg = make_config();
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img;
    media.image_size = img != NULL ? IMAGE_SIZE : 0u;
    media.machine = machine;
    media.region = region;
    media.tv = tv;
    media.fm = fm;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

static cogmaster *make_with(const uint8_t *img, uint32_t machine, uint32_t region, uint32_t tv)
{
    return make_fm_with(img, machine, region, tv, COGMASTER_FM_AUTO);
}

/* A new instance with the test card of machine loaded. */
static cogmaster *make(uint32_t machine)
{
    return make_with(NULL, machine, COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO);
}

/* A new Master System instance running the 1 KiB image img. */
static cogmaster *make_image(const uint8_t *img)
{
    return make_with(img, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO);
}

/* A self-authored full-size BIOS image: every 16 KiB bank differs, and the
   first three bytes are di; jr -2 so the CPU runs from bank 0. No Sega byte. */
#define BIOS_IMAGE_SIZE 262144u
static uint8_t bios_image[BIOS_IMAGE_SIZE];

static void bios_image_fill(void)
{
    for (uint32_t i = 0; i < BIOS_IMAGE_SIZE; i++) {
        bios_image[i] = (uint8_t)(i * 7u + 3u + (i >> 14));
    }
    bios_image[0] = 0xF3u;
    bios_image[1] = 0x18u;
    bios_image[2] = 0xFEu;
}

/* A BIOS-only instance of the given machine running the first bios_size bytes
   of bios_image: a NULL image with a valid BIOS is a BIOS-only boot. */
static cogmaster *make_bios_with(uint32_t machine, const uint8_t *bios, size_t bios_size)
{
    cogmaster_config cfg = make_config();
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = machine;
    media.bios = bios;
    media.bios_size = bios_size;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* A counting allocator: the public state calls must not change the count. */
typedef struct alloc_count {
    uint32_t allocs, frees;
} alloc_count;

static void *counted_alloc(void *user, size_t size)
{
    alloc_count *c = (alloc_count *)user;
    c->allocs++;
    return malloc(size);
}

static void counted_free(void *user, void *ptr, size_t size)
{
    alloc_count *c = (alloc_count *)user;
    (void)size;
    c->frees++;
    free(ptr);
}

/* A test-card instance of machine on a counting allocator, so size, save and
   load can be shown to allocate nothing. */
static cogmaster *make_counted(uint32_t machine, alloc_count *c)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = counted_alloc;
    cfg.allocator.free = counted_free;
    cfg.allocator.user = c;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = machine;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* A frame request over buf at the field width, after a memset. */
static cogmaster_frame frame_at(uint16_t *buf)
{
    cogmaster_frame io;
    memset(&io, 0, sizeof io);
    io.size = (uint32_t)sizeof io;
    io.pixels = buf;
    io.pitch_bytes = COGMASTER__FIELD_W * 2u;
    io.flags = 0u;
    return io;
}

/* Runs one frame without draining the audio of earlier ones, then drains it. */
static void run_frame_drained(cogmaster *m, int16_t *pcm, cogmaster_audio *a)
{
    memset(a, 0, sizeof *a);
    a->size = (uint32_t)sizeof *a;
    a->samples = pcm;
    a->capacity = COGMASTER__AUDIO_MAX_FRAMES;
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_audio(m, a), COGMASTER_STATUS_OK);
}

/* The two copies of a frame are byte-identical over the copied rectangle. */
static void compare_pictures(const char *what, const cogmaster_frame *a, const cogmaster_frame *b,
                             const uint16_t *pa, const uint16_t *pb)
{
    int same = a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
    for (uint32_t row = 0u; same && row < a->h; row++) {
        const uint16_t *ra = pa + (a->y + row) * COGMASTER__FIELD_W + a->x;
        const uint16_t *rb = pb + (b->y + row) * COGMASTER__FIELD_W + b->x;
        if (memcmp(ra, rb, (size_t)a->w * sizeof *ra) != 0) {
            same = 0;
        }
    }
    if (!same) {
        fprintf(stderr, "%s: the pictures differ\n", what);
        check_failures++;
    }
}

/* The FM unit's ports, written as a Z80 writes them: the unit audible, then instrument 1 on
   voice 0 at an f-number of $180 in block 4, keyed on. */
static void play_fm_note(cogmaster *m)
{
    static const uint8_t writes[][2] = {{0xF2u, 3u},    {0xF0u, 0x30u}, {0xF1u, 0x10u},
                                        {0xF0u, 0x10u}, {0xF1u, 0x80u}, {0xF0u, 0x20u},
                                        {0xF1u, 0x19u}};
    for (size_t i = 0; i < sizeof writes / sizeof writes[0]; i++) {
        cogmaster__bus_out(m, writes[i][0], writes[i][1]);
    }
}

/* An image that keeps changing RAM, registers and flags: a loop that
   increments and stores a counter, so a resumed run that misses any field
   drifts. */
static void fill_images(void)
{
    static const uint8_t prog[] = {
        0xF3u,               /* DI */
        0x21u, 0x00u, 0xC1u, /* LD HL,$C100 */
        0x34u,               /* INC (HL) */
        0x7Eu,               /* LD A,(HL) */
        0x23u,               /* INC HL */
        0x77u,               /* LD (HL),A */
        0xD9u,               /* EXX */
        0x08u,               /* EX AF,AF' */
        0x18u, 0xF8u,        /* JR -8, back to INC (HL) */
    };
    memset(img_loop, 0, sizeof img_loop);
    memcpy(img_loop, prog, sizeof prog);
    memset(img_halt, 0, sizeof img_halt);
    img_halt[0] = 0xF3u; /* DI; HALT */
    img_halt[1] = 0x76u;
}

/* Each frame's audio is taken, as a host does, so the dropped counter that
   the state saves does not depend on the cadence phase two instances reached
   by different routes. */
static void run_frames(cogmaster *m, uint32_t n)
{
    static int16_t pcm[COGMASTER__AUDIO_MAX_FRAMES * 2u];
    for (uint32_t i = 0; i < n; i++) {
        cogmaster_audio a;
        memset(&a, 0, sizeof a);
        a.size = (uint32_t)sizeof a;
        a.samples = pcm;
        a.capacity = COGMASTER__AUDIO_MAX_FRAMES;
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_get_audio(m, &a), COGMASTER_STATUS_OK);
    }
}

/* Saves m into buf and returns the state size, or 0 after a failed check. */
static size_t save(const cogmaster *m, uint8_t *buf)
{
    size_t size = cogmaster__state_size(m);
    CHECK(size > 64u && size <= BUF);
    if (size <= 64u || size > BUF) {
        return 0u;
    }
    CHECK_EQ_U64(cogmaster__state_save(m, buf, size), COGMASTER_STATUS_OK);
    return size;
}

static uint64_t get_le(const uint8_t *p, uint32_t width)
{
    uint64_t v = 0u;
    for (uint32_t i = 0; i < width; i++) {
        v |= (uint64_t)p[i] << (8u * i);
    }
    return v;
}

static void put_le(uint8_t *p, uint64_t v, uint32_t width)
{
    for (uint32_t i = 0; i < width; i++) {
        p[i] = (uint8_t)(v >> (8u * i));
    }
}

/* The fields of m's state; fails the test when there are none. */
static size_t record(const cogmaster *m)
{
    size_t n = cogmaster__state_record(m, fields, MAX_FIELDS);
    CHECK(n > 0u && n <= MAX_FIELDS);
    return n <= MAX_FIELDS ? n : 0u;
}

/* The first field named name, or NULL after a failed check. */
static const struct cogmaster__state_field *field(size_t n, const char *name)
{
    for (size_t i = 0; i < n; i++) {
        if (strcmp(fields[i].name, name) == 0) {
            return &fields[i];
        }
    }
    fprintf(stderr, "no state field named %s\n", name);
    check_failures++;
    return NULL;
}

/* Loads the size bytes of bad into target, which must refuse them with the
   expected status and still save the bytes it saved before. */
static void expect_refused(const char *what, cogmaster_status want, cogmaster *target, size_t size,
                           size_t target_size)
{
    cogmaster_status st = cogmaster__state_load(target, bad, size);
    if (st != want) {
        fprintf(stderr, "%s: status %lu, expected %lu\n", what, (unsigned long)st,
                (unsigned long)want);
        check_failures++;
    }
    if (save(target, after) != target_size || memcmp(before, after, target_size) != 0) {
        fprintf(stderr, "%s: the refused load changed the instance\n", what);
        check_failures++;
    }
}

/* The status a state refused on field name reports. The header's format pair
   (format version, header size, behaviour revision) and the profile's other
   keys are refused by the header pass as a version error; a wrong machine or
   length is a size error; every other field, a bad magic or a checksum
   mismatch is corruption. */
static cogmaster_status refused_status(const char *name)
{
    if (strcmp(name, "machine") == 0) {
        return COGMASTER_STATUS_ERR_STATE_SIZE;
    }
    static const char *const version_keys[] = {
        "format_version", "header_size", "total_size", "behaviour_revision",
        "region",         "tv",          "video_mode", "rom_crc32",
        "fm_unit",        "boot",        "bios_crc32"};
    for (size_t i = 0; i < sizeof version_keys / sizeof version_keys[0]; i++) {
        if (strcmp(name, version_keys[i]) == 0) {
            return COGMASTER_STATUS_ERR_STATE_VERSION;
        }
    }
    return COGMASTER_STATUS_ERR_STATE_CORRUPT;
}

/* A state taken mid-frame from a running image, loaded into a fresh
   instance of the same image, resumes exactly: five more frames of each
   save the same bytes. */
static void round_trip_image(uint32_t region, uint32_t tv)
{
    fill_images();
    cogmaster *a = make_with(img_loop, COGMASTER_MACHINE_SMS2, region, tv);
    if (a->fm_unit) {
        /* The chip is mid-note when the state is taken, its envelopes and phases moving. */
        play_fm_note(a);
    }
    run_frames(a, 2u);
    for (uint32_t i = 0; i < 1000u; i++) {
        cogmaster__z80_step(a);
    }
    CHECK(a->ticks < a->bus.deadline);
    size_t size = save(a, good);
    cogmaster *b = make_with(img_loop, COGMASTER_MACHINE_SMS2, region, tv);
    run_frames(b, 1u);
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_size(b), size);
        CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(save(b, after), size);
        CHECK(memcmp(good, after, size) == 0);
        /* The cadence phase is state: the loaded instance resumes where a was. */
        CHECK_EQ_U64(b->synth.phase, a->synth.phase);
        run_frames(a, 5u);
        run_frames(b, 5u);
        CHECK_EQ_U64(b->synth.phase, a->synth.phase);
        CHECK_EQ_U64(save(a, good), size);
        CHECK_EQ_U64(save(b, after), size);
        CHECK(memcmp(good, after, size) == 0);
        /* The instances agree beyond the bytes they save. */
        CHECK(memcmp(a->ram, b->ram, sizeof a->ram) == 0);
        CHECK(memcmp(&a->z80, &b->z80, sizeof a->z80) == 0);
        CHECK_EQ_U64(a->ticks, b->ticks);
        CHECK(a->ram[0x100] != 0u);
    }
    cogmaster_destroy(a);
    cogmaster_destroy(b);
}

/* The fields an FM unit adds: the chip's block, its next sample tick and the control port. A
   chip field repeats for each slot, voice and patch with the same bound, so one of each
   distinct name and bound stands for them all. */
static int fm_field(size_t n, size_t i, size_t start)
{
    const struct cogmaster__state_field *fd = &fields[i];

    if (strncmp(fd->name, "opll_", 5u) != 0) {
        return strcmp(fd->name, "fm_next") == 0 || strcmp(fd->name, "io_audio_ctrl") == 0;
    }
    for (size_t k = start; k < i && k < n; k++) {
        if (strcmp(fields[k].name, fd->name) == 0 && fields[k].min == fd->min &&
            fields[k].max == fd->max) {
            return 0;
        }
    }
    return 1;
}

static void sweep(cogmaster *src, cogmaster *target, int fm_only)
{
    size_t size = save(src, good);
    size_t target_size = save(target, before);
    size_t n = record(src);
    CHECK(n >= 14u);
    size_t swept = 0;
    size_t ram = 0;
    size_t fm_start = 0;
    while (fm_start < n && strncmp(fields[fm_start].name, "opll_", 5u) != 0) {
        fm_start++;
    }
    for (size_t i = 0; i < n && size != 0u; i++) {
        const struct cogmaster__state_field *fd = &fields[i];
        CHECK(fd->offset + fd->width <= size);
        if (strcmp(fd->name, "ram") == 0) {
            ram++;
        }
        if (fm_only && !fm_field(n, i, fm_start)) {
            continue;
        }
        /* The three pixel buffers are one RECORD entry each with the aggregate
           width. Patch the block's first, one interior and last 16-bit element
           to 4096, outside the shared RGB444 bound, and require each refusal;
           never compute 1 << (8 * width) and never put_le the aggregate width. */
        if (fd->width > 8u) {
            uint32_t elements = fd->width / 2u;
            const uint32_t picks[3] = {0u, elements / 2u, elements - 1u};
            for (size_t j = 0; j < 3u; j++) {
                if (j > 0u && picks[j] == picks[j - 1u]) {
                    continue;
                }
                memcpy(bad, good, size);
                put_le(bad + fd->offset + (size_t)picks[j] * 2u, 4096u, 2u);
                cogmaster__state_seal(bad, size);
                expect_refused(fd->name, refused_status(fd->name), target, size, target_size);
                swept++;
            }
            continue;
        }
        uint64_t type_max = fd->width == 8u ? UINT64_MAX : (UINT64_C(1) << (8u * fd->width)) - 1u;
        const uint64_t outside[2] = {fd->max + 1u, fd->min - 1u};
        const int sweep_side[2] = {fd->max < type_max, fd->min > 0u};
        for (size_t j = 0; j < 2u; j++) {
            if (!sweep_side[j]) {
                continue;
            }
            memcpy(bad, good, size);
            put_le(bad + fd->offset, outside[j], fd->width);
            cogmaster__state_seal(bad, size);
            expect_refused(fd->name, refused_status(fd->name), target, size, target_size);
            swept++;
        }
    }
    printf("state fields: %lu recorded, %lu out-of-range values refused\n", (unsigned long)n,
           (unsigned long)swept);
    CHECK(swept >= 30u);
    CHECK_EQ_U64(ram, 8192);
    static const char *const named[] = {
        "z80_pc",          "z80_sp",        "z80_wz",          "z80_im",
        "z80_idx",         "z80_halted",    "z80_int_line",    "z80_nmi_pending",
        "bus_deadline",    "bus_at",        "bus_line",        "bus_t",
        "vdp_reg",         "vdp_status",    "vdp_latch",       "vdp_code",
        "vdp_addr",        "vdp_buffer",    "vdp_pause",       "vdp_cram",
        "vdp_vram",        "machine",       "region",          "tv",
        "io_mem_ctrl",     "io_ctrl",       "io_gg",           "bus_op_pc",
        "bus_op",          "fm_unit",       "synth_phase",     "boot",
        "bios_crc32",      "sprite_attr",   "sprite_legacy",   "sprite_size",
        "vdp_fifth_index", "bios_page_0",   "bios_page_1",     "bios_page_2",
        "io_ppi_control",  "io_ppi_a",      "io_ppi_b",        "io_ppi_c",
        "pending_keys_0",  "pending_keys_1", "pending_keys_2", "input_keys_0",
        "input_keys_1",    "input_keys_2"};
    for (size_t i = 0; i < sizeof named / sizeof named[0]; i++) {
        (void)field(n, named[i]);
    }
    /* The profile is resolved: no field of it is AUTO or outside its set. */
    static const char *const profile[] = {"machine", "region", "tv"};
    for (size_t i = 0; i < 3u; i++) {
        const struct cogmaster__state_field *fd = field(n, profile[i]);
        if (fd != NULL) {
            CHECK(fd->min >= 1u && fd->max <= 2u);
        }
    }
    /* The synth phase is below the cadence modulus of the instance's TV: both
       edges load, the modulus itself is refused with nothing changed. */
    const struct cogmaster__state_field *phase = field(n, "synth_phase");
    if (phase != NULL && size != 0u) {
        uint64_t mod =
            src->tv == COGMASTER_TV_PAL ? COGMASTER__AUDIO_MOD_PAL : COGMASTER__AUDIO_MOD_NTSC;
        CHECK_EQ_U64(phase->min, 0);
        CHECK_EQ_U64(phase->max, mod - 1u);
        memcpy(bad, good, size);
        put_le(bad + phase->offset, mod, phase->width);
        cogmaster__state_seal(bad, size);
        expect_refused("synth phase at the modulus", COGMASTER_STATUS_ERR_STATE_CORRUPT, target,
                       size, target_size);
        const uint64_t edges[2] = {0u, mod - 1u};
        for (size_t j = 0; j < 2u; j++) {
            memcpy(bad, good, size);
            put_le(bad + phase->offset, edges[j], phase->width);
            cogmaster__state_seal(bad, size);
            CHECK_EQ_U64(cogmaster__state_load(target, bad, size), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(target->synth.phase, edges[j]);
        }
    }
    /* The control: the unchanged state, resealed, loads. */
    if (size != 0u) {
        memcpy(bad, good, size);
        cogmaster__state_seal(bad, size);
        CHECK(memcmp(bad, good, size) == 0);
        CHECK_EQ_U64(cogmaster__state_load(target, bad, size), COGMASTER_STATUS_OK);
    }
}

/* A state of one profile is refused by an instance of another, and loads
   into its own. */
static void reject_other_profile(void)
{
    static const uint32_t pairs[][2] = {
        {COGMASTER_REGION_EXPORT, COGMASTER_TV_PAL},
        {COGMASTER_REGION_JAPAN, COGMASTER_TV_NTSC},
    };
    for (size_t k = 0; k < 2u; k++) {
        /* The Japanese console carries the FM unit by default, which makes its state a
           different size; without it the states are the same size and only the profile
           differs. */
        cogmaster *src =
            make_fm_with(NULL, COGMASTER_MACHINE_SMS2, pairs[k][0], pairs[k][1], COGMASTER_FM_OFF);
        run_frames(src, 3u);
        cogmaster *target = make(COGMASTER_MACHINE_SMS2);
        run_frames(target, 3u);
        size_t size = save(src, bad);
        size_t target_size = save(target, before);
        CHECK_EQ_U64(size, target_size);
        if (size != 0u && size == target_size) {
            expect_refused("state of another profile", COGMASTER_STATUS_ERR_STATE_VERSION, target,
                           size, target_size);
            cogmaster *same = make_fm_with(NULL, COGMASTER_MACHINE_SMS2, pairs[k][0], pairs[k][1],
                                           COGMASTER_FM_OFF);
            CHECK_EQ_U64(cogmaster__state_load(same, bad, size), COGMASTER_STATUS_OK);
            cogmaster_destroy(same);
        }
        cogmaster_destroy(src);
        cogmaster_destroy(target);
    }
}

/* A new export Master System test card with the FM unit attached or not. */
static cogmaster *make_fm(uint32_t fm)
{
    cogmaster_config cfg = make_config();
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = COGMASTER_MACHINE_SMS2;
    media.region = COGMASTER_REGION_EXPORT;
    media.fm = fm;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* Two instances of one machine, region and TV that differ only in the FM
   unit refuse each other's state, and each loads its own: the YM2413's block
   is in the state exactly when the unit is attached, so the sizes differ. */
static void reject_other_fm(void)
{
    cogmaster *with = make_fm(COGMASTER_FM_ON);
    cogmaster *without = make_fm(COGMASTER_FM_OFF);
    run_frames(with, 3u);
    run_frames(without, 3u);
    size_t size = save(with, bad);
    size_t target_size = save(without, before);
    CHECK(size > target_size);
    if (size > target_size && target_size != 0u) {
        expect_refused("state of the other fm unit", COGMASTER_STATUS_ERR_STATE_SIZE, without, size,
                       target_size);
        cogmaster *same = make_fm(COGMASTER_FM_ON);
        CHECK_EQ_U64(cogmaster__state_load(same, bad, size), COGMASTER_STATUS_OK);
        cogmaster_destroy(same);
        /* The smaller state is no better for the unit: its bytes stop short of the
           chip's block. */
        CHECK_EQ_U64(save(without, good), target_size);
        CHECK_EQ_U64(save(with, before), size);
        memcpy(bad, good, target_size);
        expect_refused("state without the fm block", COGMASTER_STATUS_ERR_STATE_SIZE, with,
                       target_size, size);
    }
    cogmaster_destroy(with);
    cogmaster_destroy(without);
}

static uint8_t img_board[512u * 1024u];

/* A new Master System instance running the first n bytes of img_board. */
static cogmaster *make_board(size_t n)
{
    cogmaster_config cfg = make_config();
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    if (m == NULL) {
        exit(1);
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img_board;
    media.image_size = n;
    media.machine = COGMASTER_MACHINE_SMS2;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* Pages, maps cartridge RAM and fills some of it, runs, then saves, loads
   into a fresh instance and saves again: equal states, equal registers and
   RAM. Every field one step out of range is refused, the registers and each
   cartridge RAM byte are recorded, and a bank at or past the page count is
   refused. */
static void mapper_round_trip(size_t n, uint32_t board, uint32_t ram_size, const uint16_t *writes,
                              size_t n_writes)
{
    cogmaster *a = make_board(n);
    CHECK_EQ_U64(a->cart.board, board);
    for (size_t i = 0; i < n_writes; i += 2u) {
        cogmaster__bus_write(a, writes[i], (uint8_t)writes[i + 1u]);
    }
    for (uint32_t i = 0; i < 0x2000u; i++) {
        cogmaster__bus_write(a, (uint16_t)(0xA000u + i), (uint8_t)(i * 7u + 1u));
    }
    run_frames(a, 2u);
    cogmaster *b = make_board(n);
    run_frames(b, 1u);
    size_t size = save(a, good);
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(save(b, after), size);
        CHECK(memcmp(good, after, size) == 0);
        CHECK(memcmp(&a->mapper, &b->mapper, sizeof a->mapper) == 0);
        CHECK(a->cart.ram_size == b->cart.ram_size &&
              memcmp(a->cart.ram, b->cart.ram, a->cart.ram_size) == 0);
        uint32_t set = 0;
        for (uint32_t i = 0; i < b->cart.ram_size; i++) {
            set += b->cart.ram[i] != 0u;
        }
        CHECK(set >= 0x1000u);
    }
    size_t fields_n = record(a);
    size_t cart_ram = 0, banks = 0;
    for (size_t i = 0; i < fields_n; i++) {
        cart_ram += strcmp(fields[i].name, "cart_ram") == 0;
        if (strcmp(fields[i].name, "mapper_bank") == 0) {
            banks++;
            CHECK_EQ_U64(fields[i].max, a->cart.pages - 1u);
        }
    }
    CHECK_EQ_U64(cart_ram, ram_size);
    CHECK_EQ_U64(banks, 3);
    (void)field(fields_n, "mapper_board");
    (void)field(fields_n, "mapper_ctrl");
    cogmaster *target = make_board(n);
    run_frames(target, 1u);
    sweep(a, target, 0);
    cogmaster_destroy(a);
    cogmaster_destroy(b);
    cogmaster_destroy(target);
}

/* A 512 KiB Sega image with cartridge RAM bank 1 mapped and banks paged,
   and a 128 KiB Codemasters image with its RAM mapped. */
static void test_state_mapper(void)
{
    memset(img_board, 0, sizeof img_board);
    static const uint16_t sega[] = {0xFFFCu, 0x0Cu, 0xFFFDu, 0x05u, 0xFFFEu, 0x1Fu, 0xFFFFu, 0x02u};
    mapper_round_trip(512u * 1024u, COGMASTER__BOARD_SEGA, 32768u, sega, 8u);
    /* The Codemasters header at $7FE0: 8 pages, 15 June 1994 12:30, checksum
       $1234 and its complement, $7FEF zero. */
    static const uint8_t header[16] = {0x08u, 0x15u, 0x06u, 0x94u, 0x12u, 0x30u, 0x34u, 0x12u,
                                       0xCCu, 0xEDu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u};
    memcpy(img_board + 0x7FE0u, header, sizeof header);
    static const uint16_t cm[] = {0x4000u, 0x83u, 0x8000u, 0x06u};
    mapper_round_trip(128u * 1024u, COGMASTER__BOARD_CODEMASTERS, 8192u, cm, 4u);
}

/* The ports a guest wrote survive a save and load: $3E and $3F on the
   Master System, $3F and the link and stereo registers on the Game Gear. */
static void io_round_trip(void)
{
    const uint32_t machines[] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_GG};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *a = make(machines[k]);
        cogmaster__bus_out(a, 0x003Fu, 0x55u);
        if (k == 0u) {
            cogmaster__bus_out(a, 0x003Eu, 0xAFu);
        } else {
            cogmaster__bus_out(a, 0x0002u, 0x12u);
            cogmaster__bus_out(a, 0x0006u, 0x34u);
            CHECK_EQ_HEX(a->io.gg[5], 0x34);
        }
        run_frames(a, 1u);
        size_t size = save(a, good);
        cogmaster *b = make(machines[k]);
        if (size != 0u) {
            CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
            CHECK(memcmp(&a->io, &b->io, sizeof a->io) == 0);
            CHECK_EQ_HEX(b->io.io_ctrl, 0x55);
            CHECK_EQ_HEX(b->io.mem_ctrl, k == 0u ? 0xAF : 0xA8);
        }
        cogmaster_destroy(a);
        cogmaster_destroy(b);
    }
}

/* The generic sweep cannot see the cross-field rule: a page byte inside its own
   0..15 bound can still name a bank the instance's firmware lacks. An 8 KiB
   state must carry zero pages, a full-size state pages below its count, and an
   in-range resealed page loads and is applied. */
static void bios_pages_leg(void)
{
    bios_image_fill();
    /* The 8 KiB image never pages, so a page byte of 1 is corrupt. */
    cogmaster *small = make_bios_with(COGMASTER_MACHINE_SMS2, bios_image, 8192u);
    size_t n = record(small);
    size_t size = save(small, good);
    cogmaster *target = make_bios_with(COGMASTER_MACHINE_SMS2, bios_image, 8192u);
    size_t target_size = save(target, before);
    const struct cogmaster__state_field *small_page = field(n, "bios_page_0");
    if (small_page != NULL && size != 0u) {
        memcpy(bad, good, size);
        put_le(bad + small_page->offset, 1u, small_page->width);
        cogmaster__state_seal(bad, size);
        expect_refused("an 8 KiB state with a page", COGMASTER_STATUS_ERR_STATE_CORRUPT, target,
                       size, target_size);
    }
    cogmaster_destroy(target);
    cogmaster_destroy(small);

    /* A 128 KiB image has 8 pages: 8 is out of range, 7 loads and applies. */
    cogmaster *src = make_bios_with(COGMASTER_MACHINE_SMS2, bios_image, 131072u);
    run_frames(src, 2u);
    n = record(src);
    size = save(src, good);
    target = make_bios_with(COGMASTER_MACHINE_SMS2, bios_image, 131072u);
    run_frames(target, 1u);
    target_size = save(target, before);
    const struct cogmaster__state_field *page = field(n, "bios_page_0");
    if (page != NULL && size != 0u) {
        memcpy(bad, good, size);
        put_le(bad + page->offset, 8u, page->width);
        cogmaster__state_seal(bad, size);
        expect_refused("a full-size state at its page count", COGMASTER_STATUS_ERR_STATE_CORRUPT,
                       target, size, target_size);
        memcpy(bad, good, size);
        put_le(bad + page->offset, 7u, page->width);
        cogmaster__state_seal(bad, size);
        CHECK_EQ_U64(cogmaster__state_load(target, bad, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(target->bios.page[0], 7u);
    }
    cogmaster_destroy(target);
    cogmaster_destroy(src);

    /* A 1 KiB Game Gear BIOS never pages either: its state must carry zero
       pages, loads back, and a non-zero page is corrupt. */
    cogmaster *gg_src = make_bios_with(COGMASTER_MACHINE_GG, bios_image, COGMASTER__BIOS_SIZE_GG);
    run_frames(gg_src, 1u);
    n = record(gg_src);
    size = save(gg_src, good);
    cogmaster *gg_target =
        make_bios_with(COGMASTER_MACHINE_GG, bios_image, COGMASTER__BIOS_SIZE_GG);
    target_size = save(gg_target, before);
    const struct cogmaster__state_field *gg_page = field(n, "bios_page_0");
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_load(gg_target, good, size), COGMASTER_STATUS_OK);
        target_size = save(gg_target, before);
    }
    if (gg_page != NULL && size != 0u) {
        memcpy(bad, good, size);
        put_le(bad + gg_page->offset, 1u, gg_page->width);
        cogmaster__state_seal(bad, size);
        expect_refused("a GG 1 KiB state with a page", COGMASTER_STATUS_ERR_STATE_CORRUPT,
                       gg_target, size, target_size);
    }
    cogmaster_destroy(gg_target);
    cogmaster_destroy(gg_src);

    /* A 256 KiB image has 16 pages, so 15 is the edge of the mask: page 15 in
       every slot saves and loads, and each loaded window reads the bank the
       saved instance showed. */
    cogmaster *large_src = make_bios_with(COGMASTER_MACHINE_SMS2, bios_image, 262144u);
    large_src->bios.page[0] = large_src->bios.page[1] = large_src->bios.page[2] = 15u;
    n = record(large_src);
    size = save(large_src, good);
    cogmaster *large_target = make_bios_with(COGMASTER_MACHINE_SMS2, bios_image, 262144u);
    const struct cogmaster__state_field *large_page0 = field(n, "bios_page_0");
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_load(large_target, good, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster__state_size(large_target), size);
        static const uint16_t window[3] = {0x0400u, 0x4000u, 0x8000u};
        for (uint32_t slot = 0; slot < 3u; slot++) {
            CHECK_EQ_U64(large_target->bios.page[slot], 15u);
            CHECK_EQ_U64(cogmaster_peek(large_target, COGMASTER_SPACE_BUS, window[slot]),
                         bios_image[(15u << 14) | (window[slot] & 0x3FFFu)]);
        }
        /* The same state saves again at the same size and pages. */
        CHECK_EQ_U64(save(large_target, after), size);
        CHECK_EQ_U64(large_target->bios.page[0], 15u);
        CHECK_EQ_U64(large_target->bios.page[1], 15u);
        CHECK_EQ_U64(large_target->bios.page[2], 15u);
    }
    /* A resealed copy with page 0 zeroed loads bank 0, so $0400 reads the
       bank-0 byte: the loader applies the saved register. */
    if (large_page0 != NULL && size != 0u) {
        memcpy(bad, good, size);
        put_le(bad + large_page0->offset, 0u, large_page0->width);
        cogmaster__state_seal(bad, size);
        CHECK_EQ_U64(cogmaster__state_load(large_target, bad, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(large_target->bios.page[0], 0u);
        CHECK_EQ_U64(cogmaster_peek(large_target, COGMASTER_SPACE_BUS, 0x0400u),
                     bios_image[0x400]);
        CHECK(bios_image[0x400] != bios_image[(15u << 14) | (0x0400u & 0x3FFFu)]);
    }
    /* Page 16 is one past the 16-page mask: refused, and the instance keeps
       the state it had. */
    if (large_page0 != NULL && size != 0u) {
        target_size = save(large_target, before);
        memcpy(bad, good, size);
        put_le(bad + large_page0->offset, 16u, large_page0->width);
        cogmaster__state_seal(bad, size);
        expect_refused("a 256 KiB state at page 16", COGMASTER_STATUS_ERR_STATE_CORRUPT,
                       large_target, size, target_size);
    }
    cogmaster_destroy(large_target);
    cogmaster_destroy(large_src);
}

/* The keyboard matrix rides the state: the three key words of both input
   records round-trip byte-identically, and the derived ghost cache reads the
   same row masks on the loaded instance, rebuilt from the restored keys rather
   than carried in the blob. */
static void keys_round_trip(void)
{
    cogmaster *a = make(COGMASTER_MACHINE_SC3000);
    cogmaster_input in;
    memset(&in, 0, sizeof in);
    in.size = (uint32_t)sizeof in;
    /* (0,0), (1,0) and (1,8) in word 0, the minus key (3,8) in word 1 and
       (5,10) in word 2, all real cells below the reserved tail. */
    in.keys[0] = (1u << 0) | (1u << 12) | (1u << 20);
    in.keys[1] = 1u << 12;
    in.keys[2] = 1u << 6;
    CHECK_EQ_U64(cogmaster_set_input(a, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(a, NULL), COGMASTER_STATUS_OK);
    size_t size = save(a, good);
    cogmaster *b = make(COGMASTER_MACHINE_SC3000);
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
        for (size_t i = 0u; i < 3u; i++) {
            CHECK_EQ_U64(a->input.keys[i], b->input.keys[i]);
            CHECK_EQ_U64(a->pending_input.keys[i], b->pending_input.keys[i]);
        }
        CHECK_EQ_U64(b->input.keys[0], (1u << 0) | (1u << 12) | (1u << 20));
        CHECK(memcmp(a->ppi_ghost, b->ppi_ghost, sizeof a->ppi_ghost) == 0);
        /* A second load is identical: the rebuild is idempotent. */
        CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
        CHECK(memcmp(a->ppi_ghost, b->ppi_ghost, sizeof a->ppi_ghost) == 0);
    }
    cogmaster_destroy(a);
    cogmaster_destroy(b);
}

/* save, load into a fresh instance of the same profile, save again: the two
   states are equal byte for byte, on NTSC and PAL and in both regions. */
static void test_round_trip(void)
{
    round_trip_image(COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO);
    round_trip_image(COGMASTER_REGION_EXPORT, COGMASTER_TV_PAL);
    round_trip_image(COGMASTER_REGION_JAPAN, COGMASTER_TV_NTSC);
    reject_other_profile();
    bios_pages_leg();
    io_round_trip();
    keys_round_trip();
    const uint32_t machines[] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_GG,
                                 COGMASTER_MACHINE_SG1000};
    const uint32_t frames[] = {0u, 1u, 60u};
    for (size_t k = 0; k < 3u; k++) {
        for (size_t f = 0; f < 3u; f++) {
            cogmaster *a = make(machines[k]);
            run_frames(a, frames[f]);
            size_t size = save(a, good);
            cogmaster *b = make(machines[k]);
            run_frames(b, 3u);
            if (size != 0u) {
                CHECK_EQ_U64(cogmaster__state_size(b), size);
                CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
                CHECK_EQ_U64(save(b, after), size);
                CHECK(memcmp(good, after, size) == 0);
                CHECK_EQ_U64(cogmaster__state_save(a, bad, size - 1u),
                             COGMASTER_STATUS_ERR_BUFFER_TOO_SMALL);
            }
            cogmaster_destroy(a);
            cogmaster_destroy(b);
        }
    }
}

/* Every field set one step outside its bounds is refused, and the refusal
   changes nothing, for both test cards and for an image. A field the
   visitor adds later is swept with no new test code. */
/* A signed field travels the unsigned machinery: any value round-trips
   through WRITE, VALIDATE and APPLY, the bounds are signed, and the stored
   bytes are ordered like the values. */
static void i64_round_trip(void)
{
    static const int64_t values[] = {INT64_MIN, INT64_MIN + 1, -12345,        -1,       0,
                                     1,         12345,         INT64_MAX - 1, INT64_MAX};
    uint8_t bytes[8];
    uint64_t previous = 0u;
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        struct cogmaster__sio io;
        int64_t v = values[i];
        memset(&io, 0, sizeof io);
        io.mode = COGMASTER__SIO_WRITE;
        io.w = bytes;
        CHECK_EQ_U64((uint64_t)cogmaster__sio_i64(&io, "i64", &v, INT64_MIN, INT64_MAX),
                     (uint64_t)values[i]);
        CHECK_EQ_U64(io.w - bytes, 8);
        uint64_t stored = get_le(bytes, 8u);
        CHECK(i == 0u || stored > previous);
        previous = stored;
        int64_t got = 0;
        memset(&io, 0, sizeof io);
        io.mode = COGMASTER__SIO_VALIDATE;
        io.r = bytes;
        (void)cogmaster__sio_i64(&io, "i64", &got, INT64_MIN, INT64_MAX);
        CHECK_EQ_U64(io.bad, 0);
        memset(&io, 0, sizeof io);
        io.mode = COGMASTER__SIO_APPLY;
        io.r = bytes;
        CHECK_EQ_U64((uint64_t)cogmaster__sio_i64(&io, "i64", &got, INT64_MIN, INT64_MAX),
                     (uint64_t)values[i]);
        CHECK_EQ_U64((uint64_t)got, (uint64_t)values[i]);
        /* Bounds of minus ten to ten: the edges load, one past each is refused. */
        const int inside = values[i] >= -10 && values[i] <= 10;
        memset(&io, 0, sizeof io);
        io.mode = COGMASTER__SIO_VALIDATE;
        io.r = bytes;
        (void)cogmaster__sio_i64(&io, "i64", &got, -10, 10);
        CHECK_EQ_U64(io.bad, inside ? 0 : 1);
    }
    /* RECORD reports the biased bounds, ordered. */
    struct cogmaster__state_field rec;
    struct cogmaster__sio io;
    int64_t v = 0;
    memset(&io, 0, sizeof io);
    io.mode = COGMASTER__SIO_RECORD;
    io.rec = &rec;
    io.rec_cap = 1u;
    (void)cogmaster__sio_i64(&io, "i64", &v, -10, 10);
    CHECK_EQ_U64(io.rec_n, 1);
    CHECK_EQ_U64(rec.width, 8);
    CHECK(rec.min < rec.max);
}

static void test_record_sweep(void)
{
    i64_round_trip();
    const uint32_t machines[] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_GG};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *src = make(machines[k]);
        run_frames(src, 60u);
        cogmaster *target = make(machines[k]);
        run_frames(target, 5u);
        sweep(src, target, 0);
        cogmaster_destroy(src);
        cogmaster_destroy(target);
    }
    fill_images();
    const uint32_t tvs[] = {COGMASTER_TV_NTSC, COGMASTER_TV_PAL};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *src = make_with(img_loop, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO, tvs[k]);
        cogmaster__bus_out(src, 0xBFu, 6u);
        cogmaster__bus_out(src, 0xBFu, 0x80u);
        cogmaster__bus_out(src, 0xBFu, 0x50u);
        cogmaster__bus_out(src, 0xBFu, 0x81u);
        memset(src->vdp.vram, 0x55, sizeof src->vdp.vram);
        run_frames(src, 3u);
        cogmaster *target =
            make_with(img_loop, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO, tvs[k]);
        run_frames(target, 1u);
        sweep(src, target, 0);
        cogmaster_destroy(src);
        cogmaster_destroy(target);
    }
    /* A Japanese PAL test card cannot exist; a PAL export one can. */
    cogmaster *src =
        make_with(NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_EXPORT, COGMASTER_TV_PAL);
    run_frames(src, 60u);
    cogmaster *target =
        make_with(NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_EXPORT, COGMASTER_TV_PAL);
    run_frames(target, 5u);
    sweep(src, target, 0);
    cogmaster_destroy(src);
    cogmaster_destroy(target);
    /* A Japanese console carries the FM unit, whose block is swept too: every field of the chip
       that has a bound narrower than its type is refused just outside it. */
    src = make_with(NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_JAPAN, COGMASTER_TV_NTSC);
    play_fm_note(src);
    run_frames(src, 60u);
    target = make_with(NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_JAPAN, COGMASTER_TV_NTSC);
    run_frames(target, 5u);
    sweep(src, target, 1);
    CHECK_EQ_U64(src->fm_unit, 1u);
    cogmaster_destroy(src);
    cogmaster_destroy(target);
}

/* Sets the field named name in a copy of good and requires target to refuse
   it once resealed. */
static void refuse_with(const char *name, size_t n, uint64_t v, cogmaster *target, size_t size,
                        size_t target_size)
{
    const struct cogmaster__state_field *fd = field(n, name);
    if (fd == NULL) {
        return;
    }
    memcpy(bad, good, size);
    put_le(bad + fd->offset, v, fd->width);
    cogmaster__state_seal(bad, size);
    expect_refused(name, COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
}

/* Sets fields in a copy of good, each inside its own bounds; target must
   refuse the set when refused, and a fresh instance of the same image must
   load it otherwise. */
struct field_value {
    const char *name;
    uint64_t v;
};

static void load_fields(const char *what, const struct field_value *set, size_t count, int refused,
                        size_t n, cogmaster *target, size_t size, size_t target_size)
{
    memcpy(bad, good, size);
    for (size_t i = 0; i < count; i++) {
        const struct cogmaster__state_field *fd = field(n, set[i].name);
        if (fd == NULL) {
            return;
        }
        put_le(bad + fd->offset, set[i].v, fd->width);
    }
    cogmaster__state_seal(bad, size);
    if (refused) {
        expect_refused(what, COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
        return;
    }
    cogmaster *fresh = make_image(img_loop);
    if (cogmaster__state_load(fresh, bad, size) != COGMASTER_STATUS_OK) {
        fprintf(stderr, "%s: refused\n", what);
        check_failures++;
    }
    cogmaster_destroy(fresh);
}

/* CPU flags that no run can leave together: HALT, EI or LD A,I/R with a
   prefix still pending (a halted CPU so loaded never takes /INT or NMI
   again), and EI's mark with IFF1 clear. Each flag alone loads. */
static void reject_cpu_states(size_t n, cogmaster *target, size_t size, size_t target_size)
{
    const struct field_value halted_ix[] = {{"z80_halted", 1u}, {"z80_idx", 1u}};
    const struct field_value halted_iy[] = {{"z80_halted", 1u}, {"z80_idx", 2u}};
    const struct field_value ei_ix[] = {{"z80_ei", 1u}, {"z80_iff1", 1u}, {"z80_idx", 1u}};
    const struct field_value p_iy[] = {{"z80_p", 1u}, {"z80_idx", 2u}};
    const struct field_value ei_di[] = {{"z80_ei", 1u}, {"z80_iff1", 0u}};
    load_fields("halted with DD pending", halted_ix, 2u, 1, n, target, size, target_size);
    load_fields("halted with FD pending", halted_iy, 2u, 1, n, target, size, target_size);
    load_fields("EI mark with DD pending", ei_ix, 3u, 1, n, target, size, target_size);
    load_fields("LD A,I mark with FD pending", p_iy, 2u, 1, n, target, size, target_size);
    load_fields("EI mark with IFF1 clear", ei_di, 2u, 1, n, target, size, target_size);
    load_fields("halted alone", halted_ix, 1u, 0, n, target, size, target_size);
    load_fields("DD pending alone", &halted_ix[1], 1u, 0, n, target, size, target_size);
    load_fields("EI mark with IFF1 set", ei_ix, 2u, 0, n, target, size, target_size);
    load_fields("LD A,I mark alone", p_iy, 1u, 0, n, target, size, target_size);
}

/* An image's state is refused by an instance running another image, and
   when its frame deadline, ticks and beam disagree, each value inside its
   own bounds. */
static void reject_image_states(void)
{
    fill_images();
    cogmaster *src = make_image(img_loop);
    /* The hand-off leaves both interrupt gates set in its sourced table; this
       image is meant to leave them clear, so a raised /INT is refused. */
    src->vdp.reg[0] &= (uint8_t)0xEFu;
    src->vdp.reg[1] &= (uint8_t)0xDFu;
    run_frames(src, 4u);
    cogmaster__z80_step(src);
    cogmaster *target = make_image(img_loop);
    run_frames(target, 2u);
    size_t size = save(src, good);
    size_t target_size = save(target, before);
    size_t n = record(src);
    const struct cogmaster__state_field *ticks = field(n, "ticks");
    if (size == 0u || ticks == NULL) {
        cogmaster_destroy(src);
        cogmaster_destroy(target);
        return;
    }
    uint64_t t = get_le(good + ticks->offset, 8u);
    refuse_with("bus_deadline", n, 6u * TICKS_PER_FRAME, target, size, target_size);
    refuse_with("ticks", n, 4u * TICKS_PER_FRAME - 1u, target, size, target_size);
    refuse_with("ticks", n, 5u * TICKS_PER_FRAME, target, size, target_size);
    refuse_with("bus_at", n, t + 1u, target, size, target_size);
    refuse_with("bus_at", n, t - 70u, target, size, target_size);
    /* A beam one tick or one line off where bus_at puts it, inside its own
       bounds, would move the frame interrupt off the frame deadline. */
    const struct cogmaster__state_field *line = field(n, "bus_line");
    const struct cogmaster__state_field *tick = field(n, "bus_t");
    if (line != NULL && tick != NULL) {
        uint64_t l = get_le(good + line->offset, line->width);
        uint64_t x = get_le(good + tick->offset, tick->width);
        CHECK(l > 0u && l < 261u && x > 0u && x < 683u);
        refuse_with("bus_line", n, l + 1u, target, size, target_size);
        refuse_with("bus_line", n, l - 1u, target, size, target_size);
        refuse_with("bus_t", n, x + 1u, target, size, target_size);
        refuse_with("bus_t", n, x - 1u, target, size, target_size);
    }
    /* /INT must be the VDP's frame flag AND IE0; this image leaves both
       clear, so a raised /INT is refused. */
    refuse_with("z80_int_line", n, 1u, target, size, target_size);
    reject_cpu_states(n, target, size, target_size);
    cogmaster *other = make_image(img_halt);
    if (save(other, bad) == size) {
        memcpy(bad, good, size);
        expect_refused("state of another image", COGMASTER_STATUS_ERR_STATE_VERSION, other, size,
                       save(other, before));
    }
    /* The unchanged state loads. */
    CHECK_EQ_U64(cogmaster__state_load(target, good, size), COGMASTER_STATUS_OK);
    cogmaster_destroy(other);
    cogmaster_destroy(src);
    cogmaster_destroy(target);
}

/* Header corruption, a wrong length and a bad checksum are each refused and
   change nothing. */
static void test_rejects_header(void)
{
    cogmaster *src = make(COGMASTER_MACHINE_SMS2);
    run_frames(src, 60u);
    cogmaster *target = make(COGMASTER_MACHINE_SMS2);
    run_frames(target, 5u);
    size_t size = save(src, good);
    size_t target_size = save(target, before);
    size_t n = record(src);
    const struct cogmaster__state_field *magic = field(n, "magic");
    const struct cogmaster__state_field *total = field(n, "total_size");
    const struct cogmaster__state_field *header = field(n, "header_size");
    const struct cogmaster__state_field *crc = field(n, "body_crc32");
    const struct cogmaster__state_field *reserved = field(n, "reserved");
    const struct cogmaster__state_field *ticks = field(n, "ticks");
    const struct cogmaster__state_field *fm_unit = field(n, "fm_unit");
    const struct cogmaster__state_field *boot = field(n, "boot");
    const struct cogmaster__state_field *bios_crc = field(n, "bios_crc32");
    const struct cogmaster__state_field *api = field(n, "api_version");
    if (size == 0u || boot == NULL || bios_crc == NULL || magic == NULL || total == NULL ||
        header == NULL || crc == NULL || reserved == NULL || ticks == NULL || fm_unit == NULL ||
        api == NULL) {
        return;
    }
    CHECK_EQ_U64(magic->offset, 0);
    CHECK_EQ_U64(fm_unit->offset, 52);
    CHECK_EQ_U64(fm_unit->width, 1);
    CHECK_EQ_U64(boot->offset, 53);
    CHECK_EQ_U64(bios_crc->offset, 54);
    CHECK_EQ_U64(bios_crc->width, 4);
    CHECK_EQ_U64(reserved->offset, 58);

    for (uint32_t i = 0; i < 8u; i++) {
        memcpy(bad, good, size);
        bad[magic->offset + i] ^= 0x80u;
        expect_refused("magic", COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
    }
    const uint64_t off_by_one[2] = {size + 1u, size - 1u};
    for (size_t j = 0; j < 2u; j++) {
        memcpy(bad, good, size);
        put_le(bad + total->offset, off_by_one[j], total->width);
        expect_refused("total size field", COGMASTER_STATUS_ERR_STATE_VERSION, target, size,
                       target_size);
        memcpy(bad, good, size);
        expect_refused("buffer length", COGMASTER_STATUS_ERR_STATE_SIZE, target,
                       (size_t)off_by_one[j], target_size);
    }
    const uint64_t header_sizes[2] = {63u, 65u};
    for (size_t j = 0; j < 2u; j++) {
        memcpy(bad, good, size);
        put_le(bad + header->offset, header_sizes[j], header->width);
        expect_refused("header size", COGMASTER_STATUS_ERR_STATE_VERSION, target, size,
                       target_size);
    }
    /* A same-size buffer whose format byte says 17 is a version error, not
       corruption: the header-only pass runs before the checksum. */
    const struct cogmaster__state_field *format = field(n, "format_version");
    if (format != NULL) {
        memcpy(bad, good, size);
        put_le(bad + format->offset, 17u, format->width);
        expect_refused("format 17", COGMASTER_STATUS_ERR_STATE_VERSION, target, size, target_size);
    }
    memcpy(bad, good, size);
    bad[crc->offset] ^= 1u;
    expect_refused("body checksum field", COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size,
                   target_size);
    memcpy(bad, good, size);
    bad[size - 1u] ^= 1u;
    expect_refused("body byte", COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
    /* The chained CRC covers the header: a changed frame or ticks byte is
       refused with no reseal. */
    const struct cogmaster__state_field *frame = field(n, "frame");
    if (frame != NULL) {
        memcpy(bad, good, size);
        bad[frame->offset] ^= 1u;
        expect_refused("frame byte", COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
    }
    memcpy(bad, good, size);
    bad[ticks->offset] ^= 1u;
    expect_refused("ticks byte", COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
    for (uint32_t i = 0; i < 6u; i++) {
        memcpy(bad, good, size);
        bad[reserved->offset + i] = 1u;
        expect_refused("reserved byte", COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size,
                       target_size);
    }
    /* The boot mode and the BIOS CRC-32 bind a state to its firmware: a flipped byte is refused. */
    memcpy(bad, good, size);
    bad[boot->offset] ^= 1u;
    expect_refused("boot byte", COGMASTER_STATUS_ERR_STATE_VERSION, target, size, target_size);
    for (uint32_t i = 0; i < 4u; i++) {
        memcpy(bad, good, size);
        bad[bios_crc->offset + i] ^= 1u;
        expect_refused("bios crc byte", COGMASTER_STATUS_ERR_STATE_VERSION, target, size,
                       target_size);
    }
    /* The FM unit is fixed to the instance: a flipped byte is refused. */
    memcpy(bad, good, size);
    bad[fm_unit->offset] ^= 1u;
    expect_refused("fm unit byte", COGMASTER_STATUS_ERR_STATE_VERSION, target, size, target_size);
    /* Ticks one away from frame x 179,208, both inside their own bounds. */
    memcpy(bad, good, size);
    put_le(bad + ticks->offset, get_le(good + ticks->offset, 8u) + 1u, 8u);
    cogmaster__state_seal(bad, size);
    expect_refused("ticks off the frame count", COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size,
                   target_size);
    /* A state of the other machine: the format pair matches, the machine and
       the length differ, so the header pass reports a size error. */
    cogmaster *gg = make(COGMASTER_MACHINE_GG);
    run_frames(gg, 60u);
    if (save(gg, bad) == size) {
        expect_refused("other machine", COGMASTER_STATUS_ERR_STATE_SIZE, target, size, target_size);
    }
    cogmaster_destroy(gg);

    reject_image_states();
    reject_other_fm();

    /* The accepted controls, last because they change the target: the
       unmodified state loads, and one whose only difference is the
       informational api_version loads too. */
    CHECK_EQ_U64(cogmaster__state_load(target, good, size), COGMASTER_STATUS_OK);
    memcpy(bad, good, size);
    put_le(bad + api->offset, 14u, api->width);
    cogmaster__state_seal(bad, size);
    CHECK_EQ_U64(cogmaster__state_load(target, bad, size), COGMASTER_STATUS_OK);

    CHECK_EQ_U64(cogmaster__state_load(target, NULL, size), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster__state_load(NULL, good, size), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster__state_save(NULL, bad, size), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster__state_save(target, NULL, size), COGMASTER_STATUS_ERR_ARGUMENT);

    /* Before a load there is no state to save or to load into. */
    cogmaster_config cfg = make_config();
    cogmaster *empty = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &empty), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster__state_size(empty), 0);
    CHECK_EQ_U64(cogmaster__state_record(empty, fields, MAX_FIELDS), 0);
    CHECK_EQ_U64(cogmaster__state_save(empty, bad, BUF), COGMASTER_STATUS_ERR_NO_CONTENT);
    CHECK_EQ_U64(cogmaster__state_load(empty, good, size), COGMASTER_STATUS_ERR_NO_CONTENT);
    cogmaster_destroy(empty);
    cogmaster_destroy(src);
    cogmaster_destroy(target);
}

/* After 60 frames the header's frame field reads 60 and its ticks field
   60 x 179,208. */
static void test_frame_counter(void)
{
    const uint32_t machines[] = {COGMASTER_MACHINE_SMS2, COGMASTER_MACHINE_GG};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *m = make(machines[k]);
        run_frames(m, 60u);
        size_t size = save(m, good);
        size_t n = record(m);
        const struct cogmaster__state_field *frame = field(n, "frame");
        const struct cogmaster__state_field *ticks = field(n, "ticks");
        if (size != 0u && frame != NULL && ticks != NULL) {
            CHECK_EQ_U64(frame->width, 8);
            CHECK_EQ_U64(ticks->width, 8);
            CHECK_EQ_U64(get_le(good + frame->offset, 8u), 60);
            CHECK_EQ_U64(get_le(good + ticks->offset, 8u), 60u * TICKS_PER_FRAME);
            CHECK_EQ_U64(get_le(good + ticks->offset, 8u), 10752480u);
        }
        cogmaster_destroy(m);
    }
}

static cogmaster_fault fault_of(const cogmaster *m)
{
    cogmaster_fault f;
    memset(&f, 0, sizeof f);
    f.size = (uint32_t)sizeof f;
    CHECK_EQ_U64(cogmaster_get_fault(m, &f), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(f.size, sizeof f);
    return f;
}

/* A fault with every field set, distinct per seed. */
static struct cogmaster__fault sample_fault(uint32_t seed)
{
    struct cogmaster__fault f;
    memset(&f, 0, sizeof f);
    f.frame = 7u + seed;
    f.line = 100u + seed;
    f.dot = 200u + seed;
    f.pc = (uint16_t)(0x1234u + seed);
    f.addr = (uint16_t)(0xBEEFu + seed);
    f.opcode = (uint8_t)(0xEDu + seed);
    f.width = (uint8_t)(1u + seed);
    f.device = (uint8_t)(3u + seed);
    f.kind = (uint8_t)(5u + seed);
    return f;
}

static void expect_fault(const cogmaster *m, const struct cogmaster__fault *want)
{
    cogmaster_fault f = fault_of(m);
    CHECK_EQ_U64(f.present, 1);
    CHECK_EQ_U64(f.frame, want->frame);
    CHECK_EQ_U64(f.line, want->line);
    CHECK_EQ_U64(f.dot, want->dot);
    CHECK_EQ_HEX(f.pc, want->pc);
    CHECK_EQ_HEX(f.addr, want->addr);
    CHECK_EQ_HEX(f.opcode, want->opcode);
    CHECK_EQ_U64(f.width, want->width);
    CHECK_EQ_U64(f.device, want->device);
    CHECK_EQ_U64(f.kind, want->kind);
}

/* The size-tag rule for the fault struct on m: below its size the struct is
   left alone; at any larger size only its own bytes are written. */
static void check_fault_tags(const cogmaster *m)
{
    const uint32_t small[] = {0u, (uint32_t)sizeof(cogmaster_fault) - 1u};
    for (size_t i = 0; i < 2u; i++) {
        memset(tag_buf, POISON, TAG_BUF);
        memcpy(tag_buf, &small[i], sizeof small[i]);
        memcpy(tag_before, tag_buf, TAG_BUF);
        CHECK_EQ_U64(cogmaster_get_fault(m, (cogmaster_fault *)(void *)tag_buf),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE);
        CHECK(memcmp(tag_before, tag_buf, TAG_BUF) == 0);
    }
    const uint32_t big[] = {(uint32_t)sizeof(cogmaster_fault) + 8u, TAG_BUF};
    for (size_t i = 0; i < 2u; i++) {
        memset(tag_buf, POISON, TAG_BUF);
        memcpy(tag_buf, &big[i], sizeof big[i]);
        CHECK_EQ_U64(cogmaster_get_fault(m, (cogmaster_fault *)(void *)tag_buf),
                     COGMASTER_STATUS_OK);
        cogmaster_fault f;
        memcpy(&f, tag_buf, sizeof f);
        CHECK_EQ_U64(f.size, big[i]);
        CHECK_EQ_U64(f.present, 0);
        uint32_t touched = 0;
        for (size_t k = sizeof f; k < TAG_BUF; k++) {
            if (tag_buf[k] != POISON) {
                touched++;
            }
        }
        CHECK_EQ_U64(touched, 0);
    }
}

/* No fault after create or after load, and the size-tag rule holds. */
static void test_fault_empty(void)
{
    cogmaster_config cfg = make_config();
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(fault_of(m).present, 0);
    cogmaster_destroy(m);

    m = make(COGMASTER_MACHINE_GG);
    run_frames(m, 3u);
    cogmaster_fault f = fault_of(m);
    CHECK_EQ_U64(f.present, 0);
    CHECK_EQ_U64(f.frame, 0);
    CHECK_EQ_U64(f.pc, 0);
    check_fault_tags(m);
    cogmaster_fault out;
    memset(&out, 0, sizeof out);
    out.size = (uint32_t)sizeof out;
    CHECK_EQ_U64(cogmaster_get_fault(NULL, &out), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_get_fault(m, NULL), COGMASTER_STATUS_ERR_ARGUMENT);
    cogmaster_destroy(m);
}

/* Only the first fault since load or reset is kept. */
static void test_fault_first_wins(void)
{
    cogmaster *m = make(COGMASTER_MACHINE_SMS2);
    struct cogmaster__fault first = sample_fault(0u);
    struct cogmaster__fault second = sample_fault(1u);
    cogmaster__fault_record(m, &first);
    cogmaster__fault_record(m, &second);
    expect_fault(m, &first);
    cogmaster_destroy(m);
}

/* Both reset kinds clear the fault and return frame and ticks to zero; the
   card keeps running afterwards. */
static void test_fault_reset_clears(void)
{
    const uint32_t kinds[] = {COGMASTER_RESET_SOFT, COGMASTER_RESET_POWER};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *m = make(COGMASTER_MACHINE_SMS2);
        run_frames(m, 10u);
        struct cogmaster__fault f = sample_fault(0u);
        cogmaster__fault_record(m, &f);
        CHECK_EQ_U64(cogmaster_reset(m, kinds[k]), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(fault_of(m).present, 0);
        size_t size = save(m, good);
        size_t n = record(m);
        const struct cogmaster__state_field *frame = field(n, "frame");
        const struct cogmaster__state_field *ticks = field(n, "ticks");
        if (size != 0u && frame != NULL && ticks != NULL) {
            CHECK_EQ_U64(get_le(good + frame->offset, 8u), 0);
            CHECK_EQ_U64(get_le(good + ticks->offset, 8u), 0);
        }
        /* A fault after the reset is recorded again. */
        struct cogmaster__fault g = sample_fault(2u);
        cogmaster__fault_record(m, &g);
        expect_fault(m, &g);
        run_frames(m, 1u);
        if (save(m, good) != 0u && frame != NULL) {
            CHECK_EQ_U64(get_le(good + frame->offset, 8u), 1);
        }
        cogmaster_destroy(m);
    }
}

/* A recorded fault survives save and load into another instance, and a
   state without one clears the target's. */
static void test_fault_state_round_trip(void)
{
    cogmaster *a = make(COGMASTER_MACHINE_GG);
    run_frames(a, 4u);
    /* A record the core can produce: the $ED opcode's width-8 CPU fault, stamped
       at the saved frame (the instance has run 4 frames). */
    struct cogmaster__fault f = sample_fault(0u);
    f.frame = a->frame;
    f.width = 8u;
    f.device = COGMASTER__DEVICE_CPU;
    f.kind = COGMASTER__FAULT_ED_UNDEFINED;
    cogmaster__fault_record(a, &f);
    cogmaster *b = make(COGMASTER_MACHINE_GG);
    size_t size = save(a, good);
    size_t n = record(a);
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
        expect_fault(b, &f);
        CHECK_EQ_U64(save(b, after), size);
        CHECK(memcmp(good, after, size) == 0);
        /* The legacy overflow record (width 1, the RAM device, a frame past the
           saved one) is refused even when resealed, and changes nothing. */
        const struct cogmaster__state_field *width = field(n, "fault_width");
        const struct cogmaster__state_field *device = field(n, "fault_device");
        const struct cogmaster__state_field *kind = field(n, "fault_kind");
        const struct cogmaster__state_field *fframe = field(n, "fault_frame");
        if (width != NULL && device != NULL && kind != NULL && fframe != NULL) {
            memcpy(bad, good, size);
            put_le(bad + width->offset, 1u, width->width);
            put_le(bad + device->offset, COGMASTER__DEVICE_RAM, device->width);
            put_le(bad + kind->offset, COGMASTER__FAULT_ED_UNDEFINED, kind->width);
            put_le(bad + fframe->offset, get_le(good + fframe->offset, fframe->width) + 1u,
                   fframe->width);
            cogmaster__state_seal(bad, size);
            CHECK_EQ_U64(save(b, before), size);
            CHECK_EQ_U64(cogmaster__state_load(b, bad, size), COGMASTER_STATUS_ERR_STATE_CORRUPT);
            CHECK_EQ_U64(save(b, after), size);
            CHECK(memcmp(before, after, size) == 0);
        }
    }
    cogmaster *clean = make(COGMASTER_MACHINE_GG);
    size = save(clean, good);
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(fault_of(b).present, 0);
        /* A fault field set while no fault is present is refused, though the
           value is inside the field's own bounds. */
        size_t nn = record(clean);
        const struct cogmaster__state_field *line = field(nn, "fault_line");
        if (line != NULL) {
            memcpy(bad, good, size);
            put_le(bad + line->offset, 5u, line->width);
            cogmaster__state_seal(bad, size);
            CHECK_EQ_U64(cogmaster__state_load(b, bad, size), COGMASTER_STATUS_ERR_STATE_CORRUPT);
        }
    }
    cogmaster_destroy(a);
    cogmaster_destroy(b);
    cogmaster_destroy(clean);
}

/* The seven recordable (device, kind) fault pairs load with width 8 and a
   frame at or before the saved one; another pair, a width other than 8 and a
   frame past the saved one are refused, and an equal frame is accepted. */
static void test_fault_table(void)
{
    static const struct {
        uint8_t device, kind;
    } pairs[] = {
        {COGMASTER__DEVICE_CPU, COGMASTER__FAULT_ED_UNDEFINED},
        {COGMASTER__DEVICE_CART, COGMASTER__FAULT_UNMAPPED_WRITE},
        {COGMASTER__DEVICE_RAM, COGMASTER__FAULT_UNMAPPED_WRITE},
        {COGMASTER__DEVICE_RAM, COGMASTER__FAULT_UNMAPPED_READ},
        {COGMASTER__DEVICE_CART, COGMASTER__FAULT_UNMAPPED_READ},
        {COGMASTER__DEVICE_MAPPER, COGMASTER__FAULT_MAPPER_RANGE},
        {COGMASTER_FAULT_DEVICE_VDP, COGMASTER_FAULT_KIND_UNSUPPORTED_VIDEO_MODE},
    };
    cogmaster *src = make(COGMASTER_MACHINE_SMS2);
    run_frames(src, 4u);
    cogmaster *target = make(COGMASTER_MACHINE_SMS2);
    run_frames(target, 1u);
    size_t size = save(src, good);
    size_t target_size = save(target, before);
    size_t n = record(src);
    const struct cogmaster__state_field *present = field(n, "fault_present");
    const struct cogmaster__state_field *width = field(n, "fault_width");
    const struct cogmaster__state_field *device = field(n, "fault_device");
    const struct cogmaster__state_field *kind = field(n, "fault_kind");
    const struct cogmaster__state_field *fframe = field(n, "fault_frame");
    const struct cogmaster__state_field *frame = field(n, "frame");
    if (size == 0u || target_size == 0u || present == NULL || width == NULL || device == NULL ||
        kind == NULL || fframe == NULL || frame == NULL) {
        cogmaster_destroy(src);
        cogmaster_destroy(target);
        return;
    }
    uint64_t saved_frame = get_le(good + frame->offset, frame->width);
    CHECK(saved_frame > 0u);
    /* Refusals run first, against the unchanged target: a pair the core can
       never record, widths 7 and 9, and a fault frame one past the saved one. */
    static const struct {
        uint64_t width, frame_extra, device, kind;
        const char *what;
    } refused[] = {
        {8u, 0u, COGMASTER__DEVICE_CART, COGMASTER__FAULT_MAPPER_RANGE, "outside pair"},
        {7u, 0u, COGMASTER__DEVICE_CPU, COGMASTER__FAULT_ED_UNDEFINED, "width 7"},
        {9u, 0u, COGMASTER__DEVICE_CPU, COGMASTER__FAULT_ED_UNDEFINED, "width 9"},
        {8u, 1u, COGMASTER__DEVICE_CPU, COGMASTER__FAULT_ED_UNDEFINED, "frame past"},
    };
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) {
        memcpy(bad, good, size);
        put_le(bad + present->offset, 1u, present->width);
        put_le(bad + width->offset, refused[i].width, width->width);
        put_le(bad + fframe->offset, saved_frame + refused[i].frame_extra, fframe->width);
        put_le(bad + device->offset, refused[i].device, device->width);
        put_le(bad + kind->offset, refused[i].kind, kind->width);
        cogmaster__state_seal(bad, size);
        expect_refused(refused[i].what, COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size,
                       target_size);
    }
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
        memcpy(bad, good, size);
        put_le(bad + present->offset, 1u, present->width);
        put_le(bad + width->offset, 8u, width->width);
        put_le(bad + fframe->offset, saved_frame, fframe->width);
        put_le(bad + device->offset, pairs[i].device, device->width);
        put_le(bad + kind->offset, pairs[i].kind, kind->width);
        cogmaster__state_seal(bad, size);
        CHECK_EQ_U64(cogmaster__state_load(target, bad, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(target->fault_present, 1u);
        CHECK_EQ_U64(target->fault.width, 8u);
        CHECK_EQ_U64(target->fault.frame, saved_frame);
        CHECK_EQ_U64(target->fault.device, pairs[i].device);
        CHECK_EQ_U64(target->fault.kind, pairs[i].kind);
    }
    cogmaster_destroy(src);
    cogmaster_destroy(target);
}

/* The loaded instance's saved bytes and field equal the snapshot taken by
   take_snapshot. */
static size_t snapshot_size;

static void take_snapshot(const cogmaster *m)
{
    snapshot_size = save(m, before);
    memcpy(pixels, m->field, sizeof pixels);
}

static void expect_unchanged(const char *what, cogmaster_status got, cogmaster_status want,
                             const cogmaster *m)
{
    if (got != want) {
        fprintf(stderr, "%s: status %lu, expected %lu\n", what, (unsigned long)got,
                (unsigned long)want);
        check_failures++;
    }
    if (save(m, after) != snapshot_size || memcmp(before, after, snapshot_size) != 0 ||
        memcmp(pixels, m->field, sizeof pixels) != 0) {
        fprintf(stderr, "%s: the instance changed\n", what);
        check_failures++;
    }
}

/* Before a load the whole instance is compared. */
static void expect_untouched(const char *what, cogmaster_status got, cogmaster_status want,
                             const cogmaster *m)
{
    if (got != want) {
        fprintf(stderr, "%s: status %lu, expected %lu\n", what, (unsigned long)got,
                (unsigned long)want);
        check_failures++;
    }
    if (memcmp(snapshot, m, sizeof snapshot) != 0) {
        fprintf(stderr, "%s: the instance changed\n", what);
        check_failures++;
    }
}

static void *null_alloc(void *user, size_t size)
{
    (void)user;
    (void)size;
    return NULL;
}

/* Every error a public call returns leaves the instance as it was. */
static void test_error_changes_nothing(void)
{
    cogmaster *m = make(COGMASTER_MACHINE_SMS2);
    run_frames(m, 7u);
    struct cogmaster__fault f = sample_fault(0u);
    cogmaster__fault_record(m, &f);
    take_snapshot(m);

    /* create: every refusal leaves *out and the other instance alone. */
    cogmaster_config cfg = make_config();
    cogmaster *out = m;
    expect_unchanged("create without config", cogmaster_create(NULL, &out),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("create without out", cogmaster_create(&cfg, NULL),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    cfg.size = 0u;
    expect_unchanged("create with size 0", cogmaster_create(&cfg, &out),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE, m);
    cfg = make_config();
    cfg.allocator.alloc = NULL;
    expect_unchanged("create without alloc", cogmaster_create(&cfg, &out),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    cfg.allocator.alloc = null_alloc;
    expect_unchanged("create out of memory", cogmaster_create(&cfg, &out),
                     COGMASTER_STATUS_ERR_NO_MEMORY, m);
    CHECK(out == m);

    /* load */
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = COGMASTER_MACHINE_GG;
    expect_unchanged("load without instance", cogmaster_load(NULL, &media),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("load without media", cogmaster_load(m, NULL), COGMASTER_STATUS_ERR_ARGUMENT,
                     m);
    media.size = 0u;
    expect_unchanged("load with size 0", cogmaster_load(m, &media),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE, m);
    media.size = (uint32_t)sizeof media;
    static const uint8_t image[1] = {0};
    media.image = image;
    media.image_size = 1u;
    expect_unchanged("load a 1-byte image", cogmaster_load(m, &media),
                     COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE, m);
    media.image = NULL;
    expect_unchanged("load a size without an image", cogmaster_load(m, &media),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    media.image = NULL;
    media.image_size = 0u;
    media.machine = 6u;
    expect_unchanged("load another machine", cogmaster_load(m, &media),
                     COGMASTER_STATUS_ERR_PROFILE_REJECTED, m);

    /* reset */
    expect_unchanged("reset without instance", cogmaster_reset(NULL, COGMASTER_RESET_SOFT),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("reset kind 2", cogmaster_reset(m, 2u), COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("reset kind max", cogmaster_reset(m, 0xFFFFFFFFu),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);

    /* run_frame */
    cogmaster_run_result result;
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    expect_unchanged("run_frame without instance", cogmaster_run_frame(NULL, &result),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    result.size = 0u;
    expect_unchanged("run_frame with size 0", cogmaster_run_frame(m, &result),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE, m);

    /* get_frame */
    cogmaster_frame io;
    memset(&io, 0, sizeof io);
    io.size = (uint32_t)sizeof io;
    io.pitch_bytes = 512u;
    static uint16_t sink[256u * 240u];
    io.pixels = sink;
    expect_unchanged("get_frame without instance", cogmaster_get_frame(NULL, &io),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("get_frame without request", cogmaster_get_frame(m, NULL),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    io.size = 0u;
    expect_unchanged("get_frame with size 0", cogmaster_get_frame(m, &io),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE, m);
    io.size = (uint32_t)sizeof io;
    io.flags = 2u;
    expect_unchanged("get_frame unknown flag", cogmaster_get_frame(m, &io),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    io.flags = 0u;
    io.pixels = NULL;
    expect_unchanged("get_frame without pixels", cogmaster_get_frame(m, &io),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    io.pixels = sink;
    io.pitch_bytes = 65537u;
    expect_unchanged("get_frame pitch too wide", cogmaster_get_frame(m, &io),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    io.pitch_bytes = 511u;
    expect_unchanged("get_frame pitch short", cogmaster_get_frame(m, &io),
                     COGMASTER_STATUS_ERR_BUFFER_TOO_SMALL, m);

    /* get_info, get_fault, get_versions */
    cogmaster_info info;
    memset(&info, 0, sizeof info);
    expect_unchanged("get_info without instance", cogmaster_get_info(NULL, &info),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("get_info without out", cogmaster_get_info(m, NULL),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("get_info with size 0", cogmaster_get_info(m, &info),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE, m);
    cogmaster_fault fault;
    memset(&fault, 0, sizeof fault);
    expect_unchanged("get_fault without instance", cogmaster_get_fault(NULL, &fault),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("get_fault without out", cogmaster_get_fault(m, NULL),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("get_fault with size 0", cogmaster_get_fault(m, &fault),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE, m);
    cogmaster_versions versions;
    memset(&versions, 0, sizeof versions);
    expect_unchanged("get_versions without out", cogmaster_get_versions(NULL),
                     COGMASTER_STATUS_ERR_ARGUMENT, m);
    expect_unchanged("get_versions with size 0", cogmaster_get_versions(&versions),
                     COGMASTER_STATUS_ERR_STRUCT_SIZE, m);
    cogmaster_destroy(m);

    /* Before a load: the calls that need content refuse it and change no
       byte of the instance. */
    cfg = make_config();
    cogmaster *e = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &e), COGMASTER_STATUS_OK);
    memcpy(snapshot, e, sizeof snapshot);
    result.size = (uint32_t)sizeof result;
    expect_untouched("run_frame before load", cogmaster_run_frame(e, &result),
                     COGMASTER_STATUS_ERR_NO_CONTENT, e);
    io.pitch_bytes = 512u;
    expect_untouched("get_frame before load", cogmaster_get_frame(e, &io),
                     COGMASTER_STATUS_ERR_NO_CONTENT, e);
    info.size = (uint32_t)sizeof info;
    expect_untouched("get_info before load", cogmaster_get_info(e, &info),
                     COGMASTER_STATUS_ERR_NO_CONTENT, e);
    expect_untouched("reset before load", cogmaster_reset(e, COGMASTER_RESET_POWER),
                     COGMASTER_STATUS_ERR_NO_CONTENT, e);
    media.machine = 6u;
    expect_untouched("load another machine before load", cogmaster_load(e, &media),
                     COGMASTER_STATUS_ERR_PROFILE_REJECTED, e);
    cogmaster_destroy(e);
}

/* A Master System instance running the 1 KiB image with Graphics I selected and the display on
   (R0 is cleared and R1 is $40, overriding the fast-boot hand-off's sourced table: SMS-VDP
   section 2.5), run to the middle of a line. The first SAT entry ends the sprite list, so each
   line's scan finds no sprite and the sprite fields stay as a test sets them between runs. */
static cogmaster *legacy_instance(void)
{
    fill_images();
    cogmaster *m = make_image(img_loop);
    /* The fast-boot hand-off leaves the sourced BIOS table (mode nibble 10 and
       table bases at $FF), so select Graphics I and the reset table bases:
       R0 = 0, R5 = 0, R6 = 0, then R1 = $40. R2 keeps the hand-off $FF: the
       name table is never read because that VRAM is zero. */
    cogmaster__bus_out(m, 0xBFu, 0x00u);
    cogmaster__bus_out(m, 0xBFu, 0x80u);
    cogmaster__bus_out(m, 0xBFu, 0x00u);
    cogmaster__bus_out(m, 0xBFu, 0x85u);
    cogmaster__bus_out(m, 0xBFu, 0x00u);
    cogmaster__bus_out(m, 0xBFu, 0x86u);
    cogmaster__bus_out(m, 0xBFu, 0x40u);
    cogmaster__bus_out(m, 0xBFu, 0x81u);
    m->vdp.vram[0] = 0xD0u;
    run_frames(m, 3u);
    for (uint32_t i = 0; i < 1000u; i++) {
        cogmaster__z80_step(m);
    }
    CHECK_EQ_U64(m->vdp.display, 1u);
    CHECK_EQ_U64(cogmaster__vdp_class(m), COGMASTER__VDP_LEGACY);
    CHECK_EQ_U64(fault_of(m).present, 0u);
    return m;
}

/* The sprite fields as a Graphics I or II scan with a fifth match leaves them: four selected
   slots, the fifth match's SAT index plus 1 in sprite_overflow and six SAT reads, nothing
   latched for the status read. Rows run to 15 with 16x16 sprites and to 6 with 8x8 ones; every
   colour byte has the early clock bit and a colour. */
static void set_legacy_slots(cogmaster *m, uint8_t size)
{
    struct cogmaster__vdp *v = &m->vdp;
    v->sprite_legacy = 1u;
    v->sprite_size = size;
    v->sprite_count = 4u;
    v->sprite_scanned = 6u;
    v->sprite_overflow = 6u;
    v->fifth_index = 31u;
    v->status = (uint8_t)(v->status & ~0x40u);
    for (uint32_t i = 0u; i < 4u; i++) {
        v->sprite[i].x = (uint8_t)(40u * i + 7u);
        v->sprite[i].tile = (uint8_t)(0x10u + 4u * i);
        v->sprite[i].row = (uint8_t)((size != 0u ? 5u : 2u) * i);
        v->sprite[i].attr = (uint8_t)(0x80u | (6u + i));
    }
}

/* Saves a, loads the bytes into a fresh instance of the same image and saves again: the two
   buffers are equal. A status read of each then returns the same byte with expect_low in bits 4
   to 0 (the latched fifth sprite's index while bit 6 is set, otherwise the last entry the scan
   visited: SMS-VDP section 7) and resets the index; a second read reports expect_second, the
   scan's low bits alone, and two more frames of each leave the saved bytes equal. */
static void legacy_round_trip(const char *what, cogmaster *a, uint8_t expect_low,
                              uint8_t expect_second)
{
    size_t size = save(a, good);
    cogmaster *b = make_image(img_loop);
    run_frames(b, 1u);
    if (size != 0u) {
        CHECK_EQ_U64(cogmaster__state_size(b), size);
        CHECK_EQ_U64(cogmaster__state_load(b, good, size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(save(b, after), size);
        if (memcmp(good, after, size) != 0) {
            fprintf(stderr, "%s: the loaded state saves other bytes\n", what);
            check_failures++;
        }
        /* Equal saved bytes also hold when a field is in neither state, so the instances are
           compared as well: the loaded one took every sprite field. */
        if (memcmp(a->vdp.sprite, b->vdp.sprite, sizeof a->vdp.sprite) != 0 ||
            a->vdp.sprite_count != b->vdp.sprite_count ||
            a->vdp.sprite_scanned != b->vdp.sprite_scanned ||
            a->vdp.sprite_overflow != b->vdp.sprite_overflow ||
            a->vdp.sprite_legacy != b->vdp.sprite_legacy ||
            a->vdp.sprite_size != b->vdp.sprite_size || a->vdp.fifth_index != b->vdp.fifth_index) {
            fprintf(stderr, "%s: the loaded instance holds other sprite fields\n", what);
            check_failures++;
        }
        uint8_t read_a = cogmaster__bus_in(a, 0xBFu);
        uint8_t read_b = cogmaster__bus_in(b, 0xBFu);
        CHECK_EQ_U64(read_a, read_b);
        CHECK_EQ_U64(read_a & 0x1Fu, expect_low);
        CHECK_EQ_U64(a->vdp.fifth_index, 31u);
        CHECK_EQ_U64(b->vdp.fifth_index, 31u);
        CHECK_EQ_U64(cogmaster__bus_in(a, 0xBFu) & 0x5Fu, expect_second);
        run_frames(a, 2u);
        run_frames(b, 2u);
        CHECK_EQ_U64(save(a, good), size);
        CHECK_EQ_U64(save(b, after), size);
        if (memcmp(good, after, size) != 0) {
            fprintf(stderr, "%s: two frames after the load the instances differ\n", what);
            check_failures++;
        }
    }
    cogmaster_destroy(b);
}

/* A Graphics I instance whose sprite scan fills the slots, saved in the middle of an active line.
   The attribute table (R5 is 0, so it is at the start of video memory) holds six groups of four
   16x16 magnified sprites, group g from line 32 g, so every line of the picture matches exactly
   four entries and none a fifth. Every colour byte has bits 6 to 4 set, which the chip ignores
   and a game may write; the scan keeps only the early clock and the colour. */
static cogmaster *legacy_sprite_instance(void)
{
    cogmaster *m = legacy_instance();
    struct cogmaster__vdp *v = &m->vdp;
    for (uint32_t i = 0u; i < 24u; i++) {
        v->vram[4u * i] = (uint8_t)(32u * (i / 4u) - 1u);
        v->vram[4u * i + 1u] = (uint8_t)(20u * i + 7u);
        v->vram[4u * i + 2u] = (uint8_t)(0x10u + 4u * i);
        v->vram[4u * i + 3u] = (uint8_t)(0x70u | ((i & 1u) != 0u ? 0x80u : 0u) | (1u + (i & 7u)));
    }
    v->vram[96] = 0xD0u;
    cogmaster__bus_out(m, 0xBFu, 0x43u);
    cogmaster__bus_out(m, 0xBFu, 0x81u);
    run_frames(m, 2u);
    for (uint32_t i = 0u; i < 20000u && (m->bus.line < 20u || m->bus.line >= 150u); i++) {
        cogmaster__z80_step(m);
    }
    CHECK(m->bus.line >= 20u && m->bus.line < 150u);
    CHECK_EQ_U64(cogmaster__vdp_class(m), COGMASTER__VDP_LEGACY);
    CHECK_EQ_U64(fault_of(m).present, 0u);
    CHECK_EQ_U64(v->sprite_legacy, 1u);
    CHECK_EQ_U64(v->sprite_size, 1u);
    CHECK_EQ_U64(v->sprite_zoom, 1u);
    CHECK_EQ_U64(v->sprite_count, 4u);
    CHECK_EQ_U64(v->sprite_overflow, 0u);
    for (uint32_t i = 0u; i < 4u; i++) {
        CHECK((v->vram[4u * (4u * (v->sprite_line / 32u) + i) + 3u] & 0x70u) == 0x70u);
        CHECK_EQ_U64(v->sprite[i].attr & 0x70u, 0u);
        CHECK(v->sprite[i].attr != 0u);
    }
    return m;
}

/* A state taken in Graphics I saves and reloads byte for byte: with no sprite selected and no
   overflow, with four slots filled by the scan from a table whose colour bytes have bits 6 to 4 set
   (the scan clears them, so the state loads), with four selected 16x16 slots and a fifth match,
   and with a fifth sprite latched for the status read, so every field a legacy scan writes is in
   the record. */
static void test_legacy_roundtrip(void)
{
    cogmaster *a = legacy_instance();
    CHECK_EQ_U64(a->vdp.sprite_count, 0u);
    CHECK_EQ_U64(a->vdp.sprite_overflow, 0u);
    legacy_round_trip("a Graphics I picture without sprites", a, 0x00u, 0x00u);
    cogmaster_destroy(a);

    a = legacy_sprite_instance();
    legacy_round_trip("a Graphics I picture with scanned sprites", a, 24u, 24u);
    cogmaster_destroy(a);

    a = legacy_instance();
    set_legacy_slots(a, 1u);
    legacy_round_trip("four 16x16 slots and a fifth match", a, 5u, 5u);
    cogmaster_destroy(a);

    a = legacy_instance();
    set_legacy_slots(a, 0u);
    a->vdp.status = (uint8_t)(a->vdp.status | 0x40u);
    a->vdp.fifth_index = 4u;
    legacy_round_trip("a latched fifth sprite", a, 4u, 5u);
    cogmaster_destroy(a);
}

/* The same fields as a mode 4 scan with an overflow leaves them: eight slots of rows 0 to 7, no
   colour byte, a ninth Y match. */
static void set_mode4_slots(cogmaster *m)
{
    struct cogmaster__vdp *v = &m->vdp;
    v->sprite_legacy = 0u;
    v->sprite_size = 0u;
    v->sprite_count = 8u;
    v->sprite_scanned = 9u;
    v->sprite_overflow = 1u;
    v->fifth_index = 31u;
    for (uint32_t i = 0u; i < 8u; i++) {
        v->sprite[i].x = (uint8_t)(20u * i);
        v->sprite[i].tile = (uint8_t)(2u * i);
        v->sprite[i].row = (uint8_t)i;
        v->sprite[i].attr = 0u;
    }
}

/* A field to set in a copy of the saved bytes. The sprite slots repeat their field names, so nth
   is the slot, from 0. */
struct patch {
    const char *name;
    size_t nth;
    uint64_t v;
};

struct bounds_case {
    const char *what;
    int refused;
    size_t count;
    struct patch set[4];
};

static const struct cogmaster__state_field *nth_field(size_t n, const char *name, size_t nth)
{
    for (size_t i = 0; i < n; i++) {
        if (strcmp(fields[i].name, name) == 0 && nth-- == 0u) {
            return &fields[i];
        }
    }
    fprintf(stderr, "no state field named %s\n", name);
    check_failures++;
    return NULL;
}

/* Sets the patched fields in a copy of good, each inside its own bounds or not as the case says,
   and requires target to refuse the bytes with nothing changed, or a fresh instance of the same
   image to load them. */
static void load_patched(const char *what, const struct patch *set, size_t count, int refused,
                         size_t n, cogmaster *target, size_t size, size_t target_size)
{
    memcpy(bad, good, size);
    for (size_t i = 0; i < count; i++) {
        const struct cogmaster__state_field *fd = nth_field(n, set[i].name, set[i].nth);
        if (fd == NULL) {
            return;
        }
        put_le(bad + fd->offset, set[i].v, fd->width);
    }
    cogmaster__state_seal(bad, size);
    if (refused) {
        expect_refused(what, COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
        return;
    }
    cogmaster *fresh = make_image(img_loop);
    if (cogmaster__state_load(fresh, bad, size) != COGMASTER_STATUS_OK) {
        fprintf(stderr, "%s: refused\n", what);
        check_failures++;
    }
    cogmaster_destroy(fresh);
}

static void run_bounds_cases(const struct bounds_case *cases_in, size_t count, size_t n,
                             cogmaster *target, size_t size, size_t target_size)
{
    for (size_t i = 0; i < count; i++) {
        const struct bounds_case *c = &cases_in[i];
        load_patched(c->what, c->set, c->count, c->refused, n, target, size, target_size);
    }
}

/* Each case changes the base state: Graphics I or II with 8x8 sprites, four selected slots of
   rows 0, 2, 4 and 6 with the early clock bit and a colour, a fifth match at SAT index 5 after
   six SAT reads, nothing latched and bit 6 clear. A refused case breaks one rule of what a scan
   of the class can leave, and its neighbour on the allowed side loads. */
static const struct bounds_case legacy_cases[] = {
    {"row 16 with 16x16 sprites", 1, 2, {{"sprite_size", 0u, 1u}, {"sprite_row", 0u, 16u}}},
    {"row 8 with 8x8 sprites", 1, 1, {{"sprite_row", 0u, 8u}}},
    {"row 8 in the last selected slot with 8x8 sprites", 1, 1, {{"sprite_row", 3u, 8u}}},
    {"five selected slots", 1, 2, {{"sprite_count", 0u, 5u}, {"sprite_overflow", 0u, 0u}}},
    {"colour byte with bit 4 set", 1, 1, {{"sprite_attr", 0u, 0x10u}}},
    {"colour byte with bit 6 set in the last selected slot", 1, 1, {{"sprite_attr", 3u, 0x40u}}},
    {"colour byte above 0x8F", 1, 1, {{"sprite_attr", 0u, 0x90u}}},
    {"fifth match with three selected slots", 1, 1, {{"sprite_count", 0u, 3u}}},
    {"fifth match after four SAT reads", 1, 1, {{"sprite_scanned", 0u, 4u}}},
    {"fifth match before the last SAT read",
     1,
     3,
     {{"sprite_count", 0u, 4u}, {"sprite_overflow", 0u, 5u}, {"sprite_scanned", 0u, 6u}}},
    {"fifth match above 32", 1, 1, {{"sprite_overflow", 0u, 33u}}},
    {"33 SAT reads", 1, 2, {{"sprite_scanned", 0u, 33u}, {"sprite_overflow", 0u, 0u}}},
    {"fifth index 32", 1, 1, {{"vdp_fifth_index", 0u, 32u}}},
    {"fifth index 30 with bit 6 clear", 1, 1, {{"vdp_fifth_index", 0u, 30u}}},
    {"sprite class 2", 1, 1, {{"sprite_legacy", 0u, 2u}}},
    {"sprite size 2", 1, 1, {{"sprite_size", 0u, 2u}}},
    {"row 15 with 16x16 sprites", 0, 2, {{"sprite_size", 0u, 1u}, {"sprite_row", 0u, 15u}}},
    {"row 7 with 8x8 sprites", 0, 1, {{"sprite_row", 0u, 7u}}},
    {"four selected slots", 0, 1, {{"sprite_count", 0u, 4u}}},
    {"colour byte 0x8F", 0, 1, {{"sprite_attr", 0u, 0x8Fu}}},
    {"fifth match on the last SAT read",
     0,
     3,
     {{"sprite_count", 0u, 4u}, {"sprite_overflow", 0u, 6u}, {"sprite_scanned", 0u, 6u}}},
    {"fifth match 32 on the 32nd SAT read",
     0,
     2,
     {{"sprite_overflow", 0u, 32u}, {"sprite_scanned", 0u, 32u}}},
    {"32 SAT reads", 0, 2, {{"sprite_scanned", 0u, 32u}, {"sprite_overflow", 0u, 0u}}},
    {"fifth index 31 with bit 6 clear", 0, 1, {{"vdp_fifth_index", 0u, 31u}}},
    {"a slot past the count holding the other class's bytes",
     0,
     2,
     {{"sprite_row", 4u, 15u}, {"sprite_attr", 4u, 0x7Fu}}},
};

/* The same for mode 4, whose bounds the loader keeps: eight slots, rows 0 to 7, no colour byte. */
static const struct bounds_case mode4_cases[] = {
    {"mode 4 colour byte 1", 1, 1, {{"sprite_attr", 0u, 1u}}},
    {"mode 4 row 8", 1, 1, {{"sprite_row", 0u, 8u}}},
    {"mode 4 overflow 2", 1, 1, {{"sprite_overflow", 0u, 2u}}},
    {"mode 4 nine slots", 1, 1, {{"sprite_count", 0u, 9u}}},
    {"mode 4 65 SAT reads", 1, 1, {{"sprite_scanned", 0u, 65u}}},
    {"mode 4 eight slots with row 7", 0, 1, {{"sprite_row", 0u, 7u}}},
    {"mode 4 sprite list of 64 SAT reads", 0, 1, {{"sprite_scanned", 0u, 64u}}},
    {"mode 4 five slots, a legacy slot past the count",
     0,
     4,
     {{"sprite_count", 0u, 5u},
      {"sprite_overflow", 0u, 0u},
      {"sprite_row", 7u, 15u},
      {"sprite_attr", 7u, 0x8Fu}}},
};

/* The loader refuses a sprite field set no scan of the saved class can leave, accepts the
   neighbour of each bound, and keeps the mode 4 bounds; the record sweep then runs over a state
   with legacy sprite fields. */
static void test_legacy_sprite_bounds(void)
{
    cogmaster *src = legacy_instance();
    cogmaster *target = make_image(img_loop);
    run_frames(target, 1u);
    set_legacy_slots(src, 0u);
    size_t size = save(src, good);
    size_t target_size = save(target, before);
    size_t n = record(src);
    const struct cogmaster__state_field *status = field(n, "vdp_status");
    if (size != 0u && target_size != 0u && n != 0u && status != NULL) {
        run_bounds_cases(legacy_cases, sizeof legacy_cases / sizeof legacy_cases[0], n, target,
                         size, target_size);
        /* Bit 6 set: any index up to 31 is a latched one. */
        const struct patch latched[] = {
            {"vdp_status", 0u, get_le(good + status->offset, 1u) | 0x40u},
            {"vdp_fifth_index", 0u, 30u}};
        load_patched("fifth index 30 with bit 6 set", latched, 2u, 0, n, target, size, target_size);
        set_mode4_slots(src);
        CHECK_EQ_U64(save(src, good), size);
        run_bounds_cases(mode4_cases, sizeof mode4_cases / sizeof mode4_cases[0], n, target, size,
                         target_size);
        set_legacy_slots(src, 1u);
        sweep(src, target, 0);
    }
    cogmaster_destroy(src);
    cogmaster_destroy(target);
}

/* The public path end to end: size, save into a caller buffer, load into a
   fresh instance and one more frame, with the picture and PCM equal to the
   straight run. Save leaves the caller's tail untouched and nothing on the
   path allocates. */
static void test_public_roundtrip(void)
{
    /* The exact format-20 blob size of a fresh test-card Master System 2,
       re-derived only if the format changes. */
    cogmaster *pinned = make(COGMASTER_MACHINE_SMS2);
    CHECK_EQ_U64(cogmaster_state_size(pinned), STATE_TESTCARD_SMS2_SIZE);
    cogmaster_destroy(pinned);

    CHECK_EQ_U64(cogmaster_state_size(NULL), 0u);
    CHECK_EQ_U64(cogmaster_state_save(NULL, NULL, 0u), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_state_load(NULL, NULL, 0u), COGMASTER_STATUS_ERR_ARGUMENT);
    uint8_t *none = (uint8_t *)(uintptr_t)1u;
    size_t none_len = 1u;
    CHECK_EQ_U64(cogmaster_get_system_ram(NULL, &none, &none_len), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK(none == NULL);
    CHECK_EQ_U64(none_len, 0u);

    alloc_count c;
    memset(&c, 0, sizeof c);
    cogmaster *a = make_counted(COGMASTER_MACHINE_SMS2, &c);
    run_frames(a, 2u);

    cogmaster *b = make_counted(COGMASTER_MACHINE_SMS2, &c);
    uint32_t allocs_before = c.allocs;

    size_t size = cogmaster_state_size(a);
    CHECK(size > 64u && size + 16u <= BUF);
    if (size <= 64u || size + 16u > BUF) {
        cogmaster_destroy(a);
        cogmaster_destroy(b);
        return;
    }
    memset(good, POISON, size + 16u);
    CHECK_EQ_U64(cogmaster_state_save(a, good, size + 16u), COGMASTER_STATUS_OK);
    for (size_t i = size; i < size + 16u; i++) {
        CHECK_EQ_U64(good[i], POISON);
    }
    CHECK_EQ_U64(cogmaster_state_size(b), size);
    CHECK_EQ_U64(cogmaster_state_load(b, good, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(c.allocs, allocs_before);

    cogmaster_audio aa, ab;
    run_frame_drained(a, pcm_a, &aa);
    run_frame_drained(b, pcm_b, &ab);
    CHECK_EQ_U64(aa.written, ab.written);
    CHECK_EQ_U64(aa.channels, ab.channels);
    CHECK_EQ_U64(aa.dropped, ab.dropped);
    if (aa.written == ab.written && aa.channels == ab.channels) {
        CHECK(memcmp(pcm_a, pcm_b, (size_t)aa.written * aa.channels * sizeof *pcm_a) == 0);
    }

    cogmaster_frame fa = frame_at(pixels);
    cogmaster_frame fb = frame_at(pixels_b);
    CHECK_EQ_U64(cogmaster_get_frame(a, &fa), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_frame(b, &fb), COGMASTER_STATUS_OK);
    compare_pictures("public round trip", &fa, &fb, pixels, pixels_b);

    /* A real format-18 blob is 94 bytes shorter (no ram_length, no reserved
       tail, no PPI bytes, no key words) and carries a pair two formats behind
       this one. Its format is checked before its length, so it is a version
       error, not a size error. */
    if (size > 94u) {
        size_t old_size = size - 94u;
        memcpy(bad, good, old_size);
        put_le(bad + 8u, 18u, 2u);  /* format_version, header offset 8 */
        put_le(bad + 16u, 19u, 4u); /* behaviour_revision, header offset 16 */
        CHECK_EQ_U64(cogmaster__state_load(a, bad, old_size), COGMASTER_STATUS_ERR_STATE_VERSION);
    }

    /* A real format-19 blob is 28 bytes shorter (no PPI bytes, no key words)
       and carries the previous pair. The header's format check runs before its
       length and the checksum, so a resealed blob is a version error and the
       refused load changes nothing. */
    if (size > 28u) {
        size_t old_size = size - 28u;
        memcpy(bad, good, old_size);
        put_le(bad + 8u, 19u, 2u);  /* format_version, header offset 8 */
        put_le(bad + 16u, 29u, 4u); /* behaviour_revision, header offset 16 */
        cogmaster__state_seal(bad, old_size);
        size_t target_size = save(a, before);
        if (target_size == size) {
            expect_refused("format 19", COGMASTER_STATUS_ERR_STATE_VERSION, a, old_size,
                           target_size);
        }
    }

    cogmaster_destroy(a);
    cogmaster_destroy(b);

    /* An SG-1000 state saves the machine, the 1 KiB RAM length, a written
       1 KiB pattern and the $C400 mirror, and one more frame of the loaded
       instance shows the straight run's picture. */
    fill_images();
    cogmaster *sa =
        make_with(img_halt, COGMASTER_MACHINE_SG1000, COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO);
    run_frames(sa, 2u);
    uint8_t *sram = NULL;
    size_t slen = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(sa, &sram, &slen), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(slen, 1024u);
    if (sram != NULL && slen == 1024u) {
        for (uint32_t i = 0u; i < 1024u; i++) {
            sram[i] = (uint8_t)(i * 7u + 1u);
        }
        size_t ssize = cogmaster_state_size(sa);
        CHECK(ssize > 64u && ssize <= BUF);
        if (ssize > 64u && ssize <= BUF) {
            CHECK_EQ_U64(cogmaster_state_save(sa, good, ssize), COGMASTER_STATUS_OK);
            /* The same format pair on another machine of a different length is
               a size error, not a version error. */
            cogmaster *sms2 = make(COGMASTER_MACHINE_SMS2);
            CHECK_EQ_U64(cogmaster__state_load(sms2, good, ssize), COGMASTER_STATUS_ERR_STATE_SIZE);
            cogmaster_destroy(sms2);
            cogmaster *sb = make_with(img_halt, COGMASTER_MACHINE_SG1000, COGMASTER_REGION_AUTO,
                                      COGMASTER_TV_AUTO);
            CHECK_EQ_U64(cogmaster__state_load(sb, good, ssize), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(sb->machine, 4u);
            uint8_t *bram = NULL;
            size_t blen = 0u;
            CHECK_EQ_U64(cogmaster_get_system_ram(sb, &bram, &blen), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(blen, 1024u);
            if (bram != NULL && blen == 1024u) {
                CHECK_EQ_U64(bram[0], (uint8_t)(0u * 7u + 1u));
                CHECK_EQ_U64(bram[1023], (uint8_t)((1023u * 7u + 1u) & 0xFFu));
                CHECK_EQ_U64(cogmaster_peek(sb, COGMASTER_SPACE_BUS, 0xC400u), bram[0]);
            }
            cogmaster_frame sa_f = frame_at(pixels);
            cogmaster_frame sb_f = frame_at(pixels_b);
            CHECK_EQ_U64(cogmaster_run_frame(sa, NULL), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(cogmaster_run_frame(sb, NULL), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(cogmaster_get_frame(sa, &sa_f), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(cogmaster_get_frame(sb, &sb_f), COGMASTER_STATUS_OK);
            compare_pictures("SG public round trip", &sa_f, &sb_f, pixels, pixels_b);
            cogmaster_destroy(sb);
        }
    }
    cogmaster_destroy(sa);
}

/* The system-RAM accessor: ERR_NO_CONTENT with zeroed outputs before a load,
   then a writable 8 KiB pointer whose bytes survive save and load and whose
   value is unchanged across two loads and both resets. */
static void test_system_ram_persist(void)
{
    cogmaster_config cfg = make_config();
    cogmaster *e = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &e), COGMASTER_STATUS_OK);
    uint8_t *ram = (uint8_t *)(uintptr_t)1u;
    size_t length = 1u;
    CHECK_EQ_U64(cogmaster_get_system_ram(e, &ram, &length), COGMASTER_STATUS_ERR_NO_CONTENT);
    CHECK(ram == NULL);
    CHECK_EQ_U64(length, 0u);
    cogmaster_destroy(e);

    cogmaster *m = make(COGMASTER_MACHINE_SMS2);
    run_frames(m, 3u);
    size_t size = cogmaster_state_size(m);
    CHECK(size > 64u && size <= BUF);
    if (size <= 64u || size > BUF) {
        cogmaster_destroy(m);
        return;
    }

    ram = NULL;
    length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK_EQ_U64(length, 8192u);
    if (ram == NULL || length != 8192u) {
        cogmaster_destroy(m);
        return;
    }
    uint8_t *first = ram;
    ram[0] = 0x5Au;
    ram[4096] = 0xA5u;
    memset(good, 0, size);
    CHECK_EQ_U64(cogmaster_state_save(m, good, size), COGMASTER_STATUS_OK);
    ram[0] = 0x36u;
    CHECK_EQ_U64(cogmaster_state_load(m, good, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(ram[0], 0x5Au);
    CHECK_EQ_U64(ram[4096], 0xA5u);

    uint8_t *p[4] = {NULL, NULL, NULL, NULL};
    CHECK_EQ_U64(cogmaster_state_load(m, good, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &p[0], &length), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_load(m, good, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &p[1], &length), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_SOFT), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &p[2], &length), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &p[3], &length), COGMASTER_STATUS_OK);
    for (uint32_t i = 0u; i < 4u; i++) {
        CHECK(p[i] == first);
    }
    cogmaster_destroy(m);
}

/* The SC-3000's 2 KiB state: the measured size is pinned, a 2 KiB blob loads
   on another SC-3000, and a 1 KiB state and a 2 KiB state are each refused on
   the other's instance (the header's machine-and-size cross-check). */
static void test_sc3000_size(void)
{
    cogmaster *sc = make(COGMASTER_MACHINE_SC3000);
    size_t sc_size = cogmaster_state_size(sc);
    CHECK_EQ_U64(sc_size, STATE_TESTCARD_SC3000_SIZE);
    CHECK(sc_size > 64u && sc_size <= BUF);
    if (sc_size <= 64u || sc_size > BUF) {
        cogmaster_destroy(sc);
        return;
    }
    CHECK_EQ_U64(cogmaster_state_save(sc, good, sc_size), COGMASTER_STATUS_OK);

    cogmaster *sc2 = make(COGMASTER_MACHINE_SC3000);
    CHECK_EQ_U64(cogmaster_state_load(sc2, good, sc_size), COGMASTER_STATUS_OK);
    cogmaster_destroy(sc2);

    cogmaster *sg = make(COGMASTER_MACHINE_SG1000);
    size_t sg_size = cogmaster_state_size(sg);
    CHECK_EQ_U64(sg_size, STATE_TESTCARD_SG1000_SIZE);
    CHECK_EQ_U64(cogmaster_state_load(sg, good, sc_size), COGMASTER_STATUS_ERR_STATE_SIZE);

    CHECK(sg_size > 64u && sg_size <= BUF);
    if (sg_size > 64u && sg_size <= BUF) {
        CHECK_EQ_U64(cogmaster_state_save(sg, good, sg_size), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(sc, good, sg_size), COGMASTER_STATUS_ERR_STATE_SIZE);
    }
    cogmaster_destroy(sg);
    cogmaster_destroy(sc);
}

/* A PAL SC-3000 runs the NTSC audio constants, so its saved cadence phase is
   below the NTSC modulus (39,375), not the SMS PAL modulus (2,128,137). The
   state round-trips at that modulus, and a saved phase at the NTSC modulus is
   refused: the state's modulus agrees with synth_rate's choice. */
static void test_sc3000_pal(void)
{
    static uint8_t image[2048];
    memset(image, 0, sizeof image);
    image[0] = 0x76u; /* HALT */
    cogmaster_config cfg = make_config();
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = (uint32_t)sizeof image;
    media.machine = COGMASTER_MACHINE_SC3000;
    media.region = COGMASTER_REGION_EXPORT;
    media.tv = COGMASTER_TV_PAL;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->tv, COGMASTER_TV_PAL);
    run_frames(m, 2u);
    /* The NTSC pair, not the SMS PAL pair: after two frames the phase is
       36,009, below the NTSC modulus and far below the SMS PAL one. */
    CHECK(m->synth.phase < COGMASTER__AUDIO_MOD_NTSC);
    size_t size = cogmaster_state_size(m);
    CHECK(size > 64u && size <= BUF);
    if (size <= 64u || size > BUF) {
        cogmaster_destroy(m);
        return;
    }
    CHECK_EQ_U64(cogmaster_state_save(m, good, size), COGMASTER_STATUS_OK);

    cogmaster *target = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &target), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_load(target, &media), COGMASTER_STATUS_OK);
    run_frames(target, 1u);
    CHECK_EQ_U64(cogmaster_state_load(target, good, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(target->synth.phase, m->synth.phase);
    CHECK(target->synth.phase < COGMASTER__AUDIO_MOD_NTSC);

    /* Recapture the target's bytes so the refusal control can show it is
       unchanged, then set the saved phase to the NTSC modulus. */
    size_t target_size = save(target, before);
    CHECK_EQ_U64(target_size, size);
    if (target_size == size) {
        size_t n = record(m);
        const struct cogmaster__state_field *phase = field(n, "synth_phase");
        if (phase != NULL) {
            CHECK_EQ_U64(phase->max, COGMASTER__AUDIO_MOD_NTSC - 1u);
            memcpy(bad, good, size);
            put_le(bad + phase->offset, COGMASTER__AUDIO_MOD_NTSC, phase->width);
            cogmaster__state_seal(bad, size);
            expect_refused("sc3000 pal phase at the NTSC modulus",
                           COGMASTER_STATUS_ERR_STATE_CORRUPT, target, size, target_size);
        }
    }
    cogmaster_destroy(target);
    cogmaster_destroy(m);
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"api.error_changes_nothing", test_error_changes_nothing},
    {"fault.empty_after_create", test_fault_empty},
    {"fault.first_wins", test_fault_first_wins},
    {"fault.reset_clears", test_fault_reset_clears},
    {"fault.state_round_trip", test_fault_state_round_trip},
    {"state.fault_table", test_fault_table},
    {"state.frame_counter", test_frame_counter},
    {"state.legacy_roundtrip", test_legacy_roundtrip},
    {"state.legacy_sprite_bounds", test_legacy_sprite_bounds},
    {"state.mapper", test_state_mapper},
    {"state.public_roundtrip", test_public_roundtrip},
    {"state.record_sweep", test_record_sweep},
    {"state.rejects_header", test_rejects_header},
    {"state.round_trip", test_round_trip},
    {"state.sc3000_pal", test_sc3000_pal},
    {"state.sc3000_size", test_sc3000_size},
    {"state.system_ram_persist", test_system_ram_persist},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-state <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "cogmaster-test-state: unknown case %s\n", argv[1]);
    return 2;
}
