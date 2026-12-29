/* States written by the released v0.37.2 library, loaded by this one:
   cogmaster-test-state-older <case> <states_dir> <fixtures_dir>.

   The files in tests/states were made once by a host program linked against the v0.37.2 release
   (behaviour revision 30, state format 20) from the owned fixtures, with the media the libretro
   core builds under its default options: the probe's machine and region, every other field
   automatic, no BIOS. The program ran 2 frames of vdp_lines_240.sms, or 1 frame of
   boot_to_play.gg, drained the audio and saved. It then ran the same instance 10 more frames with
   no load and printed three 64-bit FNV-1a digests: of the end state from offset 36, of every
   frame's pixels and of every audio sample, 16-bit values low byte first.

   The expected digests are that release's output. Never record them again from this tree: a
   difference is a finding. A state is tied to its ROM's CRC-32, so an edit to a fixture's source
   breaks this test. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"

#define STATE_CAP 400000u
#define ROM_CAP 65536u
#define WARM_FRAMES 40u
#define CONTINUE_FRAMES 10u
#define FNV_OFFSET UINT64_C(0xcbf29ce484222325)
#define FNV_PRIME UINT64_C(0x100000001b3)

struct old_state {
    const char *file, *fixture;
    uint64_t end_state, video, audio;
};

static const struct old_state old_sms = {"format20-r30-lines240-sms.dat", "vdp_lines_240.sms",
                                         UINT64_C(0x24e97f4dc21a55d0), UINT64_C(0x5e5123cb55e65c85),
                                         UINT64_C(0x1eba8962ae4b4b35)};
static const struct old_state old_gg = {"format20-r30-boot-to-play-gg.dat", "boot_to_play.gg",
                                        UINT64_C(0xa4670fd7d51260c7), UINT64_C(0xda743ddebc92a555),
                                        UINT64_C(0x5846965fdf3f8b2d)};

static uint8_t rom[ROM_CAP];
static uint8_t old_bytes[STATE_CAP], before[STATE_CAP], after[STATE_CAP];
static uint8_t instance[sizeof(struct cogmaster)];

static uint64_t fnv8(uint64_t h, uint8_t b)
{
    return (h ^ b) * FNV_PRIME;
}

static uint64_t fnv16(uint64_t h, uint16_t v)
{
    return fnv8(fnv8(h, (uint8_t)v), (uint8_t)(v >> 8));
}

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

static size_t read_file(const char *dir, const char *name, uint8_t *buf, size_t cap)
{
    char path[4096];
    (void)snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    size_t n = f == NULL ? 0u : fread(buf, 1u, cap, f);
    if (f != NULL) {
        (void)fclose(f);
    }
    if (n == 0u) {
        fprintf(stderr, "cannot read %s\n", path);
        check_failures++;
    }
    return n;
}

static cogmaster_media default_media(const uint8_t *image, size_t n)
{
    cogmaster_cart_info cart;
    memset(&cart, 0, sizeof cart);
    cart.size = (uint32_t)sizeof cart;
    CHECK_EQ_U64(cogmaster_probe(image, n, &cart), COGMASTER_STATUS_OK);
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = cart.machine_guess;
    media.region = cart.region_guess;
    media.image = image;
    media.image_size = n;
    return media;
}

static cogmaster *make(const cogmaster_media *media)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_load(m, media), COGMASTER_STATUS_OK);
    return m;
}

static void run(cogmaster *m, uint32_t frames)
{
    for (uint32_t i = 0u; i < frames; i++) {
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    }
}

/* Takes every queued sample and returns h carried over them. */
static uint64_t drain(cogmaster *m, uint64_t h)
{
    static int16_t samples[2048];
    for (;;) {
        cogmaster_audio a;
        memset(&a, 0, sizeof a);
        a.size = (uint32_t)sizeof a;
        a.samples = samples;
        a.capacity = 1024u;
        CHECK_EQ_U64(cogmaster_get_audio(m, &a), COGMASTER_STATUS_OK);
        if (a.written == 0u) {
            return h;
        }
        for (size_t i = 0u; i < (size_t)a.written * a.channels; i++) {
            h = fnv16(h, (uint16_t)samples[i]);
        }
    }
}

static uint64_t picture(const cogmaster *m, uint64_t h)
{
    static uint16_t pixels[240u * 256u];
    cogmaster_frame f;
    memset(&f, 0, sizeof f);
    f.size = (uint32_t)sizeof f;
    f.pixels = pixels;
    f.pitch_bytes = 256u * 2u;
    CHECK_EQ_U64(cogmaster_get_frame(m, &f), COGMASTER_STATUS_OK);
    for (uint32_t y = 0u; y < f.h; y++) {
        for (uint32_t x = 0u; x < f.w; x++) {
            h = fnv16(h, pixels[y * 256u + x]);
        }
    }
    return h;
}

struct digests {
    uint64_t video, audio;
};

static struct digests play(cogmaster *m)
{
    struct digests d = {FNV_OFFSET, FNV_OFFSET};
    for (uint32_t i = 0u; i < CONTINUE_FRAMES; i++) {
        run(m, 1u);
        d.video = picture(m, d.video);
        d.audio = drain(m, d.audio);
    }
    return d;
}

static void save(const cogmaster *m, uint8_t *out, size_t size)
{
    CHECK_EQ_U64(cogmaster_state_save(m, out, size), COGMASTER_STATUS_OK);
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void older(const struct old_state *s, const char *states, const char *fixtures)
{
    size_t rom_size = read_file(fixtures, s->fixture, rom, sizeof rom);
    size_t size = read_file(states, s->file, old_bytes, sizeof old_bytes);
    if (rom_size == 0u || size == 0u) {
        return;
    }
    cogmaster_media media = default_media(rom, rom_size);
    cogmaster *m = make(&media);
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    CHECK_EQ_U64(le32(old_bytes + 16u), 30u);
    cogmaster_versions v;
    memset(&v, 0, sizeof v);
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(v.state_oldest_behaviour, 30u);

    /* Well past the save point, so a load that did nothing cannot continue as the old run did. */
    run(m, WARM_FRAMES);
    (void)drain(m, 0u);
    save(m, before, size);
    CHECK_EQ_U64(cogmaster_state_load(m, old_bytes, size), COGMASTER_STATUS_ERR_STATE_VERSION);
    save(m, after, size);
    CHECK(memcmp(before, after, size) == 0);
    /* The check answers as the older load would and touches nothing. */
    memcpy(instance, m, sizeof instance);
    uint32_t behaviour = 0u;
    CHECK_EQ_U64(cogmaster_state_check(m, old_bytes, size, &behaviour), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(behaviour, 30u);
    CHECK(memcmp(instance, m, sizeof instance) == 0);
    save(m, after, size);
    CHECK(memcmp(before, after, size) == 0);
    CHECK_EQ_U64(cogmaster_state_load_older(m, old_bytes, size), COGMASTER_STATUS_OK);
    (void)drain(m, 0u);

    /* Every field round-trips: only the behaviour revision and API version (16 to 23) and the
       checksum (32 to 35) may differ. */
    save(m, after, size);
    CHECK(memcmp(after, old_bytes, 16u) == 0);
    CHECK(memcmp(after + 24u, old_bytes + 24u, 8u) == 0);
    CHECK(memcmp(after + 36u, old_bytes + 36u, size - 36u) == 0);
    CHECK_EQ_U64(le32(after + 16u), COGMASTER_BEHAVIOUR_REVISION);

    struct digests d = play(m);
    CHECK_EQ_HEX(d.video, s->video);
    CHECK_EQ_HEX(d.audio, s->audio);
    save(m, after, size);
    uint64_t end_state = FNV_OFFSET;
    for (size_t i = 36u; i < size; i++) {
        end_state = fnv8(end_state, after[i]);
    }
    CHECK_EQ_HEX(end_state, s->end_state);
    cogmaster_destroy(m);

    /* The control: the same frames from power-on give another picture. */
    cogmaster *fresh = make(&media);
    CHECK(play(fresh).video != s->video);
    cogmaster_destroy(fresh);
}

int main(int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "usage: cogmaster-test-state-older <case> <states_dir> <fixtures_dir>\n");
        return 1;
    }
    if (strcmp(argv[1], "older_sms") == 0) {
        older(&old_sms, argv[2], argv[3]);
    } else if (strcmp(argv[1], "older_gg") == 0) {
        older(&old_gg, argv[2], argv[3]);
    } else {
        fprintf(stderr, "cogmaster-test-state-older: unknown case %s\n", argv[1]);
        check_failures++;
    }
    CHECK_DONE();
}
