/* Fuzz the saved-state load path on a Master System 2 instance running a 1 KiB owned program.

   A zero-length input is the raw mode's size-0 case: it passes a zero-length buffer to
   cogmaster_state_load and uses the refusal oracle. Every other input's first byte low bit
   selects the mode: 0 patch, 1 raw. An input also picks the strict load or the older load: patch
   mode by the first byte's next bit, raw mode by whether header byte 16, the low byte of the
   behaviour revision, differs from the current revision's.

   Patch mode reads a stream of (field selector, byte count, byte pairs) items. It copies the
   freshly saved baseline into a scratch buffer, resolves a body field through
   cogmaster__state_record (never a header field, so the body checksum really changes), writes one
   to four of that field's bytes from the stream, reseals through cogmaster__state_seal so the
   load reaches VALIDATE instead of stopping at the body checksum, and loads the scratch into the
   target. On the older path an item whose next byte is odd also writes the four bytes after it
   over the header's behaviour revision.

   Raw mode copies the input into a buffer of exactly its length and loads it, so the load path
   sees lengths 0, 1 to 63 and any length libFuzzer or a seed supplies.

   Every buffer goes to cogmaster_state_check first, which must change nothing, answer as the
   older load does, and accept whatever the strict load accepts.

   The refusal oracle snapshots the target before the call and aborts when a refused load changed
   a byte. The acceptance oracle re-saves an accepted state and requires it to equal the input
   buffer (patch mode after the reseal; raw mode as given) apart from the API version and, on the
   older path, the behaviour revision, with the checksum made right for them; an accepted revision
   is one the older load takes. It then runs one bounded frame that must report
   COGMASTER_STOP_FRAME, draining its audio. A failed oracle aborts with the mode and length
   named. Both modes regenerate the baseline at the start of every input, so no state byte
   is ever committed; the seeds are short command streams. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "fuzz.h"
#include "internal.h"
#include "state.h"

#define IMAGE_SIZE 1024u
#define MAX_FIELDS 240000u /* the record capacity the core state tests use */
#define MAX_ITEMS 16u
#define BASELINE_FRAMES 4u

/* A state's header is 64 bytes (src/state.c STATE_HEADER_SIZE). Patch mode only changes body
   fields, so a mutation always moves the body checksum. */
#define HEADER_BYTES 64u

/* Header offsets from src/state.c header_io, in the order it visits them. */
#define BEHAVIOUR_OFFSET 16u
#define API_VERSION_OFFSET 20u

static uint8_t image[IMAGE_SIZE];
static struct cogmaster__state_field fields[MAX_FIELDS];
static int16_t pcm[COGMASTER__AUDIO_MAX_FRAMES * 2u];

/* The baseline instance and its saved bytes are made once; the state is saved again at the start
   of every input. */
static cogmaster *baseline;
static uint8_t *baseline_bytes;
static size_t state_size;
static size_t field_count;
static size_t body_start;

/* The bytes of one input, as an item reads them; a stream that has run out reads zeros. */
struct stream {
    const uint8_t *d;
    size_t n, pos;
};

static uint8_t next8(struct stream *s)
{
    return s->pos < s->n ? s->d[s->pos++] : 0u;
}

static void *fuzz_alloc(void *user, size_t size)
{
    (void)user;
    return malloc(size);
}

static void fuzz_free(void *user, void *ptr, size_t size)
{
    (void)user;
    (void)size;
    free(ptr);
}

static cogmaster *open_instance(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = fuzz_alloc;
    cfg.allocator.free = fuzz_free;
    cogmaster *m = NULL;
    if (cogmaster_create(&cfg, &m) != COGMASTER_STATUS_OK) {
        abort();
    }
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    media.machine = COGMASTER_MACHINE_SMS2;
    media.region = COGMASTER_REGION_EXPORT;
    media.tv = COGMASTER_TV_NTSC;
    if (cogmaster_load(m, &media) != COGMASTER_STATUS_OK) {
        abort();
    }
    return m;
}

/* A 1 KiB owned program: DI, a counting loop through the top of RAM with an EXX and EX AF,AF'
   in it, so the saved registers and work RAM hold something non-trivial. */
static void fill_image(void)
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
    memset(image, 0, sizeof image);
    memcpy(image, prog, sizeof prog);
}

static void fail(const char *mode, size_t length, const char *what)
{
    fprintf(stderr, "fuzz_state: %s mode, length %zu: %s\n", mode, length, what);
    abort();
}

/* Runs one frame and drains its audio. A state the load accepted is only bounded when this
   returns the frame stop; anything else aborts. */
static void run_bounded(cogmaster *m)
{
    cogmaster_run_result r;
    memset(&r, 0, sizeof r);
    r.size = (uint32_t)sizeof r;
    if (cogmaster_run_frame(m, &r) != COGMASTER_STATUS_OK || r.stop != COGMASTER_STOP_FRAME) {
        abort();
    }
    cogmaster_audio a;
    memset(&a, 0, sizeof a);
    a.size = (uint32_t)sizeof a;
    a.samples = pcm;
    a.capacity = COGMASTER__AUDIO_MAX_FRAMES;
    if (cogmaster_get_audio(m, &a) != COGMASTER_STATUS_OK) {
        abort();
    }
}

/* Checks and then loads a buffer of exactly size bytes into the target, through the older load
   when older is set, and applies the oracle for the answer: an acceptance re-saves equal and runs
   one bounded frame, a refusal left the instance byte for byte unchanged. mode names the caller
   in a failure. */
static void load_oracle(cogmaster *target, const uint8_t *buf, size_t size, int older,
                        const char *mode)
{
    static uint8_t snapshot[sizeof(struct cogmaster)];
    memcpy(snapshot, target, sizeof snapshot);
    uint32_t behaviour = 0u;
    cogmaster_status checked = cogmaster_state_check(target, buf, size, &behaviour);
    if (memcmp(snapshot, target, sizeof snapshot) != 0) {
        fail(mode, size, "a check changed the instance");
    }
    cogmaster_status st = older ? cogmaster_state_load_older(target, buf, size)
                                : cogmaster_state_load(target, buf, size);
    if (older ? checked != st : st == COGMASTER_STATUS_OK && checked != COGMASTER_STATUS_OK) {
        fail(mode, size, "the check and the load disagree");
    }
    if (st == COGMASTER_STATUS_OK) {
        if (behaviour < COGMASTER_STATE_OLDEST_BEHAVIOUR ||
            behaviour > COGMASTER_BEHAVIOUR_REVISION) {
            fail(mode, size, "an accepted revision is outside the older load's range");
        }
        if (size != cogmaster__state_size(target)) {
            fail(mode, size, "an accepted size is not the state size");
        }
        uint8_t *again = (uint8_t *)malloc(size);
        if (again == NULL) {
            abort();
        }
        if (cogmaster__state_save(target, again, size) != COGMASTER_STATUS_OK) {
            fail(mode, size, "an accepted state does not save");
        }
        /* api_version is informational: a raw state with any non-zero value loads, while a re-save
           writes COGMASTER_API_VERSION. Adopt the input's value and reseal, so the comparison still
           covers every other byte including the input's chained header checksum. */
        memcpy(again + API_VERSION_OFFSET, buf + API_VERSION_OFFSET, 4u);
        /* The older load also takes an earlier revision, and a re-save carries the current one. */
        if (older) {
            memcpy(again + BEHAVIOUR_OFFSET, buf + BEHAVIOUR_OFFSET, 4u);
        }
        cogmaster__state_seal(again, size);
        int equal = memcmp(again, buf, size) == 0;
        free(again);
        if (!equal) {
            fail(mode, size, "an accepted state does not save back equal");
        }
        run_bounded(target);
    } else if (memcmp(snapshot, target, sizeof snapshot) != 0) {
        fail(mode, size, "a refused state changed the instance");
    }
}

/* Raw mode: a buffer of exactly the input length. A non-NULL pointer is passed even at length 0,
   so the size rule is the one reached. */
static void raw_mode(cogmaster *target, const uint8_t *data, size_t size)
{
    static const uint8_t empty = 0u;
    uint8_t *buf = NULL;
    if (size > 0u) {
        buf = (uint8_t *)malloc(size);
        if (buf == NULL) {
            abort();
        }
        memcpy(buf, data, size);
    }
    int older =
        size > BEHAVIOUR_OFFSET && data[BEHAVIOUR_OFFSET] != (uint8_t)COGMASTER_BEHAVIOUR_REVISION;
    load_oracle(target, size > 0u ? buf : &empty, size, older, older ? "older raw" : "raw");
    free(buf);
}

/* Patch mode: items of (field, count, byte pairs) patch a fresh copy of the baseline's body,
   the copy is resealed and loaded. */
static void patch_mode(cogmaster *target, const uint8_t *data, size_t size, int older)
{
    struct stream s = {data, size, 0u};
    uint8_t *scratch = (uint8_t *)malloc(state_size);
    size_t body_count = field_count - body_start;
    if (scratch == NULL || body_count == 0u) {
        abort();
    }
    for (uint32_t i = 0u; i < MAX_ITEMS && s.pos < s.n; i++) {
        uint32_t hi = next8(&s);
        uint32_t lo = next8(&s);
        const struct cogmaster__state_field *f =
            &fields[body_start + ((hi << 8) | lo) % body_count];
        uint32_t count = 1u + next8(&s) % 4u;
        memcpy(scratch, baseline_bytes, state_size);
        for (uint32_t j = 0u; j < count; j++) {
            uint32_t hi_byte = next8(&s);
            uint32_t lo_byte = next8(&s);
            uint32_t at = ((hi_byte << 8) | lo_byte) % f->width;
            scratch[f->offset + at] = next8(&s);
        }
        if (older && (next8(&s) & 1u) != 0u) {
            for (uint32_t j = 0u; j < 4u; j++) {
                scratch[BEHAVIOUR_OFFSET + j] = next8(&s);
            }
        }
        /* Reseal, or a changed body byte would stop at the checksum and VALIDATE would never run.
         */
        cogmaster__state_seal(scratch, state_size);
        load_oracle(target, scratch, state_size, older, older ? "older patch" : "patch");
    }
    free(scratch);
}

static void setup(void)
{
    fill_image();
    baseline = open_instance();
    for (uint32_t i = 0u; i < BASELINE_FRAMES; i++) {
        if (cogmaster_run_frame(baseline, NULL) != COGMASTER_STATUS_OK) {
            abort();
        }
    }
    state_size = cogmaster__state_size(baseline);
    baseline_bytes = (uint8_t *)malloc(state_size);
    if (baseline_bytes == NULL) {
        abort();
    }
    field_count = cogmaster__state_record(baseline, fields, MAX_FIELDS);
    if (field_count == 0u || field_count > MAX_FIELDS) {
        abort();
    }
    body_start = field_count;
    for (size_t i = 0u; i < field_count; i++) {
        if (fields[i].offset >= HEADER_BYTES) {
            body_start = i;
            break;
        }
    }
    if (body_start >= field_count) {
        abort();
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (baseline == NULL) {
        setup();
    }
    cogmaster *target = open_instance();
    if (cogmaster__state_save(baseline, baseline_bytes, state_size) != COGMASTER_STATUS_OK) {
        abort();
    }
    if (size == 0u) {
        raw_mode(target, data, 0u);
    } else if ((data[0] & 1u) == 0u) {
        patch_mode(target, data + 1u, size - 1u, (data[0] & 2u) != 0u);
    } else {
        raw_mode(target, data, size);
    }
    cogmaster_destroy(target);
    return 0;
}
