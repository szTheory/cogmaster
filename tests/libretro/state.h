/* The state proof: the adapter's size, save and load over the public API, and
 * its presentation caches left alone by a load.
 *
 *   cogmaster-test-libretro-host <module> state roundtrip xrgb8888|rgb565
 *   cogmaster-test-libretro-host <module> state presentation xrgb8888
 *   cogmaster-test-libretro-host <module> state older <rom> <old_state>
 *
 * The adapter caches the size from `cogmaster_state_size` after a load, saves
 * exactly that many bytes with a zeroed tail and loads exactly that many from a
 * longer buffer. Behavioural equivalence is compared through the delivered
 * picture and PCM hashes only: session A runs 30 frames, saves, and continues
 * another 30; session B starts from a different history, loads the saved state
 * and must deliver the same 30 pictures and PCM. The size must stay equal after
 * 60 frames, an unserialize and both frontend reset kinds. The zeroed tail and
 * two-saves-equal properties are byte checks on the saved endpoints; no other
 * raw state byte is compared.
 *
 * The presentation case saves inside one session after the 3-D hysteresis and
 * the Light Phaser cursor have advanced, then loads in place: the delivered
 * picture and PCM must be the straight continuation's. A load that zeroed
 * `stereo` (the 3-D hold countdown) changes the delivered picture, which the
 * fresh-session negative control proves; a reset of `last_eye` alone is not
 * observable in this alternating-eye fixture. The Light Phaser case proves the
 * cursor and aim rect are unchanged by comparing the first frame after an
 * in-place load.
 *
 * The older case loads a state the released v0.37.2 library wrote (tests/states)
 * with default options. A frontend that does not answer the savestate context, or
 * answers anything but rollback netplay, gets it; rollback netplay refuses it and
 * takes a state of this build; a newer revision is refused and the log names the
 * status. */
#include "../../src/state.h"

#define STATE_FRAMES 30u
#define STATE_TAIL 64u

static cogmaster__sha256 st_pcm;
static int st_pcm_on;
/* Stereo frames delivered, counted whether the digest is on or off: a
   speculative frame's audio is drained but must still count as one frame. */
static size_t st_delivered;
/* Non-zero samples hashed while the digest is on, so a fixture that is silent
   cannot back a PCM equality assertion. */
static size_t st_pcm_nonzero;
static char st_pcm_a[65], st_pcm_b[65];
static char st_frames_a[STATE_FRAMES][65];
static char st_frames_b[STATE_FRAMES][65];

static void st_pcm_begin(void)
{
    cogmaster__sha256_init(&st_pcm);
    st_pcm_on = 1;
}

static void st_pcm_hex(char hex[65])
{
    uint8_t digest[32];
    cogmaster__sha256_final(&st_pcm, digest);
    cogmaster__sha256_hex(digest, hex);
    st_pcm_on = 0;
}

/* 16-bit samples, low byte first, so the digest does not depend on the host's
   byte order. The adapter widens a mono machine before delivering. */
static void st_put(int16_t left, int16_t right)
{
    uint16_t l = (uint16_t)left, r = (uint16_t)right;
    uint8_t b[4];
    st_delivered++;
    if (!st_pcm_on) {
        return;
    }
    b[0] = (uint8_t)(l & 0xFFu);
    b[1] = (uint8_t)(l >> 8);
    b[2] = (uint8_t)(r & 0xFFu);
    b[3] = (uint8_t)(r >> 8);
    cogmaster__sha256_update(&st_pcm, b, sizeof b);
    if (l != 0u || r != 0u) {
        st_pcm_nonzero++;
    }
}

static void RETRO_CALLCONV st_sample(int16_t left, int16_t right)
{
    st_put(left, right);
}

static size_t RETRO_CALLCONV st_batch(const int16_t *data, size_t frames)
{
    for (size_t i = 0u; i < frames; i++) {
        st_put(data[2u * i], data[2u * i + 1u]);
    }
    return frames;
}

/* xrgb8888 hashes the batch callback, rgb565 the single-sample one, so every
   profile hashes the same PCM the adapter delivered. */
static void state_audio(void)
{
    if (rgb565) {
        p_set_audio_sample(st_sample);
        p_set_audio_sample_batch(NULL);
    } else {
        p_set_audio_sample_batch(st_batch);
        p_set_audio_sample(NULL);
    }
}

/* Runs one frame and returns the stereo frames delivered, from the digest's
   own counter. run_one()'s return reads the host callbacks, which state_audio()
   replaces, so it is zero here; this count does not depend on the digest. */
static size_t run_one_counted(void)
{
    size_t before = st_delivered;
    (void)run_one();
    return st_delivered - before;
}

/* The second instance's callbacks, the same ones state_audio() gives the
   primary, so a second-instance frame counts and hashes the same way. */
static void second_callbacks(void)
{
    q_set_environment(env);
    q_set_video_refresh(video);
    q_set_input_poll(on_poll);
    q_set_input_state(input);
    if (rgb565) {
        q_set_audio_sample(st_sample);
        q_set_audio_sample_batch(NULL);
    } else {
        q_set_audio_sample_batch(st_batch);
        q_set_audio_sample(NULL);
    }
}

static size_t run_second_counted(void)
{
    size_t before = st_delivered;
    run_second();
    return st_delivered - before;
}

static int state_roundtrip(void)
{
    unsigned char small[1] = {0};
    unsigned char *buf = NULL, *buf2 = NULL, *saved = NULL;
    struct retro_system_av_info av;
    cogmaster_config cfg = {0};
    cogmaster_media media = {0};
    cogmaster *ref = NULL;
    size_t size = 0u, i;
    int gg;

    p_set_environment(env);
    p_init();
    set_callbacks();
    state_audio();

    /* Lifecycle: no game, no size, nothing saves or loads. */
    CHECK_EQ_U64(p_serialize_size(), 0u);
    CHECK(!p_serialize(small, sizeof small));
    CHECK(!p_unserialize(small, sizeof small));

    CHECK(p_load_game(NULL));
    memset(&av, 0, sizeof av);
    p_get_system_av_info(&av);
    gg = av.geometry.base_width == 160u;
    want_w = gg ? 160u : 256u;
    want_h = gg ? 144u : 192u;

    /* The module's size must equal the library's for the same media; no
       literal byte count is written here. */
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = span_alloc;
    cfg.allocator.free = span_free;
    CHECK_EQ_U64(cogmaster_create(&cfg, &ref), COGMASTER_STATUS_OK);
    if (ref == NULL) {
        p_unload_game();
        p_deinit();
        return 1;
    }
    media.size = (uint32_t)sizeof media;
    media.machine = gg ? COGMASTER_MACHINE_GG : COGMASTER_MACHINE_SMS2;
    media.video_mode = gg ? COGMASTER_VIDEO_GG : COGMASTER_VIDEO_SMS;
    CHECK_EQ_U64(cogmaster_load(ref, &media), COGMASTER_STATUS_OK);
    size = cogmaster_state_size(ref);
    CHECK(size != 0u);
    CHECK_EQ_U64(p_serialize_size(), size);

    buf = (unsigned char *)malloc(size + STATE_TAIL);
    buf2 = (unsigned char *)malloc(size + STATE_TAIL);
    saved = (unsigned char *)malloc(size);
    CHECK(buf != NULL && buf2 != NULL && saved != NULL);
    if (buf == NULL || buf2 == NULL || saved == NULL || size == 0u) {
        free(buf);
        free(buf2);
        free(saved);
        cogmaster_destroy(ref);
        p_unload_game();
        p_deinit();
        return check_failures != 0 ? 1 : 0;
    }

    /* Refusals: NULL, a zero cached size, and one byte short. */
    CHECK(!p_serialize(NULL, size));
    CHECK(!p_serialize(buf, 0u));
    CHECK(!p_serialize(buf, size - 1u));
    CHECK(!p_unserialize(NULL, size));
    CHECK(!p_unserialize(buf, 0u));
    CHECK(!p_unserialize(buf, size - 1u));

    /* A save zeroes the tail; two saves of one state are equal; a padded
       buffer loads. */
    memset(buf, 0xAA, size + STATE_TAIL);
    memset(buf2, 0xAA, size + STATE_TAIL);
    CHECK(p_serialize(buf, size + STATE_TAIL));
    for (i = size; i < size + STATE_TAIL; i++) {
        if (buf[i] != 0u) {
            CHECK_EQ_HEX(buf[i], 0u);
            break;
        }
    }
    CHECK(p_serialize(buf2, size + STATE_TAIL));
    CHECK(memcmp(buf, buf2, size) == 0);
    CHECK(p_unserialize(buf, size + STATE_TAIL));
    CHECK_EQ_U64(p_serialize_size(), size);

    /* The cached size survives 60 frames, an unserialize and both frontend
       reset kinds (SOFT on the SMS, POWER on the Game Gear module). */
    for (i = 0u; i < 60u; i++) {
        (void)run_one();
    }
    CHECK_EQ_U64(p_serialize_size(), size);
    CHECK(p_serialize(saved, size));
    CHECK_EQ_U64(p_serialize_size(), size);
    CHECK(p_unserialize(saved, size));
    CHECK_EQ_U64(p_serialize_size(), size);
    p_reset();
    CHECK_EQ_U64(p_serialize_size(), size);
    p_reset();
    CHECK_EQ_U64(p_serialize_size(), size);
    /* Still the same size while a padded rewind buffer is loaded. */
    CHECK(p_unserialize(buf, size + STATE_TAIL));
    CHECK_EQ_U64(p_serialize_size(), size);

    /* Session A: a straight continuation, saved at frame 30. */
    for (i = 0u; i < STATE_FRAMES; i++) {
        (void)run_one();
    }
    CHECK(p_serialize(saved, size));
    CHECK_EQ_U64(p_serialize_size(), size);
    st_pcm_begin();
    for (i = 0u; i < STATE_FRAMES; i++) {
        (void)run_one();
        hash_frame(st_frames_a[i]);
    }
    st_pcm_hex(st_pcm_a);

    p_unload_game();
    CHECK_EQ_U64(p_serialize_size(), 0u);
    CHECK(!p_serialize(small, sizeof small));
    p_deinit();

    /* Session B: a different history, then the saved state. */
    p_set_environment(env);
    p_init();
    set_callbacks();
    state_audio();
    CHECK(p_load_game(NULL));
    for (i = 0u; i < 10u; i++) {
        (void)run_one();
    }
    CHECK(p_unserialize(saved, size));
    CHECK_EQ_U64(p_serialize_size(), size);
    st_pcm_begin();
    for (i = 0u; i < STATE_FRAMES; i++) {
        (void)run_one();
        hash_frame(st_frames_b[i]);
    }
    st_pcm_hex(st_pcm_b);
    for (i = 0u; i < STATE_FRAMES; i++) {
        CHECK(strcmp(st_frames_a[i], st_frames_b[i]) == 0);
    }
    CHECK(strcmp(st_pcm_a, st_pcm_b) == 0);

    /* The size survives a reset and then an unload clears it. */
    p_reset();
    CHECK_EQ_U64(p_serialize_size(), size);
    p_unload_game();
    CHECK_EQ_U64(p_serialize_size(), 0u);
    CHECK(!p_serialize(small, sizeof small));
    p_deinit();

    cogmaster_destroy(ref);
    free(buf);
    free(buf2);
    free(saved);
    return check_failures != 0 ? 1 : 0;
}

/* ---- state.presentation: a load leaves the presentation caches alone ---- */

#define STATE_PRESENT_FRAMES 16u
#define STATE_CURSOR_STEPS 6u
#define STATE_CURSOR_UP 4u

static char st_off[STATE_PRESENT_FRAMES][65];
static char st_ref[STATE_PRESENT_FRAMES][65];
static uint8_t st_stereo_image[32768];

/* One frame's delivered picture and PCM, hashed. */
static void state_frame_hash(char pic[65], char pcm[65])
{
    st_pcm_begin();
    (void)run_one();
    hash_frame(pic);
    st_pcm_hex(pcm);
}

/* A fresh session of the alternating shutter-eye image in one 3-D view. */
static void state_load_stereo(const char *view)
{
    struct retro_game_info game = {0};
    dev_stereo_image(st_stereo_image, 1);
    option_machine = "sms2";
    option_mode = "auto";
    option_region = "ntsc-u";
    option_view = "native";
    option_aspect = "6:5";
    option_fm = NULL;
    option_3d = view;
    option_port1 = NULL;
    option_port2 = NULL;
    option_crosshair = NULL;
    option_colour = NULL;
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    state_audio();
    game.data = st_stereo_image;
    game.size = sizeof st_stereo_image;
    CHECK(p_load_game(&game));
}

static int state_presentation(void)
{
    unsigned char *saved = NULL;
    size_t size = 0u, i;
    unsigned f;
    char frame_a[65], frame_b[65], pcm_a[65], pcm_b[65];

    /* The straight delivery: the same fresh run with the view off, then the
       chosen right eye. The first frame where they differ is f; this fixture
       makes its chosen-eye picture the one from f - 1. */
    state_load_stereo("off");
    for (i = 0u; i < STATE_PRESENT_FRAMES; i++) {
        (void)run_one();
        hash_frame(st_off[i]);
    }
    p_unload_game();
    p_deinit();

    state_load_stereo("right");
    for (i = 0u; i < STATE_PRESENT_FRAMES; i++) {
        (void)run_one();
        hash_frame(st_ref[i]);
    }
    p_unload_game();
    p_deinit();

    f = 0u;
    for (i = 0u; i < STATE_PRESENT_FRAMES; i++) {
        if (strcmp(st_ref[i], st_off[i]) != 0) {
            f = (unsigned)i + 1u;
            break;
        }
    }
    if (f < 2u || f + 3u > STATE_PRESENT_FRAMES) {
        fprintf(stderr, "presentation fixture: no usable differing frame (f=%u)\n", f);
        p_unload_game();
        p_deinit();
        return 1;
    }

    /* A third fresh session saves the chosen-eye state at f - 1, delivers the
       first opposite-eye frame, loads in place and must deliver it again and
       the next three frames exactly as the straight run did. */
    state_load_stereo("right");
    for (i = 0u; i + 1u < f; i++) {
        (void)run_one();
    }
    size = p_serialize_size();
    CHECK(size != 0u);
    saved = (unsigned char *)malloc(size);
    CHECK(saved != NULL);
    CHECK(p_serialize(saved, size));
    CHECK_EQ_U64(p_serialize_size(), size);
    state_frame_hash(frame_a, pcm_a);
    CHECK(strcmp(frame_a, st_ref[f - 1u]) == 0);
    CHECK(p_unserialize(saved, size));
    CHECK_EQ_U64(p_serialize_size(), size);
    state_frame_hash(frame_b, pcm_b);
    CHECK(strcmp(frame_b, st_ref[f - 1u]) == 0);
    CHECK(strcmp(pcm_b, pcm_a) == 0);
    for (i = f + 1u; i <= f + 3u; i++) {
        state_frame_hash(frame_a, pcm_a);
        CHECK(strcmp(frame_a, st_ref[i - 1u]) == 0);
    }
    p_unload_game();
    p_deinit();

    /* Negative control: a fresh load zeroes both caches as an unload does;
       restoring the saved state there delivers the raw opposite-eye frame, so
       the assertion above fails if the load zeroed the hold countdown. A reset
       of `last_eye` alone is not observable in this alternating-eye fixture. */
    state_load_stereo("right");
    CHECK(p_unserialize(saved, size));
    state_frame_hash(frame_b, pcm_b);
    CHECK(strcmp(frame_b, st_ref[f - 1u]) != 0);
    p_unload_game();
    p_deinit();
    free(saved);
    saved = NULL;

    /* Light Phaser: move the cursor from the pad, release every source, then
       save and load in place. The crosshair must stay where it was, and the
       guest's picture and PCM are the same frame twice. */
    gun_load("lphaser", "pad", "on", "red", RETRO_DEVICE_JOYPAD, RETRO_DEVICE_JOYPAD);
    state_audio();
    for (i = 0u; i < STATE_CURSOR_STEPS; i++) {
        gun_in.pad[0] = 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
        (void)run_one();
    }
    for (i = 0u; i < STATE_CURSOR_UP; i++) {
        gun_in.pad[0] = 1u << RETRO_DEVICE_ID_JOYPAD_UP;
        (void)run_one();
    }
    gun_in.pad[0] = 0u;
    gun_in.mouse[0][0] = gun_in.mouse[0][1] = 0;
    gun_in.stick[0][0] = gun_in.stick[0][1] = 0;
    size = p_serialize_size();
    CHECK(size != 0u);
    saved = (unsigned char *)malloc(size);
    CHECK(saved != NULL);
    CHECK(p_serialize(saved, size));
    state_frame_hash(frame_a, pcm_a);
    CHECK(p_unserialize(saved, size));
    state_frame_hash(frame_b, pcm_b);
    CHECK(strcmp(frame_a, frame_b) == 0);
    CHECK(strcmp(pcm_a, pcm_b) == 0);
    p_unload_game();
    p_deinit();
    free(saved);

    return check_failures != 0 ? 1 : 0;
}

/* ---- state.system_ram: the 8 KiB export and a host write round trip ---- */

/* The adapter fetches the system RAM from the public accessor on every call,
   so the pointer and length are NULL/0 before a load and after an unload, and
   the inline array's address across frames, a state load and a reload. A host
   write between frames must come back through serialize/unserialize, which
   proves the exported bytes are the state's own bytes. */
static int state_system_ram(void)
{
    unsigned char *state = NULL;
    uint8_t *ram = NULL, *again = NULL;
    uint8_t *ref_data = NULL;
    size_t size = 0u, ram_len = 0u, again_len = 0u, ref_len = 0u;
    cogmaster_config cfg = {0};
    cogmaster_media media = {0};
    cogmaster *ref = NULL;
    struct retro_system_av_info av;
    int gg;

    p_set_environment(env);
    p_init();
    set_callbacks();

    /* Nothing is exported before a load. */
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 0u);

    CHECK(p_load_game(NULL));
    memset(&av, 0, sizeof av);
    p_get_system_av_info(&av);
    gg = av.geometry.base_width == 160u;

    /* The length and address come from the library's accessor for the same
       card; the assertion below pins the documented 8 KiB of work RAM. */
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = span_alloc;
    cfg.allocator.free = span_free;
    CHECK_EQ_U64(cogmaster_create(&cfg, &ref), COGMASTER_STATUS_OK);
    if (ref == NULL) {
        p_unload_game();
        p_deinit();
        return 1;
    }
    media.size = (uint32_t)sizeof media;
    media.machine = gg ? COGMASTER_MACHINE_GG : COGMASTER_MACHINE_SMS2;
    media.video_mode = gg ? COGMASTER_VIDEO_GG : COGMASTER_VIDEO_SMS;
    CHECK_EQ_U64(cogmaster_load(ref, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_get_system_ram(ref, &ref_data, &ref_len), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(ref_len, 8192u);
    CHECK(ref_data != NULL);

    ram = (uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    ram_len = p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    CHECK(ram != NULL);
    CHECK_EQ_U64(ram_len, ref_len);

    size = p_serialize_size();
    CHECK(size != 0u);
    state = (unsigned char *)malloc(size);
    CHECK(state != NULL);
    if (ram == NULL || state == NULL) {
        free(state);
        cogmaster_destroy(ref);
        p_unload_game();
        p_deinit();
        return check_failures != 0 ? 1 : 0;
    }
    CHECK(!p_serialize(NULL, size));
    CHECK(!p_serialize(state, size - 1u));

    /* One frame does not move or resize the export. */
    (void)run_one();
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == ram);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), ram_len);

    /* A host write between frames survives serialize and unserialize, and the
       pointer and length are unchanged across the round trip. */
    ram[0x1F00] = 0xA5u;
    CHECK(p_serialize(state, size));
    ram[0x1F00] = 0x00u;
    CHECK_EQ_HEX(ram[0x1F00], 0x00u);
    CHECK(p_unserialize(state, size));
    CHECK_EQ_HEX(ram[0x1F00], 0xA5u);
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == ram);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), ram_len);

    /* A second state load leaves the pointer and length where they were. */
    CHECK(p_unserialize(state, size));
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == ram);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), ram_len);

    /* Unload clears the export; a reload gives a fresh accessor-equal pair,
       and loading the saved state there leaves it unchanged. */
    p_unload_game();
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 0u);
    CHECK(p_load_game(NULL));
    again = (uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    again_len = p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    CHECK(again != NULL);
    CHECK_EQ_U64(again_len, ref_len);
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == again);
    CHECK_EQ_U64(p_serialize_size(), size);
    CHECK(p_unserialize(state, size));
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == again);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), again_len);

    /* The battery descriptor (known none on this card) and an unrelated id
       keep their existing results. */
    CHECK(p_get_memory_data(RETRO_MEMORY_SAVE_RAM) == NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SAVE_RAM), 0u);
    CHECK(p_get_memory_data(RETRO_MEMORY_RTC) == NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_RTC), 0u);

    p_unload_game();
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) == NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 0u);
    p_deinit();

    free(state);
    cogmaster_destroy(ref);
    return check_failures != 0 ? 1 : 0;
}

/* ---- state.runahead: the run-ahead order through the adapter ---- */

#define RUNAHEAD_FRAMES 16u

static char ra_ref_frame[RUNAHEAD_FRAMES][65];
static char ra_ref_pcm[RUNAHEAD_FRAMES][65];
static uint8_t ra_content[32768];

/* A fresh session on owned content whose picture and sound both change every
   frame: each vblank it rewrites all 32 CRAM entries from a counter and
   reprograms PSG tone 0 from it. A restore that misses either half of the
   emulated state therefore shows a different frame, which the built-in test
   card (a static picture and silence) could not prove. The program is gun-free
   and 3-D-free, so a speculative frame advances no presentation cache. */
static void state_load_motion(void)
{
    /* DI; SP=$DFF0; reg0=$04 (mode 4); reg7=$00 (backdrop palette 0); reg1=$40
       (display on); JP $0080. */
    static const uint8_t boot[] = {0xF3, 0x31, 0xF0, 0xDF, 0x3E, 0x04, 0xD3, 0xBF, 0x3E, 0x80, 0xD3,
                                   0xBF, 0x3E, 0x00, 0xD3, 0xBF, 0x3E, 0x87, 0xD3, 0xBF, 0x3E, 0x40,
                                   0xD3, 0xBF, 0x3E, 0x81, 0xD3, 0xBF, 0xC3, 0x80, 0x00};
    /* At $0080: wait for the frame flag, bump a counter, rewrite all 32 CRAM
       entries from it so any palette index changes, reprogram tone 0 from it,
       then loop. */
    static const uint8_t loop[] = {
        0xDB, 0xBF, 0xB7, 0xF2, 0x80, 0x00, /* IN A,($BF); OR A; JP P,$0080 */
        0x21, 0x00, 0xC3, 0x34, 0x7E, 0x47, /* LD HL,$C300; INC (HL); LD A,(HL); LD B,A */
        0xAF, 0xD3, 0xBF,                   /* XOR A; OUT ($BF),A */
        0x3E, 0xC0, 0xD3, 0xBF,             /* LD A,$C0; OUT ($BF),A (CRAM write) */
        0x0E, 32,   0x78,                   /* LD C,32; LD A,B */
        0xD3, 0xBE, 0x3C, 0x0D, 0x20, 0xFA, /* OUT ($BE),A; INC A; DEC C; JR NZ,-6 */
        0x7E, 0xE6, 0x0F, 0xF6, 0x01, 0xF6, 0x80, 0xD3, 0x7F, /* tone 0 low latch */
        0x3E, 0x0F, 0xD3, 0x7F,                               /* tone 0 high bits */
        0x3E, 0x90, 0xD3, 0x7F,                               /* channel 0 volume 0 */
        0xC3, 0x80, 0x00};                                    /* JP $0080 */
    struct retro_game_info game = {0};

    memset(ra_content, 0, sizeof ra_content);
    memcpy(ra_content, boot, sizeof boot);
    memcpy(ra_content + 0x80u, loop, sizeof loop);
    memcpy(ra_content + 0x7FF0u, "TMR SEGA", 8u);
    ra_content[0x7FFFu] = 0x4Cu;

    option_machine = "sms2";
    option_mode = "auto";
    option_region = "ntsc-u";
    option_view = "native";
    option_aspect = "6:5";
    option_fm = NULL;
    option_3d = NULL;
    option_port1 = NULL;
    option_port2 = NULL;
    option_crosshair = NULL;
    option_colour = NULL;
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    state_audio();
    game.data = ra_content;
    game.size = sizeof ra_content;
    CHECK(p_load_game(&game));
}

/* The adapter's run-ahead order: save, run one speculative frame, restore,
   then run the shown frame. The speculative frame's audio is drained but left
   out of the digest, as a frontend discards run-ahead sound; the shown frame's
   picture and PCM must be the straight run's, frame by frame. The same is then
   proved with an independently loaded second module, where the speculative
   frame runs beside the primary. */
static int state_runahead(const char *module_path)
{
    unsigned char *saved = NULL;
    size_t size = 0u, i;
    char want[128], got_frame[65], got_pcm[65];
    struct retro_game_info game = {0};

    /* Reference: the straight run. */
    state_load_motion();
    size = p_serialize_size();
    CHECK(size != 0u);
    st_pcm_nonzero = 0u;
    for (i = 0u; i < RUNAHEAD_FRAMES; i++) {
        st_pcm_begin();
        (void)run_one();
        hash_frame(ra_ref_frame[i]);
        st_pcm_hex(ra_ref_pcm[i]);
    }
    p_unload_game();
    p_deinit();

    /* The fixture must move and sound, or the equality checks below pass
       vacuously; a repeated picture, a repeated PCM or silence fails here. */
    for (i = 1u; i < RUNAHEAD_FRAMES; i++) {
        if (strcmp(ra_ref_frame[i], ra_ref_frame[i - 1u]) == 0) {
            fprintf(stderr, "runahead fixture: frame %lu repeats the previous picture\n",
                    (unsigned long)i);
            check_failures++;
        }
        if (strcmp(ra_ref_pcm[i], ra_ref_pcm[i - 1u]) == 0) {
            fprintf(stderr, "runahead fixture: frame %lu repeats the previous PCM\n",
                    (unsigned long)i);
            check_failures++;
        }
    }
    if (st_pcm_nonzero == 0u) {
        fprintf(stderr, "runahead fixture: the delivered PCM is silent\n");
        check_failures++;
    }

    saved = (unsigned char *)malloc(size);
    CHECK(saved != NULL);
    if (saved == NULL || size == 0u) {
        free(saved);
        return check_failures != 0 ? 1 : 0;
    }

    /* Single instance: save, speculate with the digest off, restore, show. */
    state_load_motion();
    for (i = 0u; i < RUNAHEAD_FRAMES; i++) {
        size_t delivered;
        CHECK(p_serialize(saved, size));
        delivered = run_one_counted();
        if (delivered != 801u && delivered != 802u) {
            fprintf(stderr,
                    "runahead frame %lu: speculative step delivered %lu stereo frames, "
                    "expected 801 or 802\n",
                    (unsigned long)i, (unsigned long)delivered);
            check_failures++;
        }
        CHECK(p_unserialize(saved, size));
        (void)snprintf(want, sizeof want, "cogmaster: unserialize len=%zu size=%zu\n", size, size);
        CHECK(strcmp(last_log, want) == 0);
        st_pcm_begin();
        (void)run_one();
        hash_frame(got_frame);
        st_pcm_hex(got_pcm);
        if (strcmp(got_frame, ra_ref_frame[i]) != 0) {
            fprintf(stderr, "runahead frame %lu: the shown picture differs from the straight run\n",
                    (unsigned long)i);
            check_failures++;
        }
        if (strcmp(got_pcm, ra_ref_pcm[i]) != 0) {
            fprintf(stderr, "runahead frame %lu: the shown PCM differs from the straight run\n",
                    (unsigned long)i);
            check_failures++;
        }
    }
    CHECK_EQ_U64(p_serialize_size(), size);
    p_unload_game();
    p_deinit();

    /* Second instance: an independently loaded module restores the primary's
       state and runs the speculative frame, while the primary's shown frame
       still equals the straight run. */
    state_load_motion();
    CHECK(second_open(module_path));
    if (module2 == NULL) {
        fprintf(stderr, "runahead: the second module copy did not open\n");
        p_unload_game();
        p_deinit();
        free(saved);
        return 1;
    }
    second_callbacks();
    q_init();
    game.data = ra_content;
    game.size = sizeof ra_content;
    CHECK(q_load_game(&game));
    CHECK_EQ_U64(q_serialize_size(), size);
    for (i = 0u; i < RUNAHEAD_FRAMES; i++) {
        size_t delivered;
        CHECK(p_serialize(saved, size));
        CHECK(q_unserialize(saved, size));
        delivered = run_second_counted();
        if (delivered != 801u && delivered != 802u) {
            fprintf(stderr,
                    "runahead frame %lu: second-instance speculative step delivered %lu "
                    "stereo frames, expected 801 or 802\n",
                    (unsigned long)i, (unsigned long)delivered);
            check_failures++;
        }
        st_pcm_begin();
        (void)run_one();
        hash_frame(got_frame);
        st_pcm_hex(got_pcm);
        if (strcmp(got_frame, ra_ref_frame[i]) != 0) {
            fprintf(stderr,
                    "runahead frame %lu: the second-instance shown picture differs from the "
                    "straight run\n",
                    (unsigned long)i);
            check_failures++;
        }
        if (strcmp(got_pcm, ra_ref_pcm[i]) != 0) {
            fprintf(stderr,
                    "runahead frame %lu: the second-instance shown PCM differs from the straight "
                    "run\n",
                    (unsigned long)i);
            check_failures++;
        }
    }
    CHECK_EQ_U64(p_serialize_size(), size);
    CHECK_EQ_U64(q_serialize_size(), size);
    q_unload_game();
    q_deinit();
    second_close();
    p_unload_game();
    p_deinit();
    free(saved);
    return check_failures != 0 ? 1 : 0;
}

/* ---- state.older: a released library's state through retro_unserialize ---- */

#define STATE_OLD_CAP 400000u

static uint8_t st_old[STATE_OLD_CAP], st_before[STATE_OLD_CAP], st_after[STATE_OLD_CAP];

/* Reads a whole file of at most cap bytes; 0 and a failed check when it cannot. */
static size_t state_read(const char *path, uint8_t *buf, size_t cap)
{
    FILE *f = fopen(path, "rb");
    size_t n = f == NULL ? 0u : fread(buf, 1u, cap, f);
    int whole = f != NULL && fgetc(f) == EOF;
    if (f != NULL) {
        (void)fclose(f);
    }
    CHECK(n != 0u && whole);
    return whole ? n : 0u;
}

/* The core now holds the old state: a save equals it in every byte but the behaviour revision
   and API version (16 to 23) and the checksum (32 to 35), and carries the current revision. */
static void state_is_old(size_t size)
{
    CHECK(p_serialize(st_after, size));
    CHECK(memcmp(st_after, st_old, 16u) == 0);
    CHECK(memcmp(st_after + 24u, st_old + 24u, 8u) == 0);
    CHECK(memcmp(st_after + 36u, st_old + 36u, size - 36u) == 0);
    CHECK_EQ_U64(st_after[16], COGMASTER_BEHAVIOUR_REVISION);
    CHECK_EQ_U64(st_after[17] | st_after[18] | st_after[19], 0u);
}

/* The load is refused with a version status in the log, and the core is left as it was. */
static void state_old_refused(size_t size)
{
    char want[64];
    (void)snprintf(want, sizeof want, "cogmaster: unserialize refused, status %u\n",
                   (unsigned)COGMASTER_STATUS_ERR_STATE_VERSION);
    CHECK(p_serialize(st_before, size));
    CHECK(!p_unserialize(st_old, size));
    CHECK(strcmp(last_log, want) == 0);
    CHECK(p_serialize(st_after, size));
    CHECK(memcmp(st_before, st_after, size) == 0);
}

static int state_older(const char *rom_path, const char *state_path)
{
    static const int lenient[] = {-1, RETRO_SAVESTATE_CONTEXT_NORMAL,
                                  RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_BINARY,
                                  RETRO_SAVESTATE_CONTEXT_UNKNOWN};
    static uint8_t image[65536];
    size_t rom_size = state_read(rom_path, image, sizeof image);
    size_t size = state_read(state_path, st_old, sizeof st_old);
    struct retro_game_info game = {0};
    struct retro_system_av_info av;
    size_t i;

    p_set_environment(env);
    p_init();
    set_callbacks();
    game.data = image;
    game.size = rom_size;
    CHECK(rom_size != 0u && p_load_game(&game));
    if (size < 36u || p_serialize_size() != size) {
        CHECK_EQ_U64(p_serialize_size(), size);
        p_unload_game();
        p_deinit();
        return 1;
    }
    memset(&av, 0, sizeof av);
    p_get_system_av_info(&av);
    want_w = av.geometry.base_width;
    want_h = av.geometry.base_height;
    CHECK_EQ_U64(st_old[16], 30u);

    /* Well past the save point, so a load that did nothing cannot pass for one. */
    for (i = 0u; i < STATE_FRAMES; i++) {
        (void)run_one();
    }
    for (i = 0u; i < sizeof lenient / sizeof lenient[0]; i++) {
        (void)run_one();
        savestate_context = lenient[i];
        CHECK(p_unserialize(st_old, size));
        state_is_old(size);
    }

    savestate_context = RETRO_SAVESTATE_CONTEXT_ROLLBACK_NETPLAY;
    (void)run_one();
    state_old_refused(size);
    /* A state this core has just written still loads. */
    (void)run_one();
    CHECK(p_unserialize(st_before, size));
    CHECK(p_serialize(st_after, size));
    CHECK(memcmp(st_before, st_after, size) == 0);

    savestate_context = -1;
    (void)run_one();
    st_old[16] = (uint8_t)(COGMASTER_BEHAVIOUR_REVISION + 1u);
    cogmaster__state_seal(st_old, size);
    state_old_refused(size);

    p_unload_game();
    p_deinit();
    return check_failures != 0 ? 1 : 0;
}

static int state_test(const char *mode, const char *module_path)
{
    if (strcmp(mode, "roundtrip") == 0) {
        return state_roundtrip();
    }
    if (strcmp(mode, "presentation") == 0) {
        return state_presentation();
    }
    if (strcmp(mode, "system_ram") == 0) {
        return state_system_ram();
    }
    if (strcmp(mode, "runahead") == 0) {
        return state_runahead(module_path);
    }
    (void)module_path;
    fprintf(stderr, "unknown state mode %s\n", mode);
    return 2;
}
