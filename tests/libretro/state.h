/* The state proof: the adapter's size, save and load over the public API.
 *
 *   cogmaster-test-libretro-host <module> state roundtrip xrgb8888|rgb565
 *
 * The adapter caches the size from `cogmaster_state_size` after a load, saves
 * exactly that many bytes with a zeroed tail and loads exactly that many from a
 * longer buffer. The round trip is compared through the delivered picture and
 * PCM hashes only: session A runs 30 frames, saves, and continues another 30;
 * session B starts from a different history, loads the saved state and must
 * deliver the same 30 pictures and PCM. The size must stay equal after 60
 * frames, an unserialize and both frontend reset kinds. Never compares raw
 * state bytes. */
#define STATE_FRAMES 30u
#define STATE_TAIL 64u

static cogmaster__sha256 st_pcm;
static int st_pcm_on;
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
    if (!st_pcm_on) {
        return;
    }
    b[0] = (uint8_t)(l & 0xFFu);
    b[1] = (uint8_t)(l >> 8);
    b[2] = (uint8_t)(r & 0xFFu);
    b[3] = (uint8_t)(r >> 8);
    cogmaster__sha256_update(&st_pcm, b, sizeof b);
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

static int state_test(const char *mode)
{
    if (strcmp(mode, "roundtrip") == 0) {
        return state_roundtrip();
    }
    fprintf(stderr, "unknown state mode %s\n", mode);
    return 2;
}
