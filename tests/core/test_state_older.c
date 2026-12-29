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
   breaks this test.

   Since behaviour revision 35 the line interrupt counter is tested one line earlier, so the counter
   saved after the 10 frames is one test further on. It runs even where the program never enables
   the line interrupt. That one byte is checked apart and the release's value put back before the
   end state is compared, and the whole state is compared with a fresh instance of this build that
   runs as the old program did.

   The refusals case offers copies of the Master System state with a field changed and the checksum
   made right again, so each reaches the check that is meant to refuse it. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "state.h"
#include "../check.h"

#define STATE_CAP 400000u
#define ROM_CAP 65536u
#define WARM_FRAMES 40u
#define CONTINUE_FRAMES 10u
#define BIOS_SIZE 8192u
#define SPAN_CAP 32768u
#define FNV_OFFSET UINT64_C(0xcbf29ce484222325)
#define FNV_PRIME UINT64_C(0x100000001b3)

struct old_state {
    const char *file, *fixture;
    uint64_t end_state, video, audio;
    uint32_t warm;                     /* the frames the old program ran before it saved */
    uint8_t counter_then, counter_now; /* vdp_line_counter after the 10 frames */
};

static const struct old_state old_sms = {"format20-r30-lines240-sms.dat",
                                         "vdp_lines_240.sms",
                                         UINT64_C(0x24e97f4dc21a55d0),
                                         UINT64_C(0x5e5123cb55e65c85),
                                         UINT64_C(0x1eba8962ae4b4b35),
                                         2u,
                                         0x1Fu,
                                         0x1Eu};
static const struct old_state old_gg = {"format20-r30-boot-to-play-gg.dat",
                                        "boot_to_play.gg",
                                        UINT64_C(0xa4670fd7d51260c7),
                                        UINT64_C(0xda743ddebc92a555),
                                        UINT64_C(0x5846965fdf3f8b2d),
                                        1u,
                                        0x3Eu,
                                        0xFFu};

static uint8_t rom[ROM_CAP];
static uint8_t old_bytes[STATE_CAP], before[STATE_CAP], after[STATE_CAP];
static uint8_t bad[STATE_CAP], again[STATE_CAP];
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

static size_t field_offset(const cogmaster *m, const char *name);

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

    cogmaster *same = make(&media);
    run(same, s->warm);
    (void)drain(same, 0u);
    struct digests e = play(same);
    CHECK_EQ_HEX(e.video, d.video);
    CHECK_EQ_HEX(e.audio, d.audio);
    save(same, again, size);
    CHECK(memcmp(after + 36u, again + 36u, size - 36u) == 0);
    cogmaster_destroy(same);

    size_t counter = field_offset(m, "vdp_line_counter");
    CHECK_EQ_HEX(after[counter], s->counter_now);
    after[counter] = s->counter_then;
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

/* The older load and the check must both answer want, and neither may change m. */
static void refused(const char *what, cogmaster *m, const uint8_t *buf, size_t len,
                    cogmaster_status want)
{
    size_t size = cogmaster_state_size(m);
    save(m, before, size);
    memcpy(instance, m, sizeof instance);
    cogmaster_status check = cogmaster_state_check(m, buf, len, NULL);
    cogmaster_status load = cogmaster_state_load_older(m, buf, len);
    save(m, after, size);
    int changed = memcmp(instance, m, sizeof instance) != 0 || memcmp(before, after, size) != 0;
    if (check != want || load != want || changed) {
        fprintf(stderr, "%s: check %lu, load %lu, expected %lu%s\n", what, (unsigned long)check,
                (unsigned long)load, (unsigned long)want, changed ? ", instance changed" : "");
        check_failures++;
    }
}

/* src with the little-endian field at off set to value and the checksum made right again. */
static const uint8_t *restamped(const uint8_t *src, size_t size, size_t off, uint32_t width,
                                uint32_t value)
{
    memcpy(bad, src, size);
    for (uint32_t i = 0u; i < width; i++) {
        bad[off + i] = (uint8_t)(value >> (8u * i));
    }
    cogmaster__state_seal(bad, size);
    return bad;
}

static size_t field_offset(const cogmaster *m, const char *name)
{
    size_t n = cogmaster__state_record(m, NULL, 0u);
    struct cogmaster__state_field *f = (struct cogmaster__state_field *)malloc(n * sizeof *f);
    size_t off = 0u;
    if (f != NULL) {
        (void)cogmaster__state_record(m, f, n);
        for (size_t i = 0u; i < n && off == 0u; i++) {
            off = strcmp(f[i].name, name) == 0 ? f[i].offset : 0u;
        }
        free(f);
    }
    CHECK(off != 0u);
    return off;
}

static uint32_t behaviour_of(cogmaster *m, const uint8_t *buf, size_t len)
{
    uint32_t behaviour = 99u;
    (void)cogmaster_state_check(m, buf, len, &behaviour);
    return behaviour;
}

/* Another ROM, machine, region or BIOS than the one the state was saved on. */
static void other_instance(const char *what, const cogmaster_media *media, size_t size,
                           cogmaster_status want)
{
    cogmaster *m = make(media);
    run(m, WARM_FRAMES);
    refused(what, m, old_bytes, size, want);
    cogmaster_destroy(m);
}

static void identity_rows(const char *fixtures, const cogmaster_media *media, size_t size)
{
    static uint8_t other_rom[ROM_CAP];
    size_t n = read_file(fixtures, "vdp_lines_192.sms", other_rom, sizeof other_rom);
    if (n != 0u) {
        cogmaster_media other = default_media(other_rom, n);
        other_instance("another ROM", &other, size, COGMASTER_STATUS_ERR_STATE_VERSION);
    }
    cogmaster_media machine = *media;
    machine.machine = COGMASTER_MACHINE_SMS1;
    other_instance("another machine", &machine, size, COGMASTER_STATUS_ERR_STATE_SIZE);
    /* Japan alone: the FM unit it would attach changes the state size. */
    cogmaster_media region = *media;
    region.region = COGMASTER_REGION_JAPAN;
    region.fm = COGMASTER_FM_OFF;
    other_instance("another region", &region, size, COGMASTER_STATUS_ERR_STATE_VERSION);
    /* DI, then a jump to itself. */
    static uint8_t bios[BIOS_SIZE] = {0xF3u, 0x18u, 0xFEu};
    cogmaster_media booted = *media;
    booted.bios = bios;
    booted.bios_size = sizeof bios;
    other_instance("another BIOS", &booted, size, COGMASTER_STATUS_ERR_STATE_VERSION);
}

static void revision_rows(const char *states, const char *fixtures)
{
    size_t rom_size = read_file(fixtures, old_sms.fixture, rom, sizeof rom);
    size_t size = read_file(states, old_sms.file, old_bytes, sizeof old_bytes);
    if (rom_size == 0u || size == 0u) {
        return;
    }
    cogmaster_media media = default_media(rom, rom_size);
    cogmaster *m = make(&media);
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    run(m, WARM_FRAMES);
    const uint32_t oldest = COGMASTER_STATE_OLDEST_BEHAVIOUR;
    const uint32_t current = COGMASTER_BEHAVIOUR_REVISION;
    CHECK_EQ_U64(oldest, 30u);

    const uint32_t outside[2] = {oldest - 1u, current + 1u};
    for (size_t i = 0u; i < 2u; i++) {
        const uint8_t *buf = restamped(old_bytes, size, 16u, 4u, outside[i]);
        CHECK_EQ_U64(behaviour_of(m, buf, size), outside[i]);
        refused("revision below the oldest or above the current", m, buf, size,
                COGMASTER_STATUS_ERR_STATE_VERSION);
    }
    refused("format 19", m, restamped(old_bytes, size, 8u, 2u, 19u), size,
            COGMASTER_STATUS_ERR_STATE_VERSION);
    refused("format 21", m, restamped(old_bytes, size, 8u, 2u, 21u), size,
            COGMASTER_STATUS_ERR_STATE_VERSION);

    /* Lengths: below the 64-byte header there is no revision to report. */
    const size_t lengths[5] = {0u, 1u, 63u, size - 1u, size + 1u};
    memcpy(bad, old_bytes, size);
    bad[size] = 0u;
    for (size_t i = 0u; i < 5u; i++) {
        CHECK_EQ_U64(behaviour_of(m, bad, lengths[i]), lengths[i] < 64u ? 0u : 30u);
        refused("length", m, bad, lengths[i], COGMASTER_STATUS_ERR_STATE_SIZE);
    }

    memcpy(bad, old_bytes, size);
    bad[size - 1u] ^= 1u;
    refused("body byte", m, bad, size, COGMASTER_STATUS_ERR_STATE_CORRUPT);
    memcpy(bad, old_bytes, size);
    bad[0] ^= 0x80u;
    CHECK_EQ_U64(behaviour_of(m, bad, size), 0u);
    refused("magic", m, bad, size, COGMASTER_STATUS_ERR_STATE_CORRUPT);
    /* A release that changes a cartridge's board refuses its old states this way. */
    size_t board = field_offset(m, "mapper_board");
    refused("another board", m,
            restamped(old_bytes, size, board, 1u, (uint32_t)old_bytes[board] + 1u), size,
            COGMASTER_STATUS_ERR_STATE_CORRUPT);
    refused("NULL buffer", m, NULL, size, COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(behaviour_of(m, NULL, size), 0u);

    identity_rows(fixtures, &media, size);

    uint32_t behaviour = 0u;
    CHECK_EQ_U64(cogmaster_state_load_older(NULL, old_bytes, size), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_state_check(NULL, old_bytes, size, &behaviour),
                 COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(behaviour, 30u);

    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *empty = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &empty), COGMASTER_STATUS_OK);
    if (empty != NULL) {
        memcpy(instance, empty, sizeof instance);
        CHECK_EQ_U64(cogmaster_state_check(empty, old_bytes, size, NULL),
                     COGMASTER_STATUS_ERR_NO_CONTENT);
        CHECK_EQ_U64(cogmaster_state_load_older(empty, old_bytes, size),
                     COGMASTER_STATUS_ERR_NO_CONTENT);
        CHECK(memcmp(instance, empty, sizeof instance) == 0);
        cogmaster_destroy(empty);
    }

    /* The two ends of the range load; the strict load takes the current one alone. */
    const uint32_t inside[2] = {oldest, current};
    for (size_t i = 0u; i < 2u; i++) {
        const uint8_t *buf = restamped(old_bytes, size, 16u, 4u, inside[i]);
        CHECK_EQ_U64(cogmaster_state_check(m, buf, size, NULL), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_state_load(m, buf, size), inside[i] == current
                                                             ? COGMASTER_STATUS_OK
                                                             : COGMASTER_STATUS_ERR_STATE_VERSION);
        CHECK_EQ_U64(cogmaster_state_load_older(m, buf, size), COGMASTER_STATUS_OK);
    }

    /* The same old state twice, with the machine moved on between. */
    CHECK_EQ_U64(cogmaster_state_load_older(m, old_bytes, size), COGMASTER_STATUS_OK);
    save(m, after, size);
    run(m, WARM_FRAMES);
    CHECK_EQ_U64(cogmaster_state_load_older(m, old_bytes, size), COGMASTER_STATUS_OK);
    save(m, again, size);
    CHECK(memcmp(after, again, size) == 0);
    cogmaster_destroy(m);
}

static cogmaster_battery battery(const cogmaster *m)
{
    cogmaster_battery b;
    memset(&b, 0, sizeof b);
    b.size = (uint32_t)sizeof b;
    CHECK_EQ_U64(cogmaster_get_battery(m, &b), COGMASTER_STATUS_OK);
    return b;
}

/* The only fixture with a battery has no state from the released library, so this one is saved
   here and restamped to the oldest revision. */
static void battery_rows(const char *fixtures)
{
    static uint8_t span[SPAN_CAP];
    size_t rom_size = read_file(fixtures, "battery.sms", rom, sizeof rom);
    if (rom_size == 0u) {
        return;
    }
    cogmaster_media media = default_media(rom, rom_size);
    cogmaster *m = make(&media);
    run(m, WARM_FRAMES);
    size_t size = cogmaster_state_size(m);
    cogmaster_battery b = battery(m);
    CHECK(b.length > 0u && b.length <= sizeof span);
    if (b.length == 0u || b.length > sizeof span) {
        cogmaster_destroy(m);
        return;
    }
    memcpy(span, b.data, b.length);
    save(m, old_bytes, size);

    /* Change byte 0 of the battery span through the guest bus. */
    cogmaster__bus_write(m, 0xFFFCu, 0x08u);
    cogmaster__bus_write(m, 0x8000u, (uint8_t)(span[0] ^ 0xFFu));
    b = battery(m);
    CHECK_EQ_HEX(b.data[0], span[0] ^ 0xFFu);
    uint64_t generation = b.generation;

    refused("battery, revision below the oldest", m,
            restamped(old_bytes, size, 16u, 4u, COGMASTER_STATE_OLDEST_BEHAVIOUR - 1u), size,
            COGMASTER_STATUS_ERR_STATE_VERSION);
    const uint8_t *buf =
        restamped(old_bytes, size, 16u, 4u, (uint32_t)COGMASTER_STATE_OLDEST_BEHAVIOUR);
    bad[size - 1u] ^= 1u;
    refused("battery, body byte", m, buf, size, COGMASTER_STATUS_ERR_STATE_CORRUPT);
    bad[size - 1u] ^= 1u;
    CHECK_EQ_U64(cogmaster_state_check(m, buf, size, NULL), COGMASTER_STATUS_OK);
    b = battery(m);
    CHECK_EQ_HEX(b.data[0], span[0] ^ 0xFFu);
    CHECK_EQ_U64(b.generation, generation);

    CHECK_EQ_U64(cogmaster_state_load_older(m, buf, size), COGMASTER_STATUS_OK);
    b = battery(m);
    CHECK(memcmp(b.data, span, b.length) == 0);
    CHECK_EQ_U64(b.generation, generation + 1u);
    cogmaster_destroy(m);
}

/* The first release with the Megacart left $C000-$FFFF to the console's RAM; the next one, at the
   same behaviour revision, gave it to the cartridge's. A state of the first holds the game's
   variables where this library never reads them, and a nonzero byte there is what tells. */
static void megacart_rows(void)
{
    const size_t image_size = 4194304u;
    uint8_t *image = (uint8_t *)malloc(image_size);
    CHECK(image != NULL);
    if (image == NULL) {
        return;
    }
    memset(image, 0xFF, image_size);
    cogmaster_media media = default_media(image, image_size);
    media.machine = COGMASTER_MACHINE_SC3000;
    cogmaster *m = make(&media);
    run(m, WARM_FRAMES);
    size_t size = cogmaster_state_size(m);
    CHECK(size <= sizeof old_bytes);
    save(m, old_bytes, size);
    size_t ram = field_offset(m, "ram");
    const uint8_t *buf = restamped(old_bytes, size, 16u, 4u, 31u);
    CHECK_EQ_U64(cogmaster_state_load_older(m, buf, size), COGMASTER_STATUS_OK);
    memcpy(again, bad, size);
    refused("Megacart, console RAM in use", m, restamped(again, size, ram + 5u, 1u, 0xABu), size,
            COGMASTER_STATUS_ERR_STATE_CORRUPT);
    cogmaster_destroy(m);
    free(image);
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
    } else if (strcmp(argv[1], "older_refusals") == 0) {
        revision_rows(argv[2], argv[3]);
        battery_rows(argv[3]);
        megacart_rows();
    } else {
        fprintf(stderr, "cogmaster-test-state-older: unknown case %s\n", argv[1]);
        check_failures++;
    }
    CHECK_DONE();
}
