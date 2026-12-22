/* The frozen pixel layout, proved by the recorded matrix that selected it:
   cogmaster-test-state-proof <case> [fixture_dir].

   A straight instance runs frames; after each frame its state is sized,
   saved into a caller buffer and loaded into a fresh instance, and the
   loaded instance's picture is compared with the straight one both straight
   after the load (before any run_frame) and after one more frame of each.
   Control buffers zero the buffers a candidate layout drops and the same
   comparison shows each candidate failing where it must, so layout G is the
   smallest layout exact in every required case. The layout matrix prints the
   measured size; the format-18 pin is asserted by cost_case. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "state.h"
#include "state_size.h"
#include "path.h"
#include "save.h"
#include "clock.h"
#include "../check.h"

#define PROOF_BUF 400000u
#define MAX_IMAGE (512u * 1024u)
#define MAX_RECS 240000u
#define FRAMES 600u
#define EVAL_FRAME 60u
#define REWIND_SLOTS 16u
#define RUNAHEAD_FRAMES 32u

enum scenario_kind {
    KIND_PLAIN,     /* saved at a frame boundary, any height */
    KIND_TALL_SMS,  /* SMS2 224/240: the boundary is mid-picture, cursor 193 */
    KIND_FROZEN_GG, /* native Game Gear with the LCD frozen at 192 lines */
};

struct scenario {
    const char *name;
    const char *fixture; /* NULL: the built-in test card */
    uint32_t machine, region, tv;
    enum scenario_kind kind;
    int phaser;          /* a moving Light Phaser aim each frame */
    int frozen;          /* gg frozen: 240 or 224 target height */
    int subset;          /* in the named subset run under cross-compilation */
    uint32_t video_mode; /* COGMASTER_VIDEO_*; 0 is AUTO */
};

static const struct scenario scenarios[] = {
    {"sms2-testcard-192", NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO,
     KIND_PLAIN, 0, 0, 1, 0u},
    {"sms2-program-192", "vdp_lines_192.sms", COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 0, 0u},
    {"gg-program-192", "boot_to_play.gg", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 0, 0u},
    {"sms2-224-mid-picture", "vdp_lines_224.sms", COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_TALL_SMS, 0, 0, 1, 0u},
    {"sms2-240-mid-picture", "vdp_lines_240.sms", COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_TALL_SMS, 0, 0, 1, 0u},
    {"gg-240-frozen-lcd", "vdp_lines_192.sms", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_FROZEN_GG, 0, 240, 1, 0u},
    {"gg-224-frozen-lcd", "vdp_lines_192.sms", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_FROZEN_GG, 0, 224, 1, 0u},
    {"sms2-phaser-aim", "light_phaser.sms", COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_PLAIN, 1, 0, 0, 0u},
};

/* Candidate shapes: which of the three pixel buffers the layout does not
   save. G saves all three; D drops only the completed picture; S4 keeps the
   saved field rows; B keeps only the LCD; S1 saves no pixels. */
enum shape { SHAPE_S1, SHAPE_B, SHAPE_S4, SHAPE_D, SHAPE_G, SHAPE_COUNT };
static const char *const shape_names[SHAPE_COUNT] = {"S1", "B", "S4", "D", "G"};
static const int shape_drop[SHAPE_COUNT][3] = {
    /* field, completed, lcd */
    {1, 1, 1}, /* S1 */
    {1, 1, 0}, /* B */
    {0, 1, 1}, /* S4 */
    {0, 1, 0}, /* D */
    {0, 0, 0}, /* G */
};

static uint8_t image_buf[MAX_IMAGE];
static uint8_t state_buf[PROOF_BUF];
static uint8_t control_buf[PROOF_BUF];
static uint8_t file_bytes[PROOF_BUF];
static struct cogmaster__state_field recs[MAX_RECS];
static uint16_t pic_a[COGMASTER__FIELD_MAX_H * COGMASTER__FIELD_W];
static uint16_t pic_b[COGMASTER__FIELD_MAX_H * COGMASTER__FIELD_W];
static uint16_t pic_c[COGMASTER__FIELD_MAX_H * COGMASTER__FIELD_W];
static uint16_t pic_d[COGMASTER__FIELD_MAX_H * COGMASTER__FIELD_W];
static int16_t pcm_a[COGMASTER__AUDIO_MAX_FRAMES * 2u];
static int16_t pcm_b[COGMASTER__AUDIO_MAX_FRAMES * 2u];
static int16_t pcm_c[COGMASTER__AUDIO_MAX_FRAMES * 2u];
static uint64_t alloc_count;

static void *proof_alloc(void *user, size_t size)
{
    (void)user;
    alloc_count++;
    return malloc(size);
}

static void proof_free(void *user, void *ptr, size_t size)
{
    (void)user;
    (void)size;
    free(ptr);
}

static cogmaster *make_instance_trace(const struct scenario *sc, const uint8_t *img, size_t n,
                                      uint32_t records)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = proof_alloc;
    cfg.allocator.free = proof_free;
    cfg.trace_records = records;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    if (m == NULL) {
        return NULL;
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img;
    media.image_size = n;
    media.machine = sc->machine;
    media.region = sc->region;
    media.tv = sc->tv;
    media.fm = COGMASTER_FM_AUTO;
    media.video_mode = sc->video_mode;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

static cogmaster *make_instance(const struct scenario *sc, const uint8_t *img, size_t n)
{
    return make_instance_trace(sc, img, n, 0u);
}

static int read_image(const char *dir, const char *name, size_t *n)
{
    char path[4096];
    int written = snprintf(path, sizeof path, "%s/%s", dir, name);
    if (written < 0 || (size_t)written >= sizeof path) {
        fprintf(stderr, "layout matrix: fixture path too long: %s/%s\n", dir, name);
        check_failures++;
        return 0;
    }
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "layout matrix: missing fixture %s\n", path);
        check_failures++;
        return 0;
    }
    *n = fread(image_buf, 1u, sizeof image_buf, f);
    fclose(f);
    if (*n == 0u || *n == sizeof image_buf) {
        fprintf(stderr, "layout matrix: cannot read fixture %s\n", path);
        check_failures++;
        return 0;
    }
    return 1;
}

static void run_frame_silent(cogmaster *m)
{
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
}

/* Runs one frame and drains its audio, as a host does, so no PCM is pending
   when the state is saved. */
static void run_frame_drained(cogmaster *m, int16_t *pcm, uint32_t *written, uint32_t *channels)
{
    cogmaster_audio a;
    memset(&a, 0, sizeof a);
    a.size = (uint32_t)sizeof a;
    a.samples = pcm;
    a.capacity = COGMASTER__AUDIO_MAX_FRAMES;
    run_frame_silent(m);
    CHECK_EQ_U64(cogmaster_get_audio(m, &a), COGMASTER_STATUS_OK);
    *written = a.written;
    *channels = a.channels;
}

/* Runs one frame, reports its stop reason and drains its audio. A speculative
   run-ahead frame is only bounded when the stop reason is the frame stop. */
static void run_frame_drained_stop(cogmaster *m, int16_t *pcm, uint32_t *written,
                                   uint32_t *channels, uint32_t *stop)
{
    cogmaster_audio a;
    cogmaster_run_result r;
    memset(&a, 0, sizeof a);
    a.size = (uint32_t)sizeof a;
    a.samples = pcm;
    a.capacity = COGMASTER__AUDIO_MAX_FRAMES;
    memset(&r, 0, sizeof r);
    r.size = (uint32_t)sizeof r;
    CHECK_EQ_U64(cogmaster_run_frame(m, &r), COGMASTER_STATUS_OK);
    *stop = r.stop;
    CHECK_EQ_U64(cogmaster_get_audio(m, &a), COGMASTER_STATUS_OK);
    *written = a.written;
    *channels = a.channels;
}

static void grab(const cogmaster *m, uint32_t flags, cogmaster_frame *f, uint16_t *buf)
{
    memset(f, 0, sizeof *f);
    f->size = (uint32_t)sizeof *f;
    f->pixels = buf;
    f->pitch_bytes = COGMASTER__FIELD_W * 2u;
    f->flags = flags;
    CHECK_EQ_U64(cogmaster_get_frame(m, f), COGMASTER_STATUS_OK);
}

static int picture_equal(const cogmaster_frame *a, const uint16_t *pa, const cogmaster_frame *b,
                         const uint16_t *pb)
{
    if (a->x != b->x || a->y != b->y || a->w != b->w || a->h != b->h) {
        return 0;
    }
    for (uint32_t row = 0u; row < a->h; row++) {
        if (memcmp(pa + (size_t)row * COGMASTER__FIELD_W, pb + (size_t)row * COGMASTER__FIELD_W,
                   (size_t)a->w * sizeof *pa) != 0) {
            return 0;
        }
    }
    return 1;
}

static uint64_t fnv1a(const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = UINT64_C(0xcbf29ce484222325);
    for (size_t i = 0u; i < n; i++) {
        h ^= p[i];
        h *= UINT64_C(0x100000001b3);
    }
    return h;
}

/* The FNV-1a hash of a frame's crop rows as get_frame wrote them, carried on
   across rows so the rectangle is one hash. */
static uint64_t frame_hash(const cogmaster_frame *f, const uint16_t *pixels)
{
    uint64_t h = UINT64_C(0xcbf29ce484222325);
    for (uint32_t row = 0u; row < f->h; row++) {
        const uint8_t *p = (const uint8_t *)(pixels + (size_t)row * COGMASTER__FIELD_W);
        size_t bytes = (size_t)f->w * 2u;
        for (size_t i = 0u; i < bytes; i++) {
            h ^= p[i];
            h *= UINT64_C(0x100000001b3);
        }
    }
    return h;
}

/* The FNV-1a hash of a frame's drained PCM, as written * channels samples. An
   empty drain hashes the empty byte string. */
static uint64_t pcm_hash(const int16_t *pcm, uint32_t written, uint32_t channels)
{
    if (written == 0u || channels == 0u) {
        return fnv1a(NULL, 0u);
    }
    return fnv1a(pcm, (size_t)written * channels * sizeof pcm[0]);
}

static void put_le(uint8_t *p, uint64_t v, uint32_t width)
{
    for (uint32_t i = 0u; i < width; i++) {
        p[i] = (uint8_t)(v >> (8u * i));
    }
}

/* Runs count frames with the audio drained after each, as a host does. */
static void run_some(cogmaster *m, uint32_t count)
{
    for (uint32_t i = 0u; i < count; i++) {
        uint32_t written = 0u, channels = 0u;
        run_frame_drained(m, pcm_b, &written, &channels);
    }
}

static void require(int ok, const struct scenario *sc, uint32_t frame, const char *what)
{
    if (!ok) {
        fprintf(stderr, "layout matrix %s frame %u: %s\n", sc->name, frame, what);
        check_failures++;
    }
}

/* The first record with name, or NULL. */
static const struct cogmaster__state_field *find_field(const char *name)
{
    for (size_t i = 0u; i < MAX_RECS && recs[i].name != NULL; i++) {
        if (strcmp(recs[i].name, name) == 0) {
            return &recs[i];
        }
    }
    return NULL;
}

/* Zeroes one saved pixel buffer in buf, or reports it. Each buffer is one
   RECORD entry whose width is the whole block in bytes. */
static void zero_buffer(uint8_t *buf, const char *name)
{
    const struct cogmaster__state_field *fd = find_field(name);
    if (fd == NULL) {
        fprintf(stderr, "layout matrix: no state field named %s\n", name);
        check_failures++;
        return;
    }
    size_t bytes = fd->width;
    CHECK(fd->offset + bytes <= PROOF_BUF);
    memset(buf + fd->offset, 0, bytes);
}

struct controls {
    int pre_default[SHAPE_COUNT];
    int pre_full[SHAPE_COUNT];
    int run_default[SHAPE_COUNT];
    int run_full[SHAPE_COUNT];
};

/* Loads the current G buffer with each shape's buffers zeroed into ctl and
   records, per shape, whether its picture matches the straight instance's
   at the save (pre-run) and after one more frame. */
static void evaluate_controls(const struct scenario *sc, uint32_t frame, cogmaster *straight,
                              cogmaster *ctl, size_t size, const cogmaster_frame *ref_default,
                              const uint16_t *ref_default_px, const cogmaster_frame *ref_full,
                              const uint16_t *ref_full_px, const cogmaster_frame *after_default,
                              const uint16_t *after_default_px, const cogmaster_frame *after_full,
                              const uint16_t *after_full_px, struct controls *out)
{
    cogmaster_frame fa;
    cogmaster_frame fb;
    for (uint32_t s = 0u; s < SHAPE_COUNT; s++) {
        uint32_t written = 0u, channels = 0u;
        memcpy(control_buf, state_buf, size);
        if (shape_drop[s][0] != 0) {
            zero_buffer(control_buf, "field_pixel");
        }
        if (shape_drop[s][1] != 0) {
            zero_buffer(control_buf, "completed_pixel");
        }
        if (shape_drop[s][2] != 0) {
            zero_buffer(control_buf, "lcd_pixel");
        }
        cogmaster__state_seal(control_buf, size);
        out->pre_default[s] = 0;
        out->pre_full[s] = 0;
        out->run_default[s] = 0;
        out->run_full[s] = 0;
        if (cogmaster_state_load(ctl, control_buf, size) != COGMASTER_STATUS_OK) {
            require(0, sc, frame, "a control state was refused");
            continue;
        }
        grab(ctl, 0u, &fa, pic_c);
        grab(ctl, COGMASTER_FRAME_FULL_FIELD, &fb, pic_d);
        out->pre_default[s] = picture_equal(ref_default, ref_default_px, &fa, pic_c);
        out->pre_full[s] = picture_equal(ref_full, ref_full_px, &fb, pic_d);
        /* G must load and show the straight picture straight after the load. */
        if (s == SHAPE_G) {
            require(out->pre_default[s] && out->pre_full[s], sc, frame,
                    "G must match the straight picture before a run_frame");
        }
        run_frame_drained(ctl, pcm_b, &written, &channels);
        grab(ctl, 0u, &fa, pic_c);
        grab(ctl, COGMASTER_FRAME_FULL_FIELD, &fb, pic_d);
        out->run_default[s] = picture_equal(after_default, after_default_px, &fa, pic_c);
        out->run_full[s] = picture_equal(after_full, after_full_px, &fb, pic_d);
        if (s == SHAPE_G) {
            require(out->run_default[s] && out->run_full[s], sc, frame,
                    "G must match the straight picture one frame after the load");
        }
    }
    (void)straight;
}

/* Copies the G buffer with the display byte cleared and checks that the
   loaded instance still shows the saved picture straight after the load: a
   load must not depend on what the renderer would do next. */
static void check_display_off(const struct scenario *sc, uint32_t frame, cogmaster *ctl,
                              size_t size, const cogmaster_frame *ref_default,
                              const uint16_t *ref_default_px, const cogmaster_frame *ref_full,
                              const uint16_t *ref_full_px)
{
    const struct cogmaster__state_field *display = find_field("vdp_display");
    if (display == NULL) {
        return;
    }
    memcpy(control_buf, state_buf, size);
    control_buf[display->offset] = 0u;
    cogmaster__state_seal(control_buf, size);
    if (cogmaster_state_load(ctl, control_buf, size) != COGMASTER_STATUS_OK) {
        require(0, sc, frame, "the display-off state was refused");
        return;
    }
    cogmaster_frame fa;
    cogmaster_frame fb;
    grab(ctl, 0u, &fa, pic_c);
    grab(ctl, COGMASTER_FRAME_FULL_FIELD, &fb, pic_d);
    require(picture_equal(ref_default, ref_default_px, &fa, pic_c), sc, frame,
            "G with the display off must match the straight picture before a run_frame");
    require(picture_equal(ref_full, ref_full_px, &fb, pic_d), sc, frame,
            "G with the display off must match the straight full field before a run_frame");
}

static void check_shape_assertions(const struct scenario *sc, uint32_t frame, uint32_t height,
                                   uint32_t cursor, const struct controls *c)
{
    if (sc->kind == KIND_TALL_SMS) {
        require(height > COGMASTER__FIELD_H, sc, frame, "the picture height did not grow past 192");
        require(cursor == COGMASTER__FIELD_H + 1u, sc, frame,
                "the saved render cursor was not 193 at the tall boundary");
        require(!c->run_default[SHAPE_S1] && !c->run_full[SHAPE_S1], sc, frame,
                "S1 must fail the tall mid-picture run");
        require(!c->run_default[SHAPE_B], sc, frame, "B must fail the tall mid-picture run");
        require(c->run_default[SHAPE_D] && c->run_full[SHAPE_D], sc, frame,
                "D must pass the tall mid-picture run");
        require(!c->pre_default[SHAPE_D], sc, frame,
                "D must fail the pre-run picture on the tall picture");
    }
    if (sc->kind == KIND_FROZEN_GG) {
        require(!c->run_default[SHAPE_S1], sc, frame, "S1 must fail the frozen Game Gear run");
        require(!c->run_default[SHAPE_S4], sc, frame, "S4 must fail the frozen Game Gear run");
        require(c->pre_default[SHAPE_D], sc, frame,
                "D keeps the LCD, so its default pre-run picture must match");
        require(!c->pre_full[SHAPE_D], sc, frame,
                "D must fail the full-field pre-run picture on the frozen Game Gear");
        require(c->run_default[SHAPE_D] && c->run_full[SHAPE_D], sc, frame,
                "D must pass the frozen Game Gear run");
    }
}

static void print_controls(const struct scenario *sc, uint32_t frame, uint32_t height,
                           uint32_t cursor, const struct controls *c)
{
    printf("layout matrix %s frame %u height %u cursor %u\n", sc->name, frame, height, cursor);
    printf("  shape  pre(def/full)  run(def/full)\n");
    for (uint32_t s = 0u; s < SHAPE_COUNT; s++) {
        printf("  %-4s   %-3s/%-3s        %-3s/%-3s\n", shape_names[s],
               c->pre_default[s] ? "eq" : "ne", c->pre_full[s] ? "eq" : "ne",
               c->run_default[s] ? "eq" : "ne", c->run_full[s] ? "eq" : "ne");
    }
}

/* Puts straight on native Game Gear with the LCD frozen: a 192-line picture
   is captured into the LCD first, then the display is switched to the
   target height with interrupts masked so the fixture cannot rewrite the
   mode register. */
static void setup_frozen_gg(cogmaster *m, int height)
{
    static int16_t pcm[COGMASTER__AUDIO_MAX_FRAMES * 2u];
    for (uint32_t i = 0u; i < 4u; i++) {
        uint32_t written = 0u, channels = 0u;
        run_frame_drained(m, pcm, &written, &channels);
    }
    CHECK_EQ_U64(m->lcd.frozen, 0u);
    uint32_t lit = 0u;
    for (uint32_t y = 0u; y < 144u; y++) {
        for (uint32_t x = 0u; x < 160u; x++) {
            lit += m->lcd.pixels[y][x] != 0u;
        }
    }
    CHECK(lit > 0u);               /* the frozen picture must be a real one, not zeros */
    m->z80.iff1 = 0u;              /* the fixture must not rewrite R1 */
    m->vdp.reg[1] = 0x63u | 0x08u; /* 240 lines, display on */
    /* The new height reaches the picture at the frame's latch, one line
       before its end, so the first run's finish_field still renders the old
       height; the second run finishes at 240 and freezes the LCD. */
    run_frame_silent(m);
    run_frame_silent(m);
    CHECK_EQ_U64(m->lcd.frozen, 1u);
    CHECK_EQ_U64(m->vdp.height, 240u);
    if (height == 224) {
        m->vdp.reg[1] = 0x63u | 0x10u; /* 224 lines */
        run_frame_silent(m);
        run_frame_silent(m);
        CHECK_EQ_U64(m->vdp.height, 224u);
    }
    CHECK_EQ_U64(m->lcd.frozen, 1u);
    CHECK_EQ_U64(m->lcd.height, 192u); /* captured before the freeze */
}

/* The moving aim of the phaser scenario: a different dot every few frames. */
static void set_aim(cogmaster *m, uint32_t frame)
{
    cogmaster_input in;
    memset(&in, 0, sizeof in);
    in.size = (uint32_t)sizeof in;
    in.port1 = COGMASTER_DEVICE_LIGHT_PHASER;
    in.x1 = (int32_t)(40u + (frame * 7u) % 160u);
    in.y1 = (int32_t)(40u + (frame * 11u) % 100u);
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
}

static void run_scenario(const struct scenario *sc, const char *dir)
{
    size_t n = 0u;
    const uint8_t *img = NULL;
    if (sc->fixture != NULL) {
        if (!read_image(dir, sc->fixture, &n)) {
            return;
        }
        img = image_buf;
    }
    cogmaster *straight = make_instance(sc, img, n);
    cogmaster *fresh = make_instance(sc, img, n);
    cogmaster *ctl = make_instance(sc, img, n);
    if (straight == NULL || fresh == NULL || ctl == NULL) {
        cogmaster_destroy(straight);
        cogmaster_destroy(fresh);
        cogmaster_destroy(ctl);
        return;
    }
    /* A poisoned fresh instance: it has run, so a load has something to
       overwrite. */
    for (uint32_t i = 0u; i < 3u; i++) {
        run_frame_silent(fresh);
    }
    for (uint32_t i = 0u; i < 2u; i++) {
        run_frame_silent(ctl);
    }
    if (sc->kind == KIND_FROZEN_GG) {
        setup_frozen_gg(straight, sc->frozen);
    }

    size_t recn = cogmaster__state_record(straight, recs, MAX_RECS);
    CHECK(recn > 0u && recn < MAX_RECS);
    size_t expected = 0u;
    uint32_t seen_height[16];
    uint32_t seen_cursor[16];
    uint32_t seen_count = 0u;
    int controls_done = 0;

    for (uint32_t f = 0u; f < FRAMES; f++) {
        if (sc->phaser) {
            set_aim(straight, f);
        }
        uint32_t discarded_written = 0u, discarded_channels = 0u;
        run_frame_drained(straight, pcm_a, &discarded_written, &discarded_channels);
        (void)discarded_written;
        (void)discarded_channels;

        cogmaster_frame ref_default, ref_full;
        grab(straight, 0u, &ref_default, pic_a);
        grab(straight, COGMASTER_FRAME_FULL_FIELD, &ref_full, pic_b);

        uint32_t height = straight->completed.height;
        uint32_t cursor = straight->render_line;
        int seen = 0;
        for (uint32_t i = 0u; i < seen_count; i++) {
            if (seen_height[i] == height && seen_cursor[i] == cursor) {
                seen = 1;
            }
        }
        if (!seen && seen_count < sizeof seen_height / sizeof seen_height[0]) {
            seen_height[seen_count] = height;
            seen_cursor[seen_count] = cursor;
            seen_count++;
        }

        uint64_t alloc_before = alloc_count;
        size_t size = cogmaster_state_size(straight);
        CHECK(size > 0u && size <= PROOF_BUF);
        if (size == 0u || size > PROOF_BUF) {
            break;
        }
        if (expected == 0u) {
            expected = size;
            printf("layout matrix %s: state size %zu bytes\n", sc->name, size);
        } else {
            require(size == expected, sc, f, "the state size changed across the run");
        }
        CHECK_EQ_U64(cogmaster_state_save(straight, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(fresh, state_buf, size), COGMASTER_STATUS_OK);
        require(alloc_count == alloc_before, sc, f, "size, save or load allocated");

        cogmaster_frame fresh_default, fresh_full;
        grab(fresh, 0u, &fresh_default, pic_c);
        grab(fresh, COGMASTER_FRAME_FULL_FIELD, &fresh_full, pic_d);
        require(picture_equal(&ref_default, pic_a, &fresh_default, pic_c), sc, f,
                "the loaded picture differs before a run_frame");
        require(picture_equal(&ref_full, pic_b, &fresh_full, pic_d), sc, f,
                "the loaded full field differs before a run_frame");

        uint32_t written_a = 0u, channels_a = 0u;
        uint32_t written_b = 0u, channels_b = 0u;
        cogmaster_frame after_default, after_full;
        run_frame_drained(straight, pcm_a, &written_a, &channels_a);
        grab(straight, 0u, &after_default, pic_a);
        grab(straight, COGMASTER_FRAME_FULL_FIELD, &after_full, pic_b);
        run_frame_drained(fresh, pcm_b, &written_b, &channels_b);
        cogmaster_frame loaded_default, loaded_full;
        grab(fresh, 0u, &loaded_default, pic_c);
        grab(fresh, COGMASTER_FRAME_FULL_FIELD, &loaded_full, pic_d);
        require(picture_equal(&after_default, pic_a, &loaded_default, pic_c), sc, f,
                "the picture one frame after the load differs");
        require(picture_equal(&after_full, pic_b, &loaded_full, pic_d), sc, f,
                "the full field one frame after the load differs");
        require(written_a == written_b && channels_a == channels_b, sc, f,
                "the sample count after the load differs");
        require(written_a == 0u ||
                    (channels_a == channels_b &&
                     fnv1a(pcm_a, (size_t)written_a * channels_a * sizeof pcm_a[0]) ==
                         fnv1a(pcm_b, (size_t)written_b * channels_b * sizeof pcm_b[0])),
                sc, f, "the PCM one frame after the load differs");

        if (f == EVAL_FRAME) {
            struct controls c;
            evaluate_controls(sc, f, straight, ctl, size, &ref_default, pic_a, &ref_full, pic_b,
                              &after_default, pic_a, &after_full, pic_b, &c);
            if (sc->kind == KIND_TALL_SMS || sc->kind == KIND_FROZEN_GG) {
                check_display_off(sc, f, ctl, size, &ref_default, pic_a, &ref_full, pic_b);
            }
            check_shape_assertions(sc, f, height, cursor, &c);
            print_controls(sc, f, height, cursor, &c);
            controls_done = 1;
        }
    }
    require(controls_done != 0, sc, EVAL_FRAME, "the control table was never evaluated");
    printf("layout matrix %s: %u distinct (height,cursor) boundaries\n", sc->name, seen_count);
    cogmaster_destroy(straight);
    cogmaster_destroy(fresh);
    cogmaster_destroy(ctl);
}

static void layout_matrix(const char *dir)
{
    CHECK_EQ_U64(cogmaster_state_size(NULL), 0u);
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = proof_alloc;
    cfg.allocator.free = proof_free;
    cogmaster *empty = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &empty), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_size(empty), 0u);
    cogmaster_destroy(empty);

    for (size_t i = 0u; i < sizeof scenarios / sizeof scenarios[0]; i++) {
        const struct scenario *sc = &scenarios[i];
#if defined(COGMASTER_STATE_PROOF_SUBSET)
        if (!sc->subset) {
            continue;
        }
#endif
        run_scenario(sc, dir);
    }
}

static cogmaster_battery get_battery(cogmaster *m)
{
    cogmaster_battery b;
    memset(&b, 0, sizeof b);
    b.size = (uint32_t)sizeof b;
    CHECK_EQ_U64(cogmaster_get_battery(m, &b), COGMASTER_STATUS_OK);
    return b;
}

static int read_span(const char *path, uint8_t *buf, size_t cap, size_t *n)
{
    FILE *f = cogmaster__path_open(path, "rb");
    if (f == NULL) {
        return 0;
    }
    *n = fread(buf, 1u, cap, f);
    int ok = ferror(f) == 0;
    if (fclose(f) != 0) {
        ok = 0;
    }
    return ok;
}

/* A load discards the timeline the trace log describes: after it the host
   drains nothing, so no record from the discarded run can reach it. */
static void trace_cleared(void)
{
    cogmaster *m = make_instance_trace(&scenarios[0], NULL, 0u, 256u);
    if (m == NULL) {
        return;
    }
    /* A PSG attenuation write changes a source level, so a record is pending. */
    cogmaster__bus_out(m, 0x7Fu, 0x90u);
    run_frame_silent(m);
    CHECK(m->synth.trace_pending > 0u);
    size_t size = cogmaster_state_size(m);
    CHECK(size > 0u && size <= PROOF_BUF);
    if (size == 0u || size > PROOF_BUF) {
        cogmaster_destroy(m);
        return;
    }
    CHECK_EQ_U64(cogmaster_state_save(m, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    /* More records from the timeline the load discards. */
    cogmaster__bus_out(m, 0x7Fu, 0x9Fu);
    run_frame_silent(m);
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    static cogmaster_audio_record records[32];
    cogmaster_audio_trace t;
    memset(&t, 0, sizeof t);
    t.size = (uint32_t)sizeof t;
    t.records = records;
    t.capacity = 32u;
    CHECK_EQ_U64(cogmaster_get_audio_trace(m, &t), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(t.written, 0u);
    CHECK_EQ_U64(t.dropped, 0u);
    cogmaster_destroy(m);
}

static const struct scenario battery_scenario = {"battery-save",
                                                 "battery.sms",
                                                 COGMASTER_MACHINE_SMS2,
                                                 COGMASTER_REGION_AUTO,
                                                 COGMASTER_TV_AUTO,
                                                 KIND_PLAIN,
                                                 0,
                                                 0,
                                                 0,
                                                 0u};

/* A real save, play, load and flush: the file holds the restored bytes, a
   changed span advances the generation and an identical rewind of 600 loads
   moves neither the span, the counter nor the file. */
static void battery_flush(const char *dir, const char *save_dir)
{
    size_t n = 0u;
    if (!read_image(dir, battery_scenario.fixture, &n)) {
        return;
    }
    cogmaster *m = make_instance(&battery_scenario, image_buf, n);
    if (m == NULL) {
        return;
    }
    char path[4096];
    int written = snprintf(path, sizeof path, "%s/state.battery.srm", save_dir);
    if (written < 0 || (size_t)written >= sizeof path) {
        fprintf(stderr, "battery flush: save path too long\n");
        check_failures++;
        cogmaster_destroy(m);
        return;
    }
    (void)cogmaster__path_remove(path);
    cogmaster__save save;
    memset(&save, 0, sizeof save);
    CHECK_EQ_U64(cogmaster__save_load(&save, m, save_dir, "state.battery.sms"), 0u);
    if (save.path == NULL) {
        cogmaster_destroy(m);
        return;
    }
    cogmaster_battery b = get_battery(m);
    CHECK(b.length > 0u);
    size_t size = cogmaster_state_size(m);
    CHECK(size > 0u && size <= PROOF_BUF);
    if (b.length == 0u || size == 0u || size > PROOF_BUF) {
        cogmaster__save_dispose(&save);
        cogmaster_destroy(m);
        return;
    }
    uint64_t g0 = b.generation;
    CHECK_EQ_U64(cogmaster_state_save(m, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    /* Change byte 0 of the persistent span through the guest. */
    uint8_t old0 = b.data[0];
    cogmaster__bus_write(m, 0xFFFCu, 0x08u);
    cogmaster__bus_write(m, 0x8000u, (uint8_t)(old0 ^ 0xFFu));
    b = get_battery(m);
    CHECK(b.data[0] != old0);
    CHECK(b.generation > g0);
    CHECK_EQ_U64(cogmaster__save_flush(&save, m), 0u);
    size_t fn = 0u;
    CHECK(read_span(save.path, file_bytes, sizeof file_bytes, &fn));
    CHECK_EQ_U64(fn, b.length);
    CHECK(memcmp(file_bytes, b.data, b.length) == 0);
    uint64_t g1 = b.generation;
    /* Restore the old bytes: the span differs, so the counter advances once. */
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    b = get_battery(m);
    CHECK_EQ_U64(b.data[0], old0);
    CHECK_EQ_U64(b.generation, g1 + 1u);
    /* A different byte after the restored span, flushed again: the file holds
       the restored-plus-new bytes and the counter grew. */
    uint8_t restored0 = (uint8_t)(old0 ^ 0x5Au);
    cogmaster__bus_write(m, 0xFFFCu, 0x08u);
    cogmaster__bus_write(m, 0x8000u, restored0);
    b = get_battery(m);
    uint64_t g2 = b.generation;
    CHECK_EQ_U64(cogmaster__save_flush(&save, m), 0u);
    CHECK(read_span(save.path, file_bytes, sizeof file_bytes, &fn));
    CHECK_EQ_U64(fn, b.length);
    CHECK(memcmp(file_bytes, b.data, b.length) == 0);
    CHECK_EQ_HEX(file_bytes[0], restored0);
    CHECK(g2 > g1 + 1u);
    /* Save once and load 600 times: an identical span moves nothing. */
    CHECK_EQ_U64(cogmaster_state_save(m, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    const uint8_t *span = b.data;
    size_t file_n = fn;
    memcpy(control_buf, file_bytes, file_n);
    for (uint32_t i = 0u; i < 600u; i++) {
        CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    }
    b = get_battery(m);
    CHECK_EQ_U64(b.generation, g2);
    CHECK(memcmp(b.data, span, b.length) == 0);
    size_t fn2 = 0u;
    CHECK(read_span(save.path, file_bytes, sizeof file_bytes, &fn2));
    CHECK_EQ_U64(fn2, file_n);
    CHECK(memcmp(file_bytes, control_buf, file_n) == 0);
    cogmaster__save_dispose(&save);
    cogmaster_destroy(m);
}

/* ---- coverage: every instance byte is a recorded interval or reviewed ---- */
#define COVER_BYTES (sizeof(struct cogmaster))
static uint8_t cover_seen[COVER_BYTES];
static uint8_t cover_touched[COVER_BYTES];

struct cover_allow {
    size_t off, len;
    const char *why;
};

/* Members no pass can visit: the caller's allocator, the resolved profile's
   high bytes (each saved as one byte), flags derived at load, the cartridge
   the media owns, the host's queue and trace counters, the cost counters, the
   YM2413 block (whose internal padding the round-trip and fork tests cover),
   the unsaved field rows 193 to 239 the renderer rewrites, the derived picture
   metadata, and struct padding. The synthetic-hole self-test proves a missing
   interval is reported. */
static const struct cover_allow cover_allowlist[] = {
    {offsetof(struct cogmaster, allocator), sizeof(cogmaster_allocator), "the caller's allocator"},
    {offsetof(struct cogmaster, allocator) + sizeof(cogmaster_allocator),
     offsetof(struct cogmaster, frame) - offsetof(struct cogmaster, allocator) -
         sizeof(cogmaster_allocator),
     "padding between the allocator and the frame counter"},
    {offsetof(struct cogmaster, machine) + 1u, 3u, "the resolved machine's high bytes"},
    {offsetof(struct cogmaster, video_mode) + 1u, 3u, "the resolved video mode's high bytes"},
    {offsetof(struct cogmaster, region) + 1u, 3u, "the resolved region's high bytes"},
    {offsetof(struct cogmaster, tv) + 1u, 3u, "the resolved TV's high bytes"},
    {offsetof(struct cogmaster, loaded), 4u, "the loaded flag"},
    {offsetof(struct cogmaster, fault_present) + 4u,
     offsetof(struct cogmaster, fault) - offsetof(struct cogmaster, fault_present) - 4u,
     "padding before the fault record"},
    {offsetof(struct cogmaster, fm_unit) + 1u, 3u, "the FM unit's high bytes"},
    {offsetof(struct cogmaster, fm_mask), 4u, "the derived $F2 mask"},
    {offsetof(struct cogmaster, ram_mask), 4u, "the RAM mask, derived from the machine at load"},
    {offsetof(struct cogmaster, ram_length), 4u,
     "the RAM length, derived from the machine at load"},
    {offsetof(struct cogmaster, z80) + sizeof(struct cogmaster__z80),
     offsetof(struct cogmaster, bus) - offsetof(struct cogmaster, z80) -
         sizeof(struct cogmaster__z80),
     "padding before the bus"},
    {offsetof(struct cogmaster, cart), sizeof(struct cogmaster__cart),
     "the cartridge pointer, size, pages, board and generation: media or host-visible"},
    {offsetof(struct cogmaster, mem_slow), 1u, "the derived slow-read flag"},
    {offsetof(struct cogmaster, mem_slow) + 1u,
     offsetof(struct cogmaster, ports) - offsetof(struct cogmaster, mem_slow) - 1u,
     "padding before the controller port blocks' alignment"},
    {offsetof(struct cogmaster, pending_input), 4u, "the caller's size tag"},
    {offsetof(struct cogmaster, input), 4u, "the caller's size tag"},
    {offsetof(struct cogmaster, input_read), 1u, "input_read"},
    {offsetof(struct cogmaster, input_read) + 1u,
     offsetof(struct cogmaster, ppi_ghost) - offsetof(struct cogmaster, input_read) - 1u,
     "padding before the ghost cache's alignment"},
    {offsetof(struct cogmaster, ppi_ghost), sizeof(((struct cogmaster *)0)->ppi_ghost),
     "the derived ghost cache: never saved, recomputed each frame and after a load"},
    {offsetof(struct cogmaster, ppi_ghost) + sizeof(((struct cogmaster *)0)->ppi_ghost),
     offsetof(struct cogmaster, gun_stats) - offsetof(struct cogmaster, ppi_ghost) -
         sizeof(((struct cogmaster *)0)->ppi_ghost),
     "padding before the cost stats"},
    {offsetof(struct cogmaster, gun_stats), sizeof(struct cogmaster__gun_stats),
     "the sensor cost counters, never saved"},
    {offsetof(struct cogmaster, diag_stats), sizeof(struct cogmaster__diag_stats),
     "the diagnostic write counter, never saved"},
    {offsetof(struct cogmaster, table_device),
     offsetof(struct cogmaster, synth) - offsetof(struct cogmaster, table_device),
     "the derived table defaults and their alignment"},
    {offsetof(struct cogmaster, synth) + offsetof(struct cogmaster__synth, ring),
     sizeof(((struct cogmaster__synth *)0)->ring),
     "the ring slots not at or after head; the saved slots are zeroed on apply"},
    {offsetof(struct cogmaster, synth) + offsetof(struct cogmaster__synth, pcm_frames), 16u,
     "the PCM queue position and trace counters, zeroed on apply"},
    {offsetof(struct cogmaster, synth) + offsetof(struct cogmaster__synth, stats),
     sizeof(struct cogmaster__synth_stats), "the synthesiser cost counters, never saved"},
    {offsetof(struct cogmaster, synth) + offsetof(struct cogmaster__synth, pcm),
     sizeof(((struct cogmaster__synth *)0)->pcm), "the undrained PCM the host owns"},
    {offsetof(struct cogmaster, psg) + offsetof(struct cogmaster__psg, latch) + 1u,
     sizeof(struct cogmaster__psg) - offsetof(struct cogmaster__psg, latch) - 1u,
     "the PSG's tail padding"},
    {offsetof(struct cogmaster, eeprom) + 7u, 1u, "the 93C46 block's tail padding"},
    {offsetof(struct cogmaster, opll), sizeof(struct cogmaster__opll),
     "the YM2413 block's registers and slot padding, covered by the round-trip and fork"},
    {offsetof(struct cogmaster, trace_cap),
     offsetof(struct cogmaster, trace_log) - offsetof(struct cogmaster, trace_cap),
     "the trace capacity and its alignment"},
    {offsetof(struct cogmaster, trace_log), sizeof(void *), "the host's trace log pointer"},
    {offsetof(struct cogmaster, field) +
         (size_t)(COGMASTER__FIELD_H + 1u) * COGMASTER__FIELD_W * sizeof(uint16_t),
     (size_t)(COGMASTER__FIELD_MAX_H - (COGMASTER__FIELD_H + 1u)) * COGMASTER__FIELD_W *
         sizeof(uint16_t),
     "field rows 193 to 239: derived scratch the renderer rewrites"},
    {offsetof(struct cogmaster, completed) + 8u, 24u,
     "the completed picture's par and crop, derived on apply"},
    {offsetof(struct cogmaster, lcd) + 13u, 1u, "padding after the LCD frozen flag"},
    {offsetof(struct cogmaster, lcd) + sizeof(((struct cogmaster *)0)->lcd) - 2u, 2u,
     "the LCD struct's tail padding"},
    /* The cheat table exactly: host input, never visited. A future member in
       either gap shows as a hole instead of being absorbed here. */
    {offsetof(struct cogmaster, cheats), sizeof(struct cogmaster__cheats),
     "host input, not machine state"},
    /* The gap the BIOS pointer's alignment opens after the cheat table: it is
       not state, and a future member there shows as a hole. */
    {offsetof(struct cogmaster, cheats) + sizeof(struct cogmaster__cheats),
     offsetof(struct cogmaster, bios) -
         (offsetof(struct cogmaster, cheats) + sizeof(struct cogmaster__cheats)),
     "padding before the BIOS pointer's alignment"},
    {offsetof(struct cogmaster, bios), sizeof(((struct cogmaster *)0)->bios),
     "the BIOS image bytes, size and CRC are firmware; the three page registers are visited by "
     "the state pass"},
    {offsetof(struct cogmaster, bios) + sizeof(((struct cogmaster *)0)->bios),
     COVER_BYTES - (offsetof(struct cogmaster, bios) + sizeof(((struct cogmaster *)0)->bios)),
     "the struct's tail padding, alignment after the last member"},
    {offsetof(struct cogmaster, vdp) + 1u, 1u, "padding after vdp.height"},
    {offsetof(struct cogmaster, bus) + offsetof(struct cogmaster__bus, data) + 1u,
     sizeof(struct cogmaster__bus) - offsetof(struct cogmaster__bus, data) - 1u,
     "the bus's tail padding"},
};

/* The first byte not covered, or n. */
static size_t cover_first_hole(const uint8_t *covered, size_t n)
{
    for (size_t i = 0u; i < n; i++) {
        if (covered[i] == 0u) {
            return i;
        }
    }
    return n;
}

/* Records m and marks every visited instance byte, failing on an empty or
   outside interval or an overlap within this one pass. */
static void cover_collect(const cogmaster *m)
{
    memset(cover_seen, 0, sizeof cover_seen);
    size_t n = cogmaster__state_record(m, recs, MAX_RECS);
    if (n == 0u || n >= MAX_RECS) {
        fprintf(stderr, "coverage: the record returned %zu fields\n", n);
        check_failures++;
        return;
    }
    recs[n].name = NULL;
    for (size_t i = 0u; i < n; i++) {
        const struct cogmaster__state_field *f = &recs[i];
        if (f->width == 0u) {
            fprintf(stderr, "coverage: empty interval %s\n", f->name);
            check_failures++;
            continue;
        }
        if (f->addr == UINT32_MAX) {
            continue; /* a header-only byte with no instance field */
        }
        if ((uint64_t)f->addr + f->width > COVER_BYTES) {
            fprintf(stderr, "coverage: %s lies outside the struct\n", f->name);
            check_failures++;
            continue;
        }
        for (uint32_t b = 0u; b < f->width; b++) {
            size_t at = (size_t)f->addr + b;
            if (cover_seen[at] != 0u) {
                fprintf(stderr, "coverage: %s overlaps at byte %zu\n", f->name, at);
                check_failures++;
            }
            cover_seen[at] = 1u;
            cover_touched[at] = 1u;
        }
    }
}

static cogmaster *cover_instance(const struct scenario *sc, const char *dir)
{
    size_t n = 0u;
    const uint8_t *img = NULL;
    if (sc->fixture != NULL) {
        if (!read_image(dir, sc->fixture, &n)) {
            return NULL;
        }
        img = image_buf;
    }
    return make_instance(sc, img, n);
}

static void coverage(const char *dir)
{
    /* The checker must be able to fail: a cleared byte in a synthetic map is
       named by its offset. */
    uint8_t synth[8];
    memset(synth, 1, sizeof synth);
    synth[3] = 0u;
    CHECK_EQ_U64(cover_first_hole(synth, sizeof synth), 3u);
    synth[3] = 1u;
    CHECK_EQ_U64(cover_first_hole(synth, sizeof synth), sizeof synth);

    memset(cover_touched, 0, sizeof cover_touched);

    /* The test card covers the shared state, and proves the three pixel
       buffers are one entry each with the aggregate width. */
    cogmaster *m = cover_instance(&scenarios[0], dir);
    if (m == NULL) {
        return;
    }
    cover_collect(m);
    size_t n = cogmaster__state_record(m, recs, MAX_RECS);
    if (n == 0u || n >= MAX_RECS) {
        cogmaster_destroy(m);
        return;
    }
    recs[n].name = NULL;
    const struct cogmaster__state_field *fp = find_field("field_pixel");
    const struct cogmaster__state_field *cp = find_field("completed_pixel");
    const struct cogmaster__state_field *lp = find_field("lcd_pixel");
    CHECK(fp != NULL && fp->width == (COGMASTER__FIELD_H + 1u) * COGMASTER__FIELD_W * 2u);
    CHECK(cp != NULL && cp->width == COGMASTER__FIELD_MAX_H * COGMASTER__FIELD_W * 2u);
    CHECK(lp != NULL && lp->width == 144u * 160u * 2u);
    cogmaster_destroy(m);

    /* Device blocks the test card does not reach: the FM unit, the EEPROM
       board and a Korean board's extra mapper registers. */
    static const struct scenario cover_cases[] = {
        {"cover-jp-fm", NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_JAPAN, COGMASTER_TV_NTSC,
         KIND_PLAIN, 0, 0, 0, 0u},
        {"cover-gg", "boot_to_play.gg", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO,
         COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 0, 0u},
        {"cover-eeprom", "eeprom.gg", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO,
         COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 0, 0u},
        {"cover-korean", "mapper_korean.sms", COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO,
         COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 0, 0u},
    };
    for (size_t i = 0u; i < sizeof cover_cases / sizeof cover_cases[0]; i++) {
        cogmaster *c = cover_instance(&cover_cases[i], dir);
        if (c != NULL) {
            cover_collect(c);
            cogmaster_destroy(c);
        }
    }

    for (size_t i = 0u; i < sizeof cover_allowlist / sizeof cover_allowlist[0]; i++) {
        const struct cover_allow *a = &cover_allowlist[i];
        if (a->off + a->len > COVER_BYTES) {
            fprintf(stderr, "coverage: allowlist entry %s is outside the struct\n", a->why);
            check_failures++;
            continue;
        }
        for (size_t b = 0u; b < a->len; b++) {
            cover_touched[a->off + b] = 1u;
        }
    }
    size_t at = 0u;
    while (at < COVER_BYTES) {
        if (cover_touched[at] != 0u) {
            at++;
            continue;
        }
        size_t start = at;
        while (at < COVER_BYTES && cover_touched[at] == 0u) {
            at++;
        }
        fprintf(stderr, "coverage: bytes %zu..%zu of struct cogmaster are unvisited\n", start, at);
        check_failures++;
    }
}

/* ---- fork: a save at every frame equals the straight run; resave ---- */
static const struct scenario fork_scenarios[] = {
    {"fork-sms2-192", NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO,
     KIND_PLAIN, 0, 0, 1, 0u},
    {"fork-sms1-192", NULL, COGMASTER_MACHINE_SMS1, COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO,
     KIND_PLAIN, 0, 0, 1, 0u},
    {"fork-gg-native", "boot_to_play.gg", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 1, 0u},
    {"fork-gg-sms", "boot_to_play.gg", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 0, COGMASTER_VIDEO_SMS},
    {"fork-pal", NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO, COGMASTER_TV_PAL, KIND_PLAIN,
     0, 0, 1, 0u},
    {"fork-jp-fm", NULL, COGMASTER_MACHINE_SMS2, COGMASTER_REGION_JAPAN, COGMASTER_TV_NTSC,
     KIND_PLAIN, 0, 0, 1, 0u},
    {"fork-eeprom", "eeprom.gg", COGMASTER_MACHINE_GG, COGMASTER_REGION_AUTO, COGMASTER_TV_AUTO,
     KIND_PLAIN, 0, 0, 0, 0u},
    {"fork-sms2-224", "vdp_lines_224.sms", COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 0, 0u},
    {"fork-sms2-240", "vdp_lines_240.sms", COGMASTER_MACHINE_SMS2, COGMASTER_REGION_AUTO,
     COGMASTER_TV_AUTO, KIND_PLAIN, 0, 0, 1, 0u},
};

static void fork_scenario(const struct scenario *sc, const char *dir)
{
    size_t n = 0u;
    const uint8_t *img = NULL;
    if (sc->fixture != NULL) {
        if (!read_image(dir, sc->fixture, &n)) {
            return;
        }
        img = image_buf;
    }
    cogmaster *straight = make_instance(sc, img, n);
    cogmaster *fresh = make_instance(sc, img, n);
    if (straight == NULL || fresh == NULL) {
        cogmaster_destroy(straight);
        cogmaster_destroy(fresh);
        return;
    }
    /* Poison the fresh instance so a load has something to overwrite. */
    run_some(fresh, 3u);
    uint64_t alloc_base = alloc_count;
    size_t size = cogmaster_state_size(straight);
    if (size == 0u || size > PROOF_BUF) {
        require(0, sc, 0u, "the state size is unusable");
        cogmaster_destroy(straight);
        cogmaster_destroy(fresh);
        return;
    }
    for (uint32_t f = 0u; f < FRAMES; f++) {
        CHECK_EQ_U64(cogmaster_state_save(straight, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        uint64_t before = alloc_count;
        CHECK_EQ_U64(cogmaster_state_load(fresh, state_buf, size), COGMASTER_STATUS_OK);
        require(alloc_count == before, sc, f, "a state load allocated");
        uint32_t written_a = 0u, channels_a = 0u;
        uint32_t written_b = 0u, channels_b = 0u;
        run_frame_drained(straight, pcm_a, &written_a, &channels_a);
        run_frame_drained(fresh, pcm_b, &written_b, &channels_b);
        cogmaster_frame fa, fb;
        grab(straight, 0u, &fa, pic_a);
        grab(fresh, 0u, &fb, pic_c);
        require(written_a == written_b && channels_a == channels_b, sc, f,
                "the sample count after the load differs");
        require(frame_hash(&fa, pic_a) == frame_hash(&fb, pic_c), sc, f,
                "the crop after the load differs");
        require(written_a == 0u ||
                    fnv1a(pcm_a, (size_t)written_a * channels_a * sizeof pcm_a[0]) ==
                        fnv1a(pcm_b, (size_t)written_b * channels_b * sizeof pcm_b[0]),
                sc, f, "the PCM after the load differs");
    }
    require(alloc_count == alloc_base, sc, 0u, "a size, save or load allocated");
    cogmaster_destroy(straight);
    cogmaster_destroy(fresh);
}

static void fork_all(const char *dir)
{
    for (size_t i = 0u; i < sizeof fork_scenarios / sizeof fork_scenarios[0]; i++) {
        const struct scenario *sc = &fork_scenarios[i];
#if defined(COGMASTER_STATE_PROOF_SUBSET)
        if (!sc->subset) {
            continue;
        }
#endif
        fork_scenario(sc, dir);
    }
}

/* One profile or board: save, load into a fresh instance and re-save; the two
   states are byte-identical. */
static void resave_scenario(const struct scenario *sc, const char *dir)
{
    size_t n = 0u;
    const uint8_t *img = NULL;
    if (sc->fixture != NULL) {
        if (!read_image(dir, sc->fixture, &n)) {
            return;
        }
        img = image_buf;
    }
    cogmaster *a = make_instance(sc, img, n);
    cogmaster *b = make_instance(sc, img, n);
    if (a == NULL || b == NULL) {
        cogmaster_destroy(a);
        cogmaster_destroy(b);
        return;
    }
    run_some(a, 5u);
    run_some(b, 2u);
    size_t size = cogmaster_state_size(a);
    if (size == 0u || size > PROOF_BUF) {
        require(0, sc, 0u, "the state size is unusable");
        cogmaster_destroy(a);
        cogmaster_destroy(b);
        return;
    }
    CHECK_EQ_U64(cogmaster_state_save(a, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_load(b, state_buf, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_save(b, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    require(memcmp(state_buf, control_buf, size) == 0, sc, 0u,
            "a re-saved state differs from the saved one");
    cogmaster_destroy(a);
    cogmaster_destroy(b);
}

/* The instance member each omission control poisons. */
static uint8_t *omission_field(cogmaster *m, const char *name)
{
    if (strcmp(name, "vdp_buffer") == 0) {
        return &m->vdp.buffer;
    }
    if (strcmp(name, "z80_q") == 0) {
        return &m->z80.q;
    }
    if (strcmp(name, "psg_latch") == 0) {
        return &m->psg.latch;
    }
    if (strcmp(name, "bus_data") == 0) {
        return &m->bus.data;
    }
    if (strcmp(name, "mapper_bank") == 0) {
        return &m->mapper.bank[0];
    }
    if (strcmp(name, "io_ctrl") == 0) {
        return &m->io.io_ctrl;
    }
    return NULL;
}

/* The six poison controls, one per device. Poisoning the fresh target's field
   before a load must be overwritten by the saved value, and a mutated in-range
   value in the blob must survive the load and make the re-saved state differ.
   A visit removed from APPLY leaves the poison and fails both checks. */
static void omission_controls(const char *dir)
{
    static const struct scenario sc = {"omit-mapper-codemasters",
                                       "mapper_codemasters.sms",
                                       COGMASTER_MACHINE_SMS2,
                                       COGMASTER_REGION_AUTO,
                                       COGMASTER_TV_AUTO,
                                       KIND_PLAIN,
                                       0,
                                       0,
                                       0,
                                       0u};
    static const char *const names[] = {"vdp_buffer", "z80_q",       "psg_latch",
                                        "bus_data",   "mapper_bank", "io_ctrl"};
    size_t n = 0u;
    if (!read_image(dir, sc.fixture, &n)) {
        return;
    }
    cogmaster *straight = make_instance(&sc, image_buf, n);
    if (straight == NULL) {
        return;
    }
    /* Enough frames that every controlled field holds a real value. */
    run_some(straight, 60u);
    size_t size = cogmaster_state_size(straight);
    if (size == 0u || size > PROOF_BUF) {
        cogmaster_destroy(straight);
        return;
    }
    CHECK_EQ_U64(cogmaster_state_save(straight, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    size_t recn = cogmaster__state_record(straight, recs, MAX_RECS);
    if (recn == 0u || recn >= MAX_RECS) {
        cogmaster_destroy(straight);
        return;
    }
    recs[recn].name = NULL;
    for (size_t i = 0u; i < sizeof names / sizeof names[0]; i++) {
        const struct cogmaster__state_field *fd = find_field(names[i]);
        cogmaster *ctl = make_instance(&sc, image_buf, n);
        if (fd == NULL || ctl == NULL) {
            cogmaster_destroy(ctl);
            continue;
        }
        run_some(ctl, 2u);
        uint8_t *live = omission_field(ctl, names[i]);
        if (live == NULL) {
            cogmaster_destroy(ctl);
            continue;
        }
        uint64_t saved = state_buf[fd->offset];
        *live = (uint8_t)(saved ^ 0xA5u);
        CHECK_EQ_U64(cogmaster_state_load(ctl, state_buf, size), COGMASTER_STATUS_OK);
        if (*live != (uint8_t)saved) {
            fprintf(stderr, "omission %s: the saved value did not win\n", names[i]);
            check_failures++;
        }
        CHECK_EQ_U64(cogmaster_state_save(ctl, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        if (memcmp(state_buf, control_buf, size) != 0) {
            fprintf(stderr, "omission %s: the re-saved state differs\n", names[i]);
            check_failures++;
        }
        /* Mutate the field in the blob to a different in-range value. */
        uint64_t lo = fd->min, hi = fd->max, d = saved;
        if (saved < hi) {
            d = saved + 1u;
        } else if (saved > lo) {
            d = saved - 1u;
        } else {
            fprintf(stderr, "omission %s: the field cannot change\n", names[i]);
            check_failures++;
            cogmaster_destroy(ctl);
            continue;
        }
        memcpy(control_buf, state_buf, size);
        put_le(control_buf + fd->offset, d, fd->width);
        cogmaster__state_seal(control_buf, size);
        cogmaster_status st = cogmaster_state_load(ctl, control_buf, size);
        if (st != COGMASTER_STATUS_OK) {
            fprintf(stderr, "omission %s: the mutated state was refused\n", names[i]);
            check_failures++;
        } else if (*live != (uint8_t)d) {
            fprintf(stderr, "omission %s: the mutated value did not load\n", names[i]);
            check_failures++;
        }
        CHECK_EQ_U64(cogmaster_state_save(ctl, file_bytes, PROOF_BUF), COGMASTER_STATUS_OK);
        if (memcmp(state_buf, file_bytes, size) == 0) {
            fprintf(stderr, "omission %s: the mutated state re-saves unchanged\n", names[i]);
            check_failures++;
        }
        cogmaster_destroy(ctl);
    }
    cogmaster_destroy(straight);
}

static void resave_equal(const char *dir)
{
    for (size_t i = 0u; i < sizeof fork_scenarios / sizeof fork_scenarios[0]; i++) {
        resave_scenario(&fork_scenarios[i], dir);
    }
    omission_controls(dir);
}

/* A host preallocates a 16-slot ring from the state size, saves at every
   frame boundary, and replays 1 to 16 steps back from each checked frame.
   The replay must land on the same picture and drained PCM as the straight
   run, and the loop must call the allocator zero times. */
static void rewind_testcard(void)
{
    const struct scenario *sc = &scenarios[0]; /* sms2-testcard-192 */
    cogmaster *straight = make_instance(sc, NULL, 0u);
    cogmaster *replay = make_instance(sc, NULL, 0u);
    if (straight == NULL || replay == NULL) {
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }
    size_t size = cogmaster_state_size(straight);
    if (size == 0u || size > PROOF_BUF) {
        require(0, sc, 0u, "the state size is unusable");
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }
    /* The ring is allocated once, before the measured loop, through the
       caller's allocator, exactly as a host would allocate it. */
    uint8_t *ring = proof_alloc(NULL, (size_t)REWIND_SLOTS * size);
    if (ring == NULL) {
        require(0, sc, 0u, "the rewind ring could not be allocated");
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }

    /* Run to frame 32, draining each frame as a host does. */
    run_some(straight, 32u);

    uint64_t alloc_loop_start = alloc_count;
    /* Warm-up: save the boundary state at frame 32 to 47 so the ring holds a
       full 16-slot window before the first checked replay. */
    for (uint32_t f = 32u; f < 32u + REWIND_SLOTS; f++) {
        uint8_t *slot = ring + (size_t)(f % REWIND_SLOTS) * size;
        CHECK_EQ_U64(cogmaster_state_save(straight, slot, size), COGMASTER_STATUS_OK);
        uint32_t written = 0u, channels = 0u;
        run_frame_drained(straight, pcm_a, &written, &channels);
    }

    /* Checked frames: at frame `f` the ring holds boundaries f-15 to f. */
    for (uint32_t f = 32u + REWIND_SLOTS; f < 32u + 2u * REWIND_SLOTS; f++) {
        uint8_t *slot = ring + (size_t)(f % REWIND_SLOTS) * size;
        CHECK_EQ_U64(cogmaster_state_save(straight, slot, size), COGMASTER_STATUS_OK);
        uint32_t written_a = 0u, channels_a = 0u;
        run_frame_drained(straight, pcm_a, &written_a, &channels_a);
        cogmaster_frame fa;
        grab(straight, 0u, &fa, pic_a);
        uint64_t want_crop = frame_hash(&fa, pic_a);
        uint64_t want_pcm = pcm_hash(pcm_a, written_a, channels_a);
        for (uint32_t back = 1u; back <= REWIND_SLOTS; back++) {
            const uint8_t *from = ring + (size_t)((f + 1u - back) % REWIND_SLOTS) * size;
            CHECK_EQ_U64(cogmaster_state_load(replay, from, size), COGMASTER_STATUS_OK);
            uint32_t written_b = 0u, channels_b = 0u;
            for (uint32_t step = 0u; step < back; step++) {
                run_frame_drained(replay, pcm_b, &written_b, &channels_b);
            }
            cogmaster_frame fb;
            grab(replay, 0u, &fb, pic_b);
            require(frame_hash(&fb, pic_b) == want_crop, sc, f,
                    "a rewind replay showed a different picture");
            require(pcm_hash(pcm_b, written_b, channels_b) == want_pcm, sc, f,
                    "a rewind replay produced different PCM");
        }
    }

    if (alloc_count != alloc_loop_start) {
        fprintf(stderr, "rewind: the loop called the allocator %llu times\n",
                (unsigned long long)(alloc_count - alloc_loop_start));
        check_failures++;
    }
    proof_free(NULL, ring, (size_t)REWIND_SLOTS * size);
    cogmaster_destroy(straight);
    cogmaster_destroy(replay);
}

/* Run-ahead in both host modes. Each iteration runs the straight frame for
   the reference, then in single-instance mode saves, runs one speculative
   frame, loads back and runs the real frame, and in second-instance mode
   loads the saved state into a second instance for the speculative frame. The
   speculative step must stop at exactly one frame, its audio is drained, and
   the real frame must equal the straight run on picture and PCM. */
static void runahead_testcard(void)
{
    const struct scenario *sc = &scenarios[0]; /* sms2-testcard-192 */
    cogmaster *straight = make_instance(sc, NULL, 0u);
    cogmaster *single = make_instance(sc, NULL, 0u);
    cogmaster *host = make_instance(sc, NULL, 0u);
    cogmaster *second = make_instance(sc, NULL, 0u);
    if (straight == NULL || single == NULL || host == NULL || second == NULL) {
        cogmaster_destroy(straight);
        cogmaster_destroy(single);
        cogmaster_destroy(host);
        cogmaster_destroy(second);
        return;
    }
    size_t size = cogmaster_state_size(straight);
    if (size == 0u || size > PROOF_BUF || cogmaster_state_size(single) != size ||
        cogmaster_state_size(host) != size || cogmaster_state_size(second) != size) {
        require(0, sc, 0u, "the four instances do not share one state size");
        cogmaster_destroy(straight);
        cogmaster_destroy(single);
        cogmaster_destroy(host);
        cogmaster_destroy(second);
        return;
    }

    uint64_t alloc_loop_start = alloc_count;
    for (uint32_t f = 0u; f < RUNAHEAD_FRAMES; f++) {
        uint32_t written_a = 0u, channels_a = 0u;
        run_frame_drained(straight, pcm_a, &written_a, &channels_a);
        cogmaster_frame fa;
        grab(straight, 0u, &fa, pic_a);
        uint64_t want_crop = frame_hash(&fa, pic_a);
        uint64_t want_pcm = pcm_hash(pcm_a, written_a, channels_a);

        /* Single-instance: save, speculate, roll back, then run for real. */
        CHECK_EQ_U64(cogmaster_state_save(single, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        uint32_t stop = UINT32_MAX;
        uint32_t written_s = 0u, channels_s = 0u;
        run_frame_drained_stop(single, pcm_c, &written_s, &channels_s, &stop);
        require(stop == COGMASTER_STOP_FRAME, sc, f,
                "a single-instance speculative step ran past one frame");
        CHECK_EQ_U64(cogmaster_state_load(single, state_buf, size), COGMASTER_STATUS_OK);
        uint32_t written_b = 0u, channels_b = 0u;
        run_frame_drained(single, pcm_b, &written_b, &channels_b);
        cogmaster_frame fb;
        grab(single, 0u, &fb, pic_b);
        require(frame_hash(&fb, pic_b) == want_crop, sc, f,
                "the single-instance real frame showed a different picture");
        require(pcm_hash(pcm_b, written_b, channels_b) == want_pcm, sc, f,
                "the single-instance real frame produced different PCM");

        /* Second-instance: the speculative frame runs on a second instance. */
        CHECK_EQ_U64(cogmaster_state_save(host, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(second, control_buf, size), COGMASTER_STATUS_OK);
        uint32_t stop2 = UINT32_MAX;
        uint32_t written_s2 = 0u, channels_s2 = 0u;
        run_frame_drained_stop(second, pcm_c, &written_s2, &channels_s2, &stop2);
        require(stop2 == COGMASTER_STOP_FRAME, sc, f,
                "a second-instance speculative step ran past one frame");
        uint32_t written_h = 0u, channels_h = 0u;
        run_frame_drained(host, pcm_b, &written_h, &channels_h);
        cogmaster_frame fh;
        grab(host, 0u, &fh, pic_b);
        require(frame_hash(&fh, pic_b) == want_crop, sc, f,
                "the second-instance real frame showed a different picture");
        require(pcm_hash(pcm_b, written_h, channels_h) == want_pcm, sc, f,
                "the second-instance real frame produced different PCM");
    }

    if (alloc_count != alloc_loop_start) {
        fprintf(stderr, "runahead: the loop called the allocator %llu times\n",
                (unsigned long long)(alloc_count - alloc_loop_start));
        check_failures++;
    }
    cogmaster_destroy(straight);
    cogmaster_destroy(single);
    cogmaster_destroy(host);
    cogmaster_destroy(second);
}

#define XT_CODE_OFFSET 0x0300u
#define XT_REWIND_SLOTS 4u
#define XT_REWIND_WARM 4u
#define XT_REWIND_CHECK 8u
#define XT_RUNAHEAD_FRAMES 8u

static const struct scenario cheat_xt_scenario = {"cheat-xt-sms2",
                                                  "cheat_xt.sms",
                                                  COGMASTER_MACHINE_SMS2,
                                                  COGMASTER_REGION_AUTO,
                                                  COGMASTER_TV_AUTO,
                                                  KIND_PLAIN,
                                                  0,
                                                  0,
                                                  0,
                                                  0u};

/* Adds the one X-Terminator code the replay arms share: address $C300, data
   $42, no compare. The fixture's handler reads that byte and paints CRAM from
   it, so the picture follows the write. */
static int add_xt_code(cogmaster *m)
{
    cogmaster_cheat c;
    memset(&c, 0, sizeof c);
    c.size = (uint32_t)sizeof c;
    c.address = 0xC300u;
    c.compare = COGMASTER_CHEAT_ANY;
    c.data = 0x42u;
    c.kind = COGMASTER_CHEAT_KIND_X_TERMINATOR;
    return cogmaster_cheat_add(m, &c) == COGMASTER_STATUS_OK;
}

/* The owned fixture's replay arm: a straight run and a replay over the same
   image with the same constant X-Terminator set. Every load re-applies the
   code byte before the replayed frame, and the replayed picture equals the
   straight run. The fixture is silent, so the PCM drain is empty on both sides
   and the picture carries the replay proof. */
static void rewind_xt(const char *dir)
{
    size_t n = 0u;
    if (!read_image(dir, cheat_xt_scenario.fixture, &n)) {
        return;
    }
    cogmaster *straight = make_instance(&cheat_xt_scenario, image_buf, n);
    cogmaster *replay = make_instance(&cheat_xt_scenario, image_buf, n);
    if (straight == NULL || replay == NULL) {
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }
    if (!add_xt_code(straight) || !add_xt_code(replay)) {
        require(0, &cheat_xt_scenario, 0u, "the X-Terminator code was refused");
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }
    uint8_t *straight_ram = NULL;
    uint8_t *replay_ram = NULL;
    size_t straight_len = 0u, replay_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(straight, &straight_ram, &straight_len),
                 COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(replay, &replay_ram, &replay_len), COGMASTER_STATUS_OK);
    CHECK(straight_ram != NULL && replay_ram != NULL);
    CHECK(straight_len > XT_CODE_OFFSET && replay_len > XT_CODE_OFFSET);
    size_t size = cogmaster_state_size(straight);
    if (size == 0u || size > PROOF_BUF || cogmaster_state_size(replay) != size) {
        require(0, &cheat_xt_scenario, 0u, "the state size is unusable");
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }
    uint8_t *ring = proof_alloc(NULL, (size_t)XT_REWIND_SLOTS * size);
    if (ring == NULL) {
        require(0, &cheat_xt_scenario, 0u, "the rewind ring could not be allocated");
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }

    run_some(straight, 16u);

    /* Every ring state is saved after the fixture's first interrupt has already
       written $42 to the code address, so loading a slot cannot show the
       re-apply on its own. The scratch state below clears the restored byte
       before the load, so only the load's re-apply can put the code byte back. */
    uint8_t *scratch = proof_alloc(NULL, size);
    if (scratch == NULL) {
        require(0, &cheat_xt_scenario, 0u, "the scratch state could not be allocated");
        proof_free(NULL, ring, (size_t)XT_REWIND_SLOTS * size);
        cogmaster_destroy(straight);
        cogmaster_destroy(replay);
        return;
    }

    uint64_t alloc_loop_start = alloc_count;
    for (uint32_t f = 16u; f < 16u + XT_REWIND_WARM; f++) {
        uint8_t *slot = ring + (size_t)(f % XT_REWIND_SLOTS) * size;
        CHECK_EQ_U64(cogmaster_state_save(straight, slot, size), COGMASTER_STATUS_OK);
        uint32_t written = 0u, channels = 0u;
        run_frame_drained(straight, pcm_a, &written, &channels);
    }

    /* xt-rewind-reapply: load the newest saved slot, clear the restored code
       byte in the instance, save that state and load it back. The saved slot
       already holds $42, so only this sentinel state can show the re-apply. */
    const uint8_t *newest = ring + (size_t)((16u + XT_REWIND_WARM - 1u) % XT_REWIND_SLOTS) * size;
    CHECK_EQ_U64(cogmaster_state_load(replay, newest, size), COGMASTER_STATUS_OK);
    replay_ram[XT_CODE_OFFSET] = 0x00u;
    CHECK_EQ_U64(cogmaster_state_save(replay, scratch, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_load(replay, scratch, size), COGMASTER_STATUS_OK);
    require(replay_ram[XT_CODE_OFFSET] == 0x42u, &cheat_xt_scenario, 0u,
            "the load did not re-apply the code byte to a state that held a sentinel");

    for (uint32_t f = 16u + XT_REWIND_WARM; f < 16u + XT_REWIND_WARM + XT_REWIND_CHECK; f++) {
        uint8_t *slot = ring + (size_t)(f % XT_REWIND_SLOTS) * size;
        CHECK_EQ_U64(cogmaster_state_save(straight, slot, size), COGMASTER_STATUS_OK);
        uint32_t written_a = 0u, channels_a = 0u;
        run_frame_drained(straight, pcm_a, &written_a, &channels_a);
        cogmaster_frame fa;
        grab(straight, 0u, &fa, pic_a);
        uint64_t want_crop = frame_hash(&fa, pic_a);
        uint64_t want_pcm = pcm_hash(pcm_a, written_a, channels_a);
        for (uint32_t back = 1u; back <= XT_REWIND_SLOTS; back++) {
            const uint8_t *from = ring + (size_t)((f + 1u - back) % XT_REWIND_SLOTS) * size;
            CHECK_EQ_U64(cogmaster_state_load(replay, from, size), COGMASTER_STATUS_OK);
            uint32_t written_b = 0u, channels_b = 0u;
            for (uint32_t step = 0u; step < back; step++) {
                run_frame_drained(replay, pcm_b, &written_b, &channels_b);
            }
            cogmaster_frame fb;
            grab(replay, 0u, &fb, pic_b);
            require(frame_hash(&fb, pic_b) == want_crop, &cheat_xt_scenario, f,
                    "a rewind replay showed a different picture");
            require(pcm_hash(pcm_b, written_b, channels_b) == want_pcm, &cheat_xt_scenario, f,
                    "a rewind replay produced different PCM");
        }
    }

    if (alloc_count != alloc_loop_start) {
        fprintf(stderr, "rewind: the loop called the allocator %llu times\n",
                (unsigned long long)(alloc_count - alloc_loop_start));
        check_failures++;
    }
    require(straight_ram[XT_CODE_OFFSET] == 0x42u, &cheat_xt_scenario, 0u,
            "the straight run's byte is not the code's data");
    proof_free(NULL, scratch, size);
    proof_free(NULL, ring, (size_t)XT_REWIND_SLOTS * size);
    cogmaster_destroy(straight);
    cogmaster_destroy(replay);
}

/* The owned fixture's run-ahead arm: every instance receives the same constant
   X-Terminator set, each rollback and second-instance load re-applies the code
   byte before the real frame, and both host modes equal the straight run. The
   fixture is silent, so the PCM drain is empty on both sides and the picture
   carries the replay proof. */
static void runahead_xt(const char *dir)
{
    size_t n = 0u;
    if (!read_image(dir, cheat_xt_scenario.fixture, &n)) {
        return;
    }
    cogmaster *straight = make_instance(&cheat_xt_scenario, image_buf, n);
    cogmaster *single = make_instance(&cheat_xt_scenario, image_buf, n);
    cogmaster *host = make_instance(&cheat_xt_scenario, image_buf, n);
    cogmaster *second = make_instance(&cheat_xt_scenario, image_buf, n);
    if (straight == NULL || single == NULL || host == NULL || second == NULL) {
        cogmaster_destroy(straight);
        cogmaster_destroy(single);
        cogmaster_destroy(host);
        cogmaster_destroy(second);
        return;
    }
    if (!add_xt_code(straight) || !add_xt_code(single) || !add_xt_code(host) ||
        !add_xt_code(second)) {
        require(0, &cheat_xt_scenario, 0u, "the X-Terminator code was refused");
        cogmaster_destroy(straight);
        cogmaster_destroy(single);
        cogmaster_destroy(host);
        cogmaster_destroy(second);
        return;
    }
    uint8_t *single_ram = NULL;
    uint8_t *second_ram = NULL;
    size_t single_len = 0u, second_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(single, &single_ram, &single_len), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(second, &second_ram, &second_len), COGMASTER_STATUS_OK);
    CHECK(single_ram != NULL && second_ram != NULL);
    CHECK(single_len > XT_CODE_OFFSET && second_len > XT_CODE_OFFSET);
    size_t size = cogmaster_state_size(straight);
    if (size == 0u || size > PROOF_BUF || cogmaster_state_size(single) != size ||
        cogmaster_state_size(host) != size || cogmaster_state_size(second) != size) {
        require(0, &cheat_xt_scenario, 0u, "the four instances do not share one state size");
        cogmaster_destroy(straight);
        cogmaster_destroy(single);
        cogmaster_destroy(host);
        cogmaster_destroy(second);
        return;
    }

    uint64_t alloc_loop_start = alloc_count;
    for (uint32_t f = 0u; f < XT_RUNAHEAD_FRAMES; f++) {
        uint32_t written_a = 0u, channels_a = 0u;
        run_frame_drained(straight, pcm_a, &written_a, &channels_a);
        cogmaster_frame fa;
        grab(straight, 0u, &fa, pic_a);
        uint64_t want_crop = frame_hash(&fa, pic_a);
        uint64_t want_pcm = pcm_hash(pcm_a, written_a, channels_a);

        CHECK_EQ_U64(cogmaster_state_save(single, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        uint32_t stop = UINT32_MAX;
        uint32_t written_s = 0u, channels_s = 0u;
        run_frame_drained_stop(single, pcm_c, &written_s, &channels_s, &stop);
        require(stop == COGMASTER_STOP_FRAME, &cheat_xt_scenario, f,
                "a single-instance speculative step ran past one frame");
        CHECK_EQ_U64(cogmaster_state_load(single, state_buf, size), COGMASTER_STATUS_OK);
        /* xt-runahead */
        require(single_ram[XT_CODE_OFFSET] == 0x42u, &cheat_xt_scenario, f,
                "the rollback load did not re-apply the code byte");
        uint32_t written_b = 0u, channels_b = 0u;
        run_frame_drained(single, pcm_b, &written_b, &channels_b);
        cogmaster_frame fb;
        grab(single, 0u, &fb, pic_b);
        require(frame_hash(&fb, pic_b) == want_crop, &cheat_xt_scenario, f,
                "the single-instance real frame showed a different picture");
        require(pcm_hash(pcm_b, written_b, channels_b) == want_pcm, &cheat_xt_scenario, f,
                "the single-instance real frame produced different PCM");

        CHECK_EQ_U64(cogmaster_state_save(host, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(second, control_buf, size), COGMASTER_STATUS_OK);
        require(second_ram[XT_CODE_OFFSET] == 0x42u, &cheat_xt_scenario, f,
                "the second-instance load did not re-apply the code byte");
        uint32_t stop2 = UINT32_MAX;
        uint32_t written_s2 = 0u, channels_s2 = 0u;
        run_frame_drained_stop(second, pcm_c, &written_s2, &channels_s2, &stop2);
        require(stop2 == COGMASTER_STOP_FRAME, &cheat_xt_scenario, f,
                "a second-instance speculative step ran past one frame");
        uint32_t written_h = 0u, channels_h = 0u;
        run_frame_drained(host, pcm_b, &written_h, &channels_h);
        cogmaster_frame fh;
        grab(host, 0u, &fh, pic_b);
        require(frame_hash(&fh, pic_b) == want_crop, &cheat_xt_scenario, f,
                "the second-instance real frame showed a different picture");
        require(pcm_hash(pcm_b, written_h, channels_h) == want_pcm, &cheat_xt_scenario, f,
                "the second-instance real frame produced different PCM");
    }

    if (alloc_count != alloc_loop_start) {
        fprintf(stderr, "runahead: the loop called the allocator %llu times\n",
                (unsigned long long)(alloc_count - alloc_loop_start));
        check_failures++;
    }
    cogmaster_destroy(straight);
    cogmaster_destroy(single);
    cogmaster_destroy(host);
    cogmaster_destroy(second);
}

/* The shipped test-card equality first, then the owned fixture's constant-set
   replay. */
static void rewind_case(const char *dir)
{
    rewind_testcard();
    rewind_xt(dir);
}

static void runahead_case(const char *dir)
{
    runahead_testcard();
    runahead_xt(dir);
}

/* The save and load cost read: an unregistered case the hosted perf job runs
   under Cachegrind. It asserts only the pinned size; the times are the host's
   monotonic clock and are a report, never a CI assertion. Argument order:
   core.state.cost <fixture_dir> <save|both> <count>. */
static void cost_case(const char *dir, const char *mode, uint32_t count)
{
    (void)dir; /* the test card needs no fixture */
    int both = strcmp(mode, "both") == 0;
    if (!both && strcmp(mode, "save") != 0) {
        fprintf(stderr, "cost: mode must be save or both\n");
        check_failures++;
        return;
    }
    cogmaster *m = make_instance(&scenarios[0], NULL, 0u);
    if (m == NULL) {
        return;
    }
    run_frame_silent(m);
    run_frame_silent(m);
    size_t size = cogmaster_state_size(m);
    CHECK_EQ_U64(size, STATE_TESTCARD_SMS2_SIZE);
    printf("state_cost bytes=%zu\n", size);
    /* The SG-1000 family's measured sizes beside the SMS 2's: 1 KiB of work
       RAM on the SG-1000 and 2 KiB on the SC-3000. */
    const struct scenario sg = {"sg1000-testcard",
                                NULL,
                                COGMASTER_MACHINE_SG1000,
                                COGMASTER_REGION_AUTO,
                                COGMASTER_TV_AUTO,
                                KIND_PLAIN,
                                0,
                                0,
                                0,
                                0u};
    const struct scenario sc = {"sc3000-testcard",
                                NULL,
                                COGMASTER_MACHINE_SC3000,
                                COGMASTER_REGION_AUTO,
                                COGMASTER_TV_AUTO,
                                KIND_PLAIN,
                                0,
                                0,
                                0,
                                0u};
    cogmaster *sgm = make_instance(&sg, NULL, 0u);
    cogmaster *scm = make_instance(&sc, NULL, 0u);
    if (sgm != NULL) {
        CHECK_EQ_U64(cogmaster_state_size(sgm), STATE_TESTCARD_SG1000_SIZE);
    }
    if (scm != NULL) {
        CHECK_EQ_U64(cogmaster_state_size(scm), STATE_TESTCARD_SC3000_SIZE);
    }
    cogmaster_destroy(sgm);
    cogmaster_destroy(scm);
    uint64_t save_ns = 0u;
    uint64_t load_ns = 0u;
    uint64_t start = cogmaster__clock_ns();
    for (uint32_t i = 0u; i < count; i++) {
        CHECK_EQ_U64(cogmaster_state_save(m, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    }
    uint64_t end = cogmaster__clock_ns();
    save_ns = end - start;
    if (both) {
        start = cogmaster__clock_ns();
        for (uint32_t i = 0u; i < count; i++) {
            CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
        }
        end = cogmaster__clock_ns();
        load_ns = end - start;
        printf("state_cost bytes=%zu save_us=%llu load_us=%llu\n", size,
               (unsigned long long)(save_ns / 1000u), (unsigned long long)(load_ns / 1000u));
    } else {
        printf("state_cost bytes=%zu save_us=%llu\n", size, (unsigned long long)(save_ns / 1000u));
    }
    fflush(stdout);
    cogmaster_destroy(m);
}

static const struct scenario cheat_scenario = {"cheat-sms2",
                                               "boot_to_play.sms",
                                               COGMASTER_MACHINE_SMS2,
                                               COGMASTER_REGION_AUTO,
                                               COGMASTER_TV_AUTO,
                                               KIND_PLAIN,
                                               0,
                                               0,
                                               0,
                                               0u};

/* A code is host configuration, not machine state. Two states saved from one
   instance, one before and one after a code is added with no frame between,
   are byte-identical; the size and format do not move; a load leaves the
   table in force and a code-free instance's blob equals the saved one. */
static void cheat_not_saved(const char *dir)
{
    size_t n = 0u;
    if (!read_image(dir, cheat_scenario.fixture, &n)) {
        return;
    }
    cogmaster *m = make_instance(&cheat_scenario, image_buf, n);
    if (m == NULL) {
        return;
    }
    run_some(m, 60u);
    size_t size = cogmaster_state_size(m);
    if (size == 0u || size > PROOF_BUF) {
        require(0, &cheat_scenario, 0u, "the state size is unusable");
        cogmaster_destroy(m);
        return;
    }
    CHECK_EQ_U64(cogmaster_state_save(m, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);

    const uint32_t addr = 0x0100u;
    uint32_t byte = cogmaster_peek(m, COGMASTER_SPACE_BUS, addr);
    CHECK(byte <= 0xFFu);
    cogmaster_cheat c;
    memset(&c, 0, sizeof c);
    c.size = (uint32_t)sizeof c;
    c.address = (uint16_t)addr;
    c.compare = COGMASTER_CHEAT_ANY;
    c.data = (uint8_t)(byte ^ 0xFFu);
    CHECK_EQ_U64(cogmaster_cheat_add(m, &c), COGMASTER_STATUS_OK);

    /* State B, saved without running a frame, must equal state A. */
    CHECK_EQ_U64(cogmaster_state_save(m, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    CHECK(memcmp(state_buf, control_buf, size) == 0);
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    /* A load changes no registration: the code still substitutes and a save
       after the load still equals A. */
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, addr), c.data);
    CHECK_EQ_U64(cogmaster_state_save(m, file_bytes, PROOF_BUF), COGMASTER_STATUS_OK);
    CHECK(memcmp(state_buf, file_bytes, size) == 0);

    /* The writable RAM the CPU reads is the accessor's pointer. The XT code
       names $C300 and the PAR code below names $C100, so offset $0300 and
       offset $0100 are the bytes each code owns. */
    uint8_t *ram = NULL;
    size_t ram_length = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &ram, &ram_length), COGMASTER_STATUS_OK);
    CHECK(ram != NULL);
    CHECK(ram_length > 0x0300u);
    uint8_t xt_before = ram[0x0300];

    /* An X-Terminator entry is host input too. Its entry and xt_count never
       enter the blob: a save without a frame equals A, and a load leaves the
       entry in force. A load also re-applies its byte immediately, with no
       frame in between, subject to the restored $3E. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    cogmaster_cheat xt;
    memset(&xt, 0, sizeof xt);
    xt.size = (uint32_t)sizeof xt;
    xt.address = 0xC300u;
    xt.compare = COGMASTER_CHEAT_ANY;
    xt.data = 0x42u;
    xt.kind = COGMASTER_CHEAT_KIND_X_TERMINATOR;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &xt), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);
    CHECK_EQ_U64(cogmaster_state_save(m, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    CHECK(memcmp(state_buf, control_buf, size) == 0);
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.xt_count, 1u);

    /* The load re-applies the entry's byte with no frame between the load and
       the read, even though the entry itself never entered the blob. */
    ram[0x0300] = (uint8_t)(xt.data ^ 0x5Au);
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0300], xt.data); /* xt-load-no-frame */
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    /* Clear the table and reload A so the PAR comparisons below start from
       the unpatched state A: the XT re-apply now changes the restored byte,
       so the earlier reload left it patched. */
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0300], xt_before);

    /* A Pro Action Replay entry is host input too. Its entry and the cached
       count never enter the blob, and a load re-applies it at once, honoring
       the restored $3E. */
    uint8_t ram_before = ram[0x0100];
    CHECK_EQ_U64(cogmaster_cheat_clear(m), COGMASTER_STATUS_OK);
    cogmaster_cheat par;
    memset(&par, 0, sizeof par);
    par.size = (uint32_t)sizeof par;
    par.address = 0xC100u;
    par.data = (uint8_t)(ram_before ^ 0xFFu);
    par.compare = COGMASTER_CHEAT_ANY;
    par.kind = COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY;
    CHECK_EQ_U64(cogmaster_cheat_add(m, &par), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cheats.par_count, 1u);

    /* Saved without running a frame, the state still equals A: the entry and
       its count never enter the blob and the size and format do not move. */
    CHECK_EQ_U64(cogmaster_state_save(m, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    CHECK(memcmp(state_buf, control_buf, size) == 0);
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 20u);

    /* A load re-applies the entry with no frame in between. The second save
       writes control_buf, so state_buf still holds A for the comparison below,
       and the unchanged size proves the write lives in RAM, not the format. */
    ram[0x0100] = (uint8_t)(par.data ^ 0x5Au);
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(ram[0x0100], par.data);
    CHECK_EQ_U64(cogmaster_state_save(m, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_state_size(m), size);

    /* The re-apply is the load's one mutation of the restored state: a save
       taken straight after the load differs from A at the patched work-RAM
       byte and in the body CRC that covers it, and nowhere else. A host that
       verifies a load by comparing a re-save therefore sees this known
       difference, which is why the resave_equal gate runs with no code. */
    size_t recn = cogmaster__state_record(m, recs, MAX_RECS);
    const struct cogmaster__state_field *ram_field = NULL;
    if (recn != 0u && recn < MAX_RECS) {
        recs[recn].name = NULL;
        ram_field = find_field("ram");
    }
    CHECK(ram_field != NULL);
    if (ram_field != NULL) {
        size_t patched = (size_t)ram_field->offset + 0x0100u;
        CHECK(patched < size);
        CHECK_EQ_U64(state_buf[patched], ram_before);
        CHECK_EQ_U64(control_buf[patched], par.data);
        size_t extra = 0u;
        for (size_t i = 0u; i < size; i++) {
            if (state_buf[i] == control_buf[i] || i == patched) {
                continue;
            }
            /* Header bytes 32-35 are the body CRC-32 the patch reseals. */
            if (i >= 32u && i < 36u) {
                continue;
            }
            extra++;
        }
        CHECK_EQ_U64(extra, 0u);
        /* The re-save is valid, not merely different: a load-back passes the
           header and body-CRC checks, which proves the patch resealed them. */
        CHECK_EQ_U64(cogmaster_state_load(m, control_buf, size), COGMASTER_STATUS_OK);
    }
    cogmaster_destroy(m);

    /* A second code-free instance over the same image, run the same 60 frames,
       saves a blob equal to A: the code never enters the blob. */
    cogmaster *free_instance = make_instance(&cheat_scenario, image_buf, n);
    if (free_instance == NULL) {
        return;
    }
    run_some(free_instance, 60u);
    CHECK_EQ_U64(cogmaster_state_save(free_instance, file_bytes, PROOF_BUF), COGMASTER_STATUS_OK);
    CHECK(memcmp(state_buf, file_bytes, size) == 0);
    cogmaster_destroy(free_instance);
}

/* A code whose compare byte never matches is inert: two instances from the
   same image, one with the never-matching code, run 60 frames to the same
   picture, the same drained PCM, the same counters and the same saved bytes. */
static void cheat_negative(const char *dir)
{
    size_t n = 0u;
    if (!read_image(dir, cheat_scenario.fixture, &n)) {
        return;
    }
    cogmaster *plain = make_instance(&cheat_scenario, image_buf, n);
    cogmaster *coded = make_instance(&cheat_scenario, image_buf, n);
    if (plain == NULL || coded == NULL) {
        cogmaster_destroy(plain);
        cogmaster_destroy(coded);
        return;
    }

    const uint32_t addr = 0x0100u;
    uint32_t byte = cogmaster_peek(coded, COGMASTER_SPACE_BUS, addr);
    CHECK(byte <= 0xFFu);
    cogmaster_cheat c;
    memset(&c, 0, sizeof c);
    c.size = (uint32_t)sizeof c;
    c.address = (uint16_t)addr;
    c.compare = (uint16_t)(byte ^ 0xFFu); /* never equal to the byte it sees */
    c.data = 0xAAu;
    CHECK_EQ_U64(cogmaster_cheat_add(coded, &c), COGMASTER_STATUS_OK);
    /* The code is registered but inert: the byte it claims is the image's. */
    CHECK_EQ_HEX(cogmaster_peek(coded, COGMASTER_SPACE_BUS, addr), byte);

    for (uint32_t f = 0u; f < 60u; f++) {
        cogmaster_audio aa;
        cogmaster_audio ab;
        memset(&aa, 0, sizeof aa);
        aa.size = (uint32_t)sizeof aa;
        aa.samples = pcm_a;
        aa.capacity = COGMASTER__AUDIO_MAX_FRAMES;
        memset(&ab, 0, sizeof ab);
        ab.size = (uint32_t)sizeof ab;
        ab.samples = pcm_b;
        ab.capacity = COGMASTER__AUDIO_MAX_FRAMES;
        CHECK_EQ_U64(cogmaster_run_frame(plain, NULL), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_run_frame(coded, NULL), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_get_audio(plain, &aa), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_get_audio(coded, &ab), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(aa.written, ab.written);
        CHECK_EQ_U64(aa.channels, ab.channels);
        if (aa.written == ab.written && aa.channels == ab.channels && aa.written != 0u) {
            CHECK(memcmp(pcm_a, pcm_b, (size_t)aa.written * aa.channels * sizeof pcm_a[0]) == 0);
        }
        cogmaster_frame fa;
        cogmaster_frame fb;
        grab(plain, 0u, &fa, pic_a);
        grab(coded, 0u, &fb, pic_b);
        CHECK(picture_equal(&fa, pic_a, &fb, pic_b));
    }

    /* Neither instance holds a Pro Action Replay entry, so the frame write
       path's count test is never taken by this Game Genie-only table. */
    CHECK_EQ_U64(plain->cheats.par_count, 0u);
    CHECK_EQ_U64(coded->cheats.par_count, 0u);

    CHECK_EQ_U64(plain->frame, coded->frame);
    CHECK_EQ_U64(plain->ticks, coded->ticks);
    size_t size = cogmaster_state_size(plain);
    if (size == 0u || size > PROOF_BUF) {
        require(0, &cheat_scenario, 0u, "the state size is unusable");
    } else {
        CHECK_EQ_U64(cogmaster_state_save(plain, state_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_save(coded, control_buf, PROOF_BUF), COGMASTER_STATUS_OK);
        CHECK(memcmp(state_buf, control_buf, size) == 0);
    }

    /* A refused Pro Action Replay add changes nothing: $BFFF touches work RAM
       but lies outside the admitted $C000-$DFFF interval. */
    uint32_t coded_count = coded->cheats.count;
    cogmaster_cheat par;
    memset(&par, 0, sizeof par);
    par.size = (uint32_t)sizeof par;
    par.address = 0xBFFFu;
    par.data = 0x42u;
    par.compare = COGMASTER_CHEAT_ANY;
    par.kind = COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY;
    CHECK_EQ_U64(cogmaster_cheat_add(coded, &par), COGMASTER_STATUS_ERR_CHEAT_RANGE);
    CHECK_EQ_U64(coded->cheats.par_count, 0u);
    CHECK_EQ_U64(coded->cheats.count, coded_count);
    cogmaster_destroy(plain);
    cogmaster_destroy(coded);
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 5) {
        fprintf(stderr, "usage: cogmaster-test-state-proof <case> [fixture_dir] [save_dir]\n"
                        "       cogmaster-test-state-proof core.state.cost <fixture_dir> "
                        "<save|both> <count>\n");
        return 2;
    }
    if (strcmp(argv[1], "core.state.cost") == 0) {
        if (argc < 5) {
            fprintf(stderr, "core.state.cost needs <fixture_dir> <save|both> <count>\n");
            return 2;
        }
        cost_case(argv[2], argv[3], (uint32_t)strtoul(argv[4], NULL, 10));
        CHECK_DONE();
    }
    const char *fixture_dir = argc >= 3 ? argv[2] : ".";
    if (strcmp(argv[1], "layout_matrix") == 0) {
        layout_matrix(fixture_dir);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "trace_cleared") == 0) {
        trace_cleared();
        CHECK_DONE();
    }
    if (strcmp(argv[1], "cheat_not_saved") == 0) {
        cheat_not_saved(fixture_dir);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "cheat_negative") == 0) {
        cheat_negative(fixture_dir);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "battery_flush") == 0) {
        if (argc < 4) {
            fprintf(stderr, "cogmaster-test-state-proof battery_flush needs a save directory\n");
            return 2;
        }
        battery_flush(fixture_dir, argv[3]);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "coverage") == 0) {
        coverage(fixture_dir);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "fork") == 0) {
        fork_all(fixture_dir);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "resave_equal") == 0) {
        resave_equal(fixture_dir);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "rewind") == 0) {
        rewind_case(fixture_dir);
        CHECK_DONE();
    }
    if (strcmp(argv[1], "runahead") == 0) {
        runahead_case(fixture_dir);
        CHECK_DONE();
    }
    fprintf(stderr, "cogmaster-test-state-proof: unknown case %s\n", argv[1]);
    return 2;
}
