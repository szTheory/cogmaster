/* Loads the built libretro module at run time and calls it in the order a
 * frontend such as RetroArch does.
 *
 *   cogmaster-test-libretro-host <module> xrgb8888|rgb565 <sha256> W H AW AH
 *
 * <sha256> is the pinned card hash the runner's test also uses; W x H is the
 * expected crop and AW/AH the expected display aspect. The host turns the
 * 60th delivered frame back into RGB444, rows top to bottom, each dot low
 * byte first, and hashes it as cogmaster-run --hash does, so equal digests
 * mean the delivered frame equals the runner's byte for byte. Pixels are
 * read as native-endian integers, so a swapped channel order, 555 for 565 or
 * a swapped byte order fails here. In rgb565 mode the host registers no
 * batch audio callback, so the single-sample path runs. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../check.h"
#include "cogmaster.h"
#include "libretro.h"
#include "keyboard.h"
#include "palette.h"
#include "sha256.h"
#include "../fixtures/play.h"

#define MAX_W 256u
#define MAX_H 240u
#define FRAMES 60u
/* 4,375 frames at 1,640,625/27,379 Hz last exactly 3,504,512 samples at
   48,000 Hz (.planning/preparation/ARCHITECTURE.md section 5). */
#define AUDIO_FRAMES 4375u
#define AUDIO_SAMPLES 3504512u
#define POISON 0xA5u

/* a == b as doubles, printed with every digit. */
#define CHECK_EQ_DBL(a, b)                                                                         \
    do {                                                                                           \
        double check_a_ = (double)(a);                                                             \
        double check_b_ = (double)(b);                                                             \
        if (check_a_ != check_b_) {                                                                \
            fprintf(stderr, "%s:%d: %s == %s failed: %.17g != %.17g\n", __FILE__, __LINE__, #a,    \
                    #b, check_a_, check_b_);                                                       \
            check_failures++;                                                                      \
        }                                                                                          \
    } while (0)

/* ---- module loading ---- */

#ifdef _WIN32
static HMODULE module;
static int module_open(const char *path)
{
    module = LoadLibraryA(path);
    return module != NULL;
}
static void *module_sym(const char *name)
{
    FARPROC f = GetProcAddress(module, name);
    void *p = NULL;
    memcpy(&p, &f, sizeof p);
    return p;
}
static void module_close(void)
{
    FreeLibrary(module);
}
#else
static void *module;
static int module_open(const char *path)
{
    module = dlopen(path, RTLD_NOW);
    if (module == NULL) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
    }
    return module != NULL;
}
static void *module_sym(const char *name)
{
    return dlsym(module, name);
}
static void module_close(void)
{
    (void)dlclose(module);
}
#endif

/* A second, independent module instance, as RetroArch's second-instance
   run-ahead runs beside the first. It is a byte-for-byte copy of the module
   file opened into its own handle, so the two share no static state. */
static void *module2;

#ifdef _WIN32
static int module2_open(const char *path)
{
    module2 = LoadLibraryA(path);
    return module2 != NULL;
}
static void *module2_sym(const char *name)
{
    FARPROC f = GetProcAddress(module2, name);
    void *p = NULL;
    memcpy(&p, &f, sizeof p);
    return p;
}
static void module2_close(void)
{
    FreeLibrary(module2);
}
#else
static int module2_open(const char *path)
{
    module2 = dlopen(path, RTLD_NOW);
    if (module2 == NULL) {
        fprintf(stderr, "dlopen second: %s\n", dlerror());
    }
    return module2 != NULL;
}
static void *module2_sym(const char *name)
{
    return dlsym(module2, name);
}
static void module2_close(void)
{
    (void)dlclose(module2);
}
#endif

static char second_path[1024];

/* The 25 entry points, typed as libretro.h declares them (L7511-7840). */
static void(RETRO_CALLCONV *p_set_environment)(retro_environment_t);
static void(RETRO_CALLCONV *p_set_video_refresh)(retro_video_refresh_t);
static void(RETRO_CALLCONV *p_set_audio_sample)(retro_audio_sample_t);
static void(RETRO_CALLCONV *p_set_audio_sample_batch)(retro_audio_sample_batch_t);
static void(RETRO_CALLCONV *p_set_input_poll)(retro_input_poll_t);
static void(RETRO_CALLCONV *p_set_input_state)(retro_input_state_t);
static void(RETRO_CALLCONV *p_init)(void);
static void(RETRO_CALLCONV *p_deinit)(void);
static unsigned(RETRO_CALLCONV *p_api_version)(void);
static void(RETRO_CALLCONV *p_get_system_info)(struct retro_system_info *);
static void(RETRO_CALLCONV *p_get_system_av_info)(struct retro_system_av_info *);
static void(RETRO_CALLCONV *p_set_controller_port_device)(unsigned, unsigned);
static void(RETRO_CALLCONV *p_reset)(void);
static void(RETRO_CALLCONV *p_run)(void);
static size_t(RETRO_CALLCONV *p_serialize_size)(void);
static bool(RETRO_CALLCONV *p_serialize)(void *, size_t);
static bool(RETRO_CALLCONV *p_unserialize)(const void *, size_t);
static void(RETRO_CALLCONV *p_cheat_reset)(void);
static void(RETRO_CALLCONV *p_cheat_set)(unsigned, bool, const char *);
static bool(RETRO_CALLCONV *p_load_game)(const struct retro_game_info *);
static bool(RETRO_CALLCONV *p_load_game_special)(unsigned, const struct retro_game_info *, size_t);
static void(RETRO_CALLCONV *p_unload_game)(void);
static unsigned(RETRO_CALLCONV *p_get_region)(void);
static void *(RETRO_CALLCONV *p_get_memory_data)(unsigned);
static size_t(RETRO_CALLCONV *p_get_memory_size)(unsigned);

/* The second module's 25 entry points, one for one with the primary's. */
static void(RETRO_CALLCONV *q_set_environment)(retro_environment_t);
static void(RETRO_CALLCONV *q_set_video_refresh)(retro_video_refresh_t);
static void(RETRO_CALLCONV *q_set_audio_sample)(retro_audio_sample_t);
static void(RETRO_CALLCONV *q_set_audio_sample_batch)(retro_audio_sample_batch_t);
static void(RETRO_CALLCONV *q_set_input_poll)(retro_input_poll_t);
static void(RETRO_CALLCONV *q_set_input_state)(retro_input_state_t);
static void(RETRO_CALLCONV *q_init)(void);
static void(RETRO_CALLCONV *q_deinit)(void);
static unsigned(RETRO_CALLCONV *q_api_version)(void);
static void(RETRO_CALLCONV *q_get_system_info)(struct retro_system_info *);
static void(RETRO_CALLCONV *q_get_system_av_info)(struct retro_system_av_info *);
static void(RETRO_CALLCONV *q_set_controller_port_device)(unsigned, unsigned);
static void(RETRO_CALLCONV *q_reset)(void);
static void(RETRO_CALLCONV *q_run)(void);
static size_t(RETRO_CALLCONV *q_serialize_size)(void);
static bool(RETRO_CALLCONV *q_serialize)(void *, size_t);
static bool(RETRO_CALLCONV *q_unserialize)(const void *, size_t);
static void(RETRO_CALLCONV *q_cheat_reset)(void);
static void(RETRO_CALLCONV *q_cheat_set)(unsigned, bool, const char *);
static bool(RETRO_CALLCONV *q_load_game)(const struct retro_game_info *);
static bool(RETRO_CALLCONV *q_load_game_special)(unsigned, const struct retro_game_info *, size_t);
static void(RETRO_CALLCONV *q_unload_game)(void);
static unsigned(RETRO_CALLCONV *q_get_region)(void);
static void *(RETRO_CALLCONV *q_get_memory_data)(unsigned);
static size_t(RETRO_CALLCONV *q_get_memory_size)(unsigned);

static const char *missing;

/* ISO C has no conversion from void * to a function pointer, so the address
   is copied byte for byte. The first missing name is kept. */
#define RESOLVE(var, name)                                                                         \
    do {                                                                                           \
        void *p_ = module_sym(name);                                                               \
        if (p_ == NULL) {                                                                          \
            if (missing == NULL) {                                                                 \
                missing = name;                                                                    \
            }                                                                                      \
        } else {                                                                                   \
            memcpy(&(var), &p_, sizeof(var));                                                      \
        }                                                                                          \
    } while (0)

static void resolve_all(void)
{
    RESOLVE(p_set_environment, "retro_set_environment");
    RESOLVE(p_set_video_refresh, "retro_set_video_refresh");
    RESOLVE(p_set_audio_sample, "retro_set_audio_sample");
    RESOLVE(p_set_audio_sample_batch, "retro_set_audio_sample_batch");
    RESOLVE(p_set_input_poll, "retro_set_input_poll");
    RESOLVE(p_set_input_state, "retro_set_input_state");
    RESOLVE(p_init, "retro_init");
    RESOLVE(p_deinit, "retro_deinit");
    RESOLVE(p_api_version, "retro_api_version");
    RESOLVE(p_get_system_info, "retro_get_system_info");
    RESOLVE(p_get_system_av_info, "retro_get_system_av_info");
    RESOLVE(p_set_controller_port_device, "retro_set_controller_port_device");
    RESOLVE(p_reset, "retro_reset");
    RESOLVE(p_run, "retro_run");
    RESOLVE(p_serialize_size, "retro_serialize_size");
    RESOLVE(p_serialize, "retro_serialize");
    RESOLVE(p_unserialize, "retro_unserialize");
    RESOLVE(p_cheat_reset, "retro_cheat_reset");
    RESOLVE(p_cheat_set, "retro_cheat_set");
    RESOLVE(p_load_game, "retro_load_game");
    RESOLVE(p_load_game_special, "retro_load_game_special");
    RESOLVE(p_unload_game, "retro_unload_game");
    RESOLVE(p_get_region, "retro_get_region");
    RESOLVE(p_get_memory_data, "retro_get_memory_data");
    RESOLVE(p_get_memory_size, "retro_get_memory_size");
}

#define RESOLVE2(var, name)                                                                        \
    do {                                                                                           \
        void *p_ = module2_sym(name);                                                              \
        if (p_ == NULL) {                                                                          \
            if (missing == NULL) {                                                                 \
                missing = name;                                                                    \
            }                                                                                      \
        } else {                                                                                   \
            memcpy(&(var), &p_, sizeof(var));                                                      \
        }                                                                                          \
    } while (0)

static void resolve_second(void)
{
    RESOLVE2(q_set_environment, "retro_set_environment");
    RESOLVE2(q_set_video_refresh, "retro_set_video_refresh");
    RESOLVE2(q_set_audio_sample, "retro_set_audio_sample");
    RESOLVE2(q_set_audio_sample_batch, "retro_set_audio_sample_batch");
    RESOLVE2(q_set_input_poll, "retro_set_input_poll");
    RESOLVE2(q_set_input_state, "retro_set_input_state");
    RESOLVE2(q_init, "retro_init");
    RESOLVE2(q_deinit, "retro_deinit");
    RESOLVE2(q_api_version, "retro_api_version");
    RESOLVE2(q_get_system_info, "retro_get_system_info");
    RESOLVE2(q_get_system_av_info, "retro_get_system_av_info");
    RESOLVE2(q_set_controller_port_device, "retro_set_controller_port_device");
    RESOLVE2(q_reset, "retro_reset");
    RESOLVE2(q_run, "retro_run");
    RESOLVE2(q_serialize_size, "retro_serialize_size");
    RESOLVE2(q_serialize, "retro_serialize");
    RESOLVE2(q_unserialize, "retro_unserialize");
    RESOLVE2(q_cheat_reset, "retro_cheat_reset");
    RESOLVE2(q_cheat_set, "retro_cheat_set");
    RESOLVE2(q_load_game, "retro_load_game");
    RESOLVE2(q_load_game_special, "retro_load_game_special");
    RESOLVE2(q_unload_game, "retro_unload_game");
    RESOLVE2(q_get_region, "retro_get_region");
    RESOLVE2(q_get_memory_data, "retro_get_memory_data");
    RESOLVE2(q_get_memory_size, "retro_get_memory_size");
}

/* Copies the primary module to "<path>.second" and opens that copy, so the
   second instance shares no state with the first. Returns 0 on any failure
   and leaves no handle or copy behind. */
static int second_open(const char *path)
{
    FILE *in = NULL, *out = NULL;
    unsigned char buf[4096];
    size_t n;
    int ok = 0;

    if ((size_t)snprintf(second_path, sizeof second_path, "%s.second", path) >=
        sizeof second_path) {
        return 0;
    }
    in = fopen(path, "rb");
    if (in == NULL) {
        return 0;
    }
    out = fopen(second_path, "wb");
    if (out == NULL) {
        fclose(in);
        return 0;
    }
    while ((n = fread(buf, 1u, sizeof buf, in)) != 0u) {
        if (fwrite(buf, 1u, n, out) != n) {
            goto done;
        }
    }
    if (!feof(in)) {
        goto done;
    }
    if (fclose(out) != 0) {
        out = NULL;
        goto done;
    }
    out = NULL;
    fclose(in);
    in = NULL;
    if (!module2_open(second_path)) {
        goto done;
    }
    resolve_second();
    if (missing != NULL) {
        module2_close();
        module2 = NULL;
        goto done;
    }
    ok = 1;
done:
    if (in != NULL) {
        fclose(in);
    }
    if (out != NULL) {
        fclose(out);
    }
    if (!ok) {
        remove(second_path);
        second_path[0] = '\0';
    }
    return ok;
}

static void second_close(void)
{
    if (module2 != NULL) {
        module2_close();
        module2 = NULL;
    }
    if (second_path[0] != '\0') {
        remove(second_path);
        second_path[0] = '\0';
    }
}

/* ---- frontend callbacks: record what the core does ---- */

static int rgb565; /* the mode: 0 xrgb8888, 1 rgb565 */
static unsigned want_w, want_h;
static int no_game_calls, no_game_value;
static int pixel_format_calls;
static enum retro_pixel_format pixel_format = RETRO_PIXEL_FORMAT_0RGB1555;
static unsigned video_calls, video_bad;
static unsigned char frame[MAX_W * MAX_H * 4u];
static size_t sample_frames;
static unsigned sample_nonzero;
static unsigned batch_calls;
static size_t batch_frames;
static unsigned batch_nonzero;
static unsigned content_frame, poll_calls;
static int content_mode;
static int content_gg;
/* The held-pad mode: frame_test sets one pad byte for the whole run, so a
   fixture's power-on button read sees bit 4 (B) or bit 5 (A) on port 0. */
static unsigned frame_pad;
static int frame_pad_set;
/* The keyboard mode: the frontend reports the matrix's row 0 col 0 key (RETROK_1) as down on the
   keyboard device, so a poll that reaches the PPI is proved while no pad is attached. */
static int keyboard_mode;
/* The fixture leg: the assembled sc3000_keyboard.sg is driven through the frontend keyboard, joypad
   and Select interfaces one frame at a time, so the fixture's mailbox must match the runner's. */
static int kb_fixture_mode;
static unsigned kb_keys[8];
static int kb_key_count;
static unsigned kb_p1, kb_p2, kb_reset;
/* The Terebi Oekaki mode: the SG-1000 tablet driven through the frontend lightgun, the pen as its
   trigger and the aim as its screen pointer, one scripted frame at a time, so the fixture's mailbox
   must match the runner's. */
static int terebi_mode;
static unsigned terebi_pen;
static uint32_t terebi_aim_x, terebi_aim_y;
static unsigned descriptors_calls, controllers_calls;
static unsigned options_calls;
static const char *option_machine, *option_mode, *option_region, *option_aspect, *option_view,
    *option_fm, *option_port1, *option_port2, *option_3d, *option_crosshair, *option_colour;
static unsigned log_lines;
static char last_log[128];
/* Set when the adapter's fixed Megacart load line was seen, so the refused-load
   control can prove no board was named. */
static int log_megacart;
/* Set when the adapter's fixed Multicart load line was seen: the success report
   for the 2 MiB board, so a core that stops logging it fails the load test. */
static int log_multicart;
/* Set when a log line carried the refusal token `unsupported:`, so a refused
   load that names nothing leaves this zero and the refusal test goes red. */
static int log_refusal;
/* The adapter's board line, parsed into its name and RAM, so a parity row can
   assert the host loaded the same board the runner probed. Other lines leave
   the capture untouched; it is cleared with the board flags below. */
static char log_board[64];
static unsigned log_board_ram;
/* The system folder the frontend answers, how many times it was asked, and whether it answers false
   while still filling the path in. The boot option is the player's choice: fast unless a case says.
 */
static const char *system_dir;
static unsigned system_dir_calls;
static int system_dir_false;
static const char *option_boot = "fast";
/* The savestate context the frontend answers; -1 is a frontend that does not know the call. */
static int savestate_context = -1;
static bool option_update, running;
static unsigned geometry_calls;
static struct retro_game_geometry notified;
/* The options mode: the machine option's values are asserted at registration and each machine is
   loaded for its work-RAM size. Set only by the options case, so no other case pays for it. */
static int options_mode;

static void check_string(const char *what, const char *got, const char *want);

/* The machine option is complete and in order: the six values, so a profile cannot ship without a
   way to select it or with a value the loader cannot resolve. */
static void check_machine_options(const struct retro_core_option_v2_definition *defs)
{
    static const char *const want[6] = {"auto", "sms2", "sms1", "gg", "sg1000", "sc3000"};
    const struct retro_core_option_v2_definition *machine = NULL;
    for (const struct retro_core_option_v2_definition *d = defs; d->key != NULL; d++) {
        if (strcmp(d->key, "cogmaster_machine") == 0) {
            machine = d;
        }
    }
    CHECK(machine != NULL);
    if (machine == NULL) {
        return;
    }
    for (unsigned i = 0u; i < 6u; i++) {
        check_string("machine option value", machine->values[i].value, want[i]);
    }
    CHECK(machine->values[6].value == NULL);
}

static void RETRO_CALLCONV log_line(enum retro_log_level level, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    (void)vsnprintf(last_log, sizeof last_log, fmt, args);
    va_end(args);
    CHECK(level >= RETRO_LOG_DEBUG && strncmp(last_log, "cogmaster: ", 11u) == 0);
    if (strstr(last_log, "board megacart ram 32768") != NULL)
        log_megacart = 1;
    if (strstr(last_log, "board multicart ram 32768") != NULL)
        log_multicart = 1;
    if (strstr(last_log, "unsupported:") != NULL)
        log_refusal = 1;
    (void)sscanf(last_log, "cogmaster: board %63s ram %u", log_board, &log_board_ram);
    log_lines++;
}

static bool RETRO_CALLCONV env(unsigned cmd, void *data)
{
    if (cmd == RETRO_ENVIRONMENT_GET_LOG_INTERFACE) {
        ((struct retro_log_callback *)data)->log = log_line;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_VARIABLE) {
        struct retro_variable *v = data;
        if (strcmp(v->key, "cogmaster_machine") == 0)
            v->value = option_machine;
        if (strcmp(v->key, "cogmaster_gg_mode") == 0)
            v->value = option_mode;
        if (strcmp(v->key, "cogmaster_region") == 0)
            v->value = option_region;
        if (strcmp(v->key, "cogmaster_gg_aspect") == 0)
            v->value = option_aspect;
        if (strcmp(v->key, "cogmaster_gg_view") == 0)
            v->value = option_view;
        if (strcmp(v->key, "cogmaster_fm") == 0)
            v->value = option_fm;
        if (strcmp(v->key, "cogmaster_port1") == 0)
            v->value = option_port1;
        if (strcmp(v->key, "cogmaster_port2") == 0)
            v->value = option_port2;
        if (strcmp(v->key, "cogmaster_3d_view") == 0)
            v->value = option_3d;
        if (strcmp(v->key, "cogmaster_crosshair") == 0)
            v->value = option_crosshair;
        if (strcmp(v->key, "cogmaster_crosshair_colour") == 0)
            v->value = option_colour;
        if (strcmp(v->key, "cogmaster_boot") == 0)
            v->value = option_boot;
        return v->value != NULL;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY) {
        system_dir_calls++;
        *(const char **)data = system_dir;
        return system_dir_false == 0;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT) {
        if (savestate_context < 0)
            return false;
        *(int *)data = savestate_context;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE) {
        *(bool *)data = option_update;
        option_update = false;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_GEOMETRY) {
        CHECK(running);
        notified = *(struct retro_game_geometry *)data;
        geometry_calls++;
        return false;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION) {
        *(unsigned *)data = 2u;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2) {
        const struct retro_core_options_v2 *options = data;
        CHECK(options->definitions != NULL);
        options_calls++;
        if (options_mode) {
            check_machine_options(options->definitions);
        }
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_CONTROLLER_INFO) {
        const struct retro_controller_info *ports = data;
        controllers_calls++;
        CHECK_EQ_U64(ports[0].num_types, 3u);
        CHECK_EQ_U64(ports[1].num_types, 3u);
        CHECK_EQ_U64(ports[0].types[0].id, RETRO_DEVICE_JOYPAD);
        CHECK_EQ_U64(ports[0].types[1].id, RETRO_DEVICE_NONE);
        CHECK_EQ_U64(ports[0].types[2].id, RETRO_DEVICE_LIGHTGUN);
        CHECK_EQ_U64(ports[1].types[2].id, RETRO_DEVICE_LIGHTGUN);
        CHECK_EQ_U64(ports[2].num_types, 0u);
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS) {
        const struct retro_input_descriptor *desc = data;
        unsigned n = 0u;
        descriptors_calls++;
        while (n < 32u && desc[n].description != NULL) {
            CHECK(desc[n].port < 2u);
            CHECK(desc[n].device == RETRO_DEVICE_JOYPAD || desc[n].device == RETRO_DEVICE_LIGHTGUN);
            n++;
        }
        CHECK_EQ_U64(n, 18u);
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME) {
        no_game_calls++;
        no_game_value = *(const bool *)data ? 1 : 0;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT) {
        pixel_format_calls++;
        pixel_format = *(const enum retro_pixel_format *)data;
        return true;
    }
    return false;
}

/* Keeps the rows of the last frame, packed, in the module's own byte order.
   A frame of the wrong size or pitch is counted and not kept. */
static void RETRO_CALLCONV video(const void *data, unsigned width, unsigned height, size_t pitch)
{
    size_t row = (size_t)want_w * (rgb565 ? 2u : 4u);
    unsigned y;
    video_calls++;
    if (data == NULL || width != want_w || height != want_h || pitch != row) {
        fprintf(stderr, "video: %ux%u pitch %lu, expected %ux%u pitch %lu%s\n", width, height,
                (unsigned long)pitch, want_w, want_h, (unsigned long)row,
                data == NULL ? " (NULL data)" : "");
        video_bad++;
        return;
    }
    for (y = 0; y < height; y++) {
        memcpy(&frame[y * row], (const unsigned char *)data + y * pitch, row);
    }
}

static void RETRO_CALLCONV sample(int16_t left, int16_t right)
{
    sample_frames++;
    if (left != 0 || right != 0) {
        sample_nonzero++;
    }
}

static size_t RETRO_CALLCONV batch(const int16_t *data, size_t frames)
{
    size_t i;
    batch_calls++;
    batch_frames += frames;
    CHECK(frames <= 966u);
    for (i = 0; i < frames * 2u; i++) {
        if (data[i] != 0) {
            batch_nonzero++;
        }
    }
    return frames;
}

static void RETRO_CALLCONV on_poll(void)
{
    poll_calls++;
}

/* The frontend's screen coordinate (-32767 to 32767, 0 the centre) that the adapter's
   cogmaster__aim_from_screen maps through a size-dot crop to the 1-based field dot aim. Its
   aim_axis is origin + ((u * size) >> 16) + 1 with u = s + 32768, so u is the smallest integer
   whose product reaches (aim - 1) * 65536 / size; aim 1 is the first dot and never the parked 0 0.
 */
static int32_t screen_for_aim(uint32_t size, uint32_t aim)
{
    uint32_t u = aim <= 1u ? 1u : ((aim - 1u) * 65536u + size - 1u) / size;
    return (int32_t)u - 32768;
}

static int16_t RETRO_CALLCONV input(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (terebi_mode && port == 0u && device == RETRO_DEVICE_LIGHTGUN && index == 0u) {
        if (id == (unsigned)RETRO_DEVICE_ID_LIGHTGUN_IS_OFFSCREEN) {
            return (int16_t)(terebi_pen ? 0 : 1);
        }
        if (id == (unsigned)RETRO_DEVICE_ID_LIGHTGUN_SCREEN_X) {
            return (int16_t)screen_for_aim(256u, terebi_aim_x);
        }
        if (id == (unsigned)RETRO_DEVICE_ID_LIGHTGUN_SCREEN_Y) {
            return (int16_t)screen_for_aim(192u, terebi_aim_y);
        }
        if (id == (unsigned)RETRO_DEVICE_ID_LIGHTGUN_TRIGGER) {
            return (int16_t)(terebi_pen ? 1 : 0);
        }
        return 0;
    }
    if (kb_fixture_mode) {
        if (device == RETRO_DEVICE_KEYBOARD && port == 0u && index == 0u) {
            for (int i = 0; i < kb_key_count; i++) {
                if (id == (unsigned)kb_keys[i]) {
                    return 1;
                }
            }
            return 0;
        }
        if (device == RETRO_DEVICE_JOYPAD && index == 0u) {
            if (id == (unsigned)RETRO_DEVICE_ID_JOYPAD_SELECT) {
                return kb_reset != 0u ? 1 : 0;
            }
            static const unsigned btn[6] = {
                RETRO_DEVICE_ID_JOYPAD_UP,   RETRO_DEVICE_ID_JOYPAD_DOWN,
                RETRO_DEVICE_ID_JOYPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_RIGHT,
                RETRO_DEVICE_ID_JOYPAD_B,    RETRO_DEVICE_ID_JOYPAD_A};
            unsigned pad = port == 0u ? kb_p1 : kb_p2;
            for (int b = 0; b < 6; b++) {
                if (id == (unsigned)btn[b]) {
                    return (int16_t)((pad >> b) & 1u);
                }
            }
            return 0;
        }
        return 0;
    }
    if (frame_pad_set && port == 0u && device == RETRO_DEVICE_JOYPAD && index == 0u) {
        if (id == (unsigned)RETRO_DEVICE_ID_JOYPAD_B) {
            return (int16_t)((frame_pad >> 4) & 1u);
        }
        if (id == (unsigned)RETRO_DEVICE_ID_JOYPAD_A) {
            return (int16_t)((frame_pad >> 5) & 1u);
        }
    }
    if (keyboard_mode && port == 0u && device == RETRO_DEVICE_KEYBOARD && index == 0u &&
        id == (unsigned)RETROK_1) {
        return 1;
    }
    if (content_mode && port == 0u && device == RETRO_DEVICE_JOYPAD && index == 0u &&
        id == (unsigned)(content_gg ? RETRO_DEVICE_ID_JOYPAD_START : RETRO_DEVICE_ID_JOYPAD_B)) {
        CHECK_EQ_U64(poll_calls, content_frame);
        return content_frame == 5u || content_frame == 6u || content_frame == 8u ? 1 : 0;
    }
    return 0;
}

/* got must equal want; prints both. */
static void check_string(const char *what, const char *got, const char *want)
{
    if (got == NULL || strcmp(got, want) != 0) {
        fprintf(stderr, "%s: got \"%s\", expected \"%s\"\n", what, got != NULL ? got : "(null)",
                want);
        check_failures++;
    }
}

/* ---- the delivered frame as the runner's crop ---- */

/* Rebuilds the RGB444 dot at index i of the captured frame. The conversions
   repeat each channel's bits, so the top bits are the original channel; the
   dot is converted forward again and must give the delivered pixel back,
   which shows the conversion lost nothing. Returns 0 on a pixel no RGB444
   dot produces. */
static int to_rgb444(uint32_t i, uint16_t *out)
{
    if (rgb565) {
        uint16_t px;
        memcpy(&px, &frame[2u * i], sizeof px);
        uint32_t r = (uint32_t)(px >> 11) >> 1;
        uint32_t g = (uint32_t)((px >> 5) & 63u) >> 2;
        uint32_t b = (uint32_t)(px & 31u) >> 1;
        *out = (uint16_t)(b << 8 | g << 4 | r);
        return cogmaster__rgb444_to_rgb565(*out) == px;
    }
    uint32_t px;
    memcpy(&px, &frame[4u * i], sizeof px);
    uint32_t r = ((px >> 16) & 0xFFu) >> 4;
    uint32_t g = ((px >> 8) & 0xFFu) >> 4;
    uint32_t b = (px & 0xFFu) >> 4;
    *out = (uint16_t)(b << 8 | g << 4 | r);
    return cogmaster__rgb444_to_rgb888(*out) == (px & 0xFFFFFFu);
}

/* Hashes the captured frame as cogmaster-run --hash hashes the crop. */
static void hash_frame(char hex[65])
{
    cogmaster__sha256 s;
    uint8_t digest[32];
    uint8_t dot[2];
    uint32_t i, lossy = 0;
    cogmaster__sha256_init(&s);
    for (i = 0; i < want_w * want_h; i++) {
        uint16_t c = 0;
        if (!to_rgb444(i, &c)) {
            if (lossy == 0) {
                fprintf(stderr, "first pixel no RGB444 dot gives: (%u,%u)\n", i % want_w,
                        i / want_w);
            }
            lossy++;
        }
        dot[0] = (uint8_t)(c & 0xFFu);
        dot[1] = (uint8_t)(c >> 8);
        cogmaster__sha256_update(&s, dot, sizeof dot);
    }
    CHECK_EQ_U64(lossy, 0);
    cogmaster__sha256_final(&s, digest);
    cogmaster__sha256_hex(digest, hex);
}

/* Compares the captured frame with an earlier one; prints the first
   differing pixel. */
static void check_same(const unsigned char *first, unsigned run)
{
    size_t bpp = rgb565 ? 2u : 4u;
    size_t i, n = (size_t)want_w * want_h * bpp;
    for (i = 0; i < n; i++) {
        if (frame[i] != first[i]) {
            size_t px = i / bpp;
            fprintf(stderr, "frame %u differs from frame 1 at (%lu,%lu)\n", run,
                    (unsigned long)(px % want_w), (unsigned long)(px / want_w));
            check_failures++;
            return;
        }
    }
}

/* Runs one frame into a poisoned copy; returns the stereo frames of audio
   it delivered. */
static size_t run_one(void)
{
    size_t before = batch_frames + sample_frames;
    memset(frame, POISON, sizeof frame);
    running = true;
    p_run();
    running = false;
    return batch_frames + sample_frames - before;
}

/* Runs one frame on the second instance. Its delivered audio reaches the same
   callbacks as the primary's, so the digest and counter see it too. */
static void run_second(void)
{
    running = true;
    q_run();
    running = false;
}

/* Sets the frontend callbacks, as a frontend does after retro_init. */
static void set_callbacks(void)
{
    p_set_video_refresh(video);
    p_set_audio_sample(sample);
    p_set_audio_sample_batch(rgb565 ? NULL : batch);
    p_set_input_poll(on_poll);
    p_set_input_state(input);
}

static unsigned parse(const char *s)
{
    return (unsigned)strtoul(s, NULL, 10);
}

/* The same production module, owned ROM, script and independent pixels as
   the runner. All scripted levels belong to this frontend. */
static int content_test(const char *path, const char *digest)
{
    uint8_t image[32768];
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return 1;
    }
    size_t n = fread(image, 1u, sizeof image, f);
    CHECK_EQ_U64(n, sizeof image);
    CHECK_EQ_U64(fclose(f), 0u);
    content_gg = (image[0x7FFFu] >> 4) == 6u;
    want_w = content_gg ? 160u : 256u;
    want_h = content_gg ? 144u : 192u;
    content_mode = 1;
    p_set_environment(env);
    p_init();
    set_callbacks();
    struct retro_game_info game = {0};
    game.data = image;
    game.size = n;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    if (!loaded) {
        p_deinit();
        return 1;
    }
    CHECK_EQ_U64(descriptors_calls, 1u);
    CHECK_EQ_U64(controllers_calls, 1u);
    for (content_frame = 1u; content_frame <= 14u; content_frame++) {
        unsigned before = video_calls;
        (void)run_one();
        CHECK_EQ_U64(video_calls, before + 1u);
        CHECK_EQ_U64(poll_calls, content_frame);
        if (content_frame >= 4u) {
            uint32_t scroll = content_frame >= 8u ? 2u : (content_frame >= 5u ? 1u : 0u);
            for (uint32_t y = 0u; y < want_h; y++) {
                for (uint32_t x = 0u; x < want_w; x++) {
                    uint16_t got;
                    uint16_t expected = play_pixel(x + (content_gg ? 48u : 0u),
                                                   y + (content_gg ? 24u : 0u), scroll);
                    if (!to_rgb444(y * want_w + x, &got) || got != expected) {
                        CHECK_EQ_HEX(got, expected);
                        p_deinit();
                        return 1;
                    }
                }
            }
        }
    }
    char hex[65];
    hash_frame(hex);
    check_string("content runner digest", hex, digest);
    CHECK_EQ_U64(video_bad, 0u);
    /* A disconnected device and absent state callback both submit released
       levels, even while the frontend's scripted button would be held. */
    for (unsigned mode = 0u; mode < 3u; mode++) {
        CHECK(p_load_game(&game));
        poll_calls = 0u;
        p_set_input_poll(on_poll);
        p_set_input_state(input);
        p_set_controller_port_device(0u, mode == 0u ? RETRO_DEVICE_NONE : RETRO_DEVICE_JOYPAD);
        if (mode == 1u) {
            p_set_input_state(NULL);
        }
        if (mode == 2u) {
            p_set_input_poll(NULL);
        }
        for (content_frame = 1u; content_frame <= 14u; content_frame++) {
            (void)run_one();
        }
        for (uint32_t y = 0u; y < want_h; y++) {
            for (uint32_t x = 0u; x < want_w; x++) {
                uint16_t got;
                CHECK(to_rgb444(y * want_w + x, &got));
                uint16_t expected =
                    play_pixel(x + (content_gg ? 48u : 0u), y + (content_gg ? 24u : 0u), 0u);
                if (got != expected) {
                    CHECK_EQ_HEX(got, expected);
                    p_deinit();
                    return 1;
                }
            }
        }
    }
    p_unload_game();
    p_deinit();
    return check_failures != 0 ? 1 : 0;
}

/* The adapter's cheat entry points over the owned comparison image: the full
   Game Genie lifecycle. A typed code reaches the instance table and changes the
   delivered frame; disabling it, resetting, or changing content returns to the
   pinned picture; both accepted lengths decode; the first match in slot order
   wins; hostile input is refused with a closed token and never echoed; and a
   state load leaves the table in force. The fixture paints its picture once at
   startup, so a code takes effect on the next boot; both reset kinds preserve
   the instance table, so the code stays in force across the reboot. A reload
   proves the mirror is emptied: a stale lower slot would be re-added first and
   win. The clear is the one lr_unload call shared by load, unload and deinit;
   only the reload is independently observable here, because the next load
   would clear anyway. Loaded exactly as frame_test loads it, at the 256 x 192
   crop. The Pro Action Replay sub-case then loads the work-RAM fixture from
   ram_path and proves the eight-digit kind rides the mirror into the instance
   table, changes the picture, returns on disable and survives a state load.
   The X-Terminator sub-case then pairs the di and ei fixtures: on the di
   work-RAM fixture the prefixed form writes nothing while the bare eight-digit
   spelling writes as Pro Action Replay, and on the interrupt fixture the
   prefixed form writes at the accepted $0038 interrupt and returns on
   disable. */
#define CHEAT_ON "008-A6E-E6E"
#define CHEAT_ON_SHORT "008-A6E"
#define CHEAT_ALT "0E8-A6E-E6E"
/* Nine digits, compare $03: the fixture's $01 does not match. */
#define CHEAT_COMPARE_MISS "008-A6E-E66"
/* Decodes to $9000 on this 32 KiB ROM_ONLY image: the core refuses it. */
#define CHEAT_RANGE "000-006-000"
/* An eight-digit Pro Action Replay code for the work-RAM fixture: prefix 00,
   address $C200, data $2A. On the SG-1000 profile the add is refused. */
#define CHEAT_RAM_ON "00C2002A"
/* An eight-digit X-Terminator code for the interrupt fixture: prefix 00, data
   $42, address $C300 stored little-endian, the byte the cheat_xt handler reads.
   On the di work-RAM fixture the same digits as a bare code are Pro Action
   Replay; the prefix selects the interrupt-gated kind. */
#define CHEAT_XT_ON "xt:004200C3"
/* An eight-digit X-Terminator code for the di work-RAM fixture: prefix 00, data
   $2A, address $C200. It writes nothing there because the guest runs di; the
   same digits written bare write $2A as Pro Action Replay. */
#define CHEAT_XT_RAM "xt:002A00C2"

/* Reloads the same image; a failed load counts as a failure. */
static void cheat_reload(const struct retro_game_info *game)
{
    CHECK(p_load_game(game));
}

/* Boots on the currently loaded content, runs FRAMES frames and hashes the
   delivered crop. A code set since the last load is in force across the boot. */
static void cheat_boot_hash(char hex[65])
{
    p_reset();
    for (unsigned i = 0; i < FRAMES; i++) {
        (void)run_one();
    }
    hash_frame(hex);
}

/* A load the core refuses after retro_load_game's leading unload: the probe
   succeeds before the options apply, then the profile rejects PAL on a Game
   Gear (src/instance.c). Isolated here so a later clamp of PAL on a Game Gear
   can repoint it at the 8 KiB image the X-Terminator rule refuses. Both option
   globals are cleared so later cases do not inherit the profile. */
static bool cheat_refuse_load(const struct retro_game_info *game)
{
    bool loaded;
    option_machine = "gg";
    option_region = "pal";
    loaded = p_load_game(game);
    option_machine = NULL;
    option_region = NULL;
    return loaded;
}

static int cheat_test(const char *path, const char *baseline, const char *on, const char *ram_path,
                      const char *ram_baseline, const char *ram_on, const char *xt_path)
{
    static uint8_t image[32768];
    static uint8_t ram_image[32768];
    static uint8_t xt_image[32768];
    struct retro_game_info game = {0};
    struct retro_game_info ram_game = {0};
    struct retro_game_info xt_game = {0};
    FILE *f = fopen(path, "rb");
    FILE *rf;
    FILE *xf;
    char hex[65], alt[65];
    size_t state_size;
    unsigned char *state_buf;
    if (f == NULL) {
        return 1;
    }
    size_t n = fread(image, 1u, sizeof image, f);
    CHECK_EQ_U64(n, sizeof image);
    CHECK_EQ_U64(fclose(f), 0u);
    game.data = image;
    game.size = n;
    rf = fopen(ram_path, "rb");
    if (rf == NULL) {
        return 1;
    }
    size_t ram_n = fread(ram_image, 1u, sizeof ram_image, rf);
    CHECK_EQ_U64(ram_n, sizeof ram_image);
    CHECK_EQ_U64(fclose(rf), 0u);
    ram_game.data = ram_image;
    ram_game.size = ram_n;
    xf = fopen(xt_path, "rb");
    if (xf == NULL) {
        return 1;
    }
    size_t xt_n = fread(xt_image, 1u, sizeof xt_image, xf);
    CHECK_EQ_U64(xt_n, sizeof xt_image);
    CHECK_EQ_U64(fclose(xf), 0u);
    xt_game.data = xt_image;
    xt_game.size = xt_n;
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();

    /* Baseline, then the nine- and six-digit forms and the disable. */
    cheat_reload(&game);
    for (unsigned i = 0; i < FRAMES; i++) {
        (void)run_one();
    }
    hash_frame(hex);
    check_string("cheat baseline digest", hex, baseline);
    p_cheat_set(0u, true, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat on digest", hex, on);
    p_cheat_set(0u, false, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat disabled digest", hex, baseline);
    p_cheat_set(0u, true, CHEAT_ON);
    p_cheat_set(0u, true, CHEAT_ON_SHORT);
    cheat_boot_hash(hex);
    check_string("cheat six-digit digest", hex, on);

    /* A compare byte that does not match the fixture's $01 leaves the picture at
       the baseline, so the adapter's has_compare/compare mapping is exercised:
       dropping the gate would substitute $00 and show the on picture. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_COMPARE_MISS);
    cheat_boot_hash(hex);
    check_string("cheat compare miss digest", hex, baseline);

    /* X: the fresh-load picture of a distinct code, needed to tell a cleared
       mirror from a merely cleared instance table below. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ALT);
    cheat_boot_hash(alt);
    if (strcmp(alt, baseline) == 0 || strcmp(alt, on) == 0) {
        fprintf(stderr, "cheat: the second code does not give its own picture\n");
        check_failures++;
    }

    /* Set replaces by index: the second code at the same index, not a merge. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ON);
    p_cheat_set(0u, true, CHEAT_ALT);
    cheat_boot_hash(hex);
    check_string("cheat replace digest", hex, alt);

    /* Two matching codes: the lower index wins. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ON);
    p_cheat_set(1u, true, CHEAT_ALT);
    cheat_boot_hash(hex);
    check_string("cheat index order digest", hex, on);

    /* Reset clears: a code in force, then reset, returns to the baseline. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat before reset digest", hex, on);
    p_cheat_reset();
    cheat_boot_hash(hex);
    check_string("cheat after reset digest", hex, baseline);

    /* An empty or NULL code is a no-op: the enabled code stays in force. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat before empty digest", hex, on);
    p_cheat_set(0u, true, "");
    cheat_boot_hash(hex);
    check_string("cheat empty code digest", hex, on);
    p_cheat_set(0u, true, NULL);
    cheat_boot_hash(hex);
    check_string("cheat null code digest", hex, on);

    /* An index of 64 or more is ignored with a fixed word and no picture change. */
    cheat_reload(&game);
    {
        unsigned before = log_lines;
        p_cheat_set(64u, true, CHEAT_ALT);
        CHECK_EQ_U64(log_lines, before + 1u);
        CHECK(strstr(last_log, "cheat index") != NULL);
    }
    cheat_boot_hash(hex);
    check_string("cheat index bound digest", hex, baseline);

    /* A decodable code the core refuses on this image is dropped with one fixed
       word, the picture stays at the baseline, and the walk continues: a later
       code at a higher index still applies. */
    cheat_reload(&game);
    {
        unsigned before = log_lines;
        p_cheat_set(0u, true, CHEAT_RANGE);
        CHECK_EQ_U64(log_lines, before + 1u);
        CHECK(strstr(last_log, "cheat range") != NULL);
    }
    cheat_boot_hash(hex);
    check_string("cheat refused range digest", hex, baseline);
    p_cheat_set(1u, true, CHEAT_ALT);
    cheat_boot_hash(hex);
    check_string("cheat refused range continues digest", hex, alt);

    /* Malformed and hostile input: a closed token in the log, the input never
       echoed, and the picture unchanged. The over-long value has no terminator
       inside the decoder's bound. The three eight-digit forms are named by the
       decoder itself: an illegal hex digit as bad_digit, a non-zero prefix as
       bad_prefix and an address outside work RAM as address, so the refusal
       vocabulary did not grow for a host. The prefixed forms reuse the same
       tokens: a short prefixed form is bad_length, an illegal digit bad_digit,
       and a prefixed address outside work RAM address. */
    {
        char overlong[101];
        memset(overlong, 'A', sizeof overlong - 1u);
        overlong[sizeof overlong - 1u] = '\0';
        const char *const bad_values[] = {
            "008-A6E-E6Z", /* an illegal hex digit */
            "008 A6E E6@", /* an illegal character among cosmetic spaces */
            "00C20X2A",    /* an illegal hex digit in an eight-digit PAR form */
            overlong,      /* 100 characters, all hex, no terminator in 16 */
            "01C82606",    /* a malformed PAR shape: prefix 01, not 00 */
            "008-1DC-91",  /* a malformed PAR shape: address $81DC outside work RAM */
            "xt:004200C",  /* a prefixed form with seven digits, not eight */
            "xt:004200CZ", /* an illegal hex digit in a prefixed form */
            "xt:004200A3", /* a prefixed address $A300 outside work RAM */
        };
        const char *const bad_tokens[] = {"bad_digit",  "bad_digit",  "bad_digit",
                                          "bad_length", "bad_prefix", "address",
                                          "bad_length", "bad_digit",  "address"};
        for (size_t b = 0u; b < sizeof bad_values / sizeof bad_values[0]; b++) {
            unsigned before;
            cheat_reload(&game);
            before = log_lines;
            p_cheat_set(0u, true, bad_values[b]);
            CHECK_EQ_U64(log_lines, before + 1u);
            CHECK(strstr(last_log, bad_tokens[b]) != NULL);
            CHECK(strstr(last_log, bad_values[b]) == NULL);
            cheat_boot_hash(hex);
            check_string("cheat refused digest", hex, baseline);
        }
    }

    /* Load clear: with a code in force, reloading starts from the baseline, and
       a fresh code at a higher index gives X, so a stale lower mirror slot left
       behind would show the on picture instead. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat before load clear digest", hex, on);
    cheat_reload(&game);
    cheat_boot_hash(hex);
    check_string("cheat load clear digest", hex, baseline);
    p_cheat_set(1u, true, CHEAT_ALT);
    cheat_boot_hash(hex);
    check_string("cheat load clear mirror digest", hex, alt);

    /* A state load leaves the table in force: the picture stays on, and a reset
       after the load (which preserves the table) still boots on. */
    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat before state digest", hex, on);
    state_size = p_serialize_size();
    CHECK(state_size != 0u);
    state_buf = (unsigned char *)malloc(state_size);
    CHECK(state_buf != NULL);
    if (state_buf != NULL) {
        CHECK_EQ_U64(p_serialize(state_buf, state_size), 1u);
        for (unsigned i = 0; i < 30u; i++) {
            (void)run_one();
        }
        CHECK_EQ_U64(p_unserialize(state_buf, state_size), 1u);
        for (unsigned i = 0; i < FRAMES; i++) {
            (void)run_one();
        }
        hash_frame(hex);
        check_string("cheat state load digest", hex, on);
        p_reset();
        for (unsigned i = 0; i < FRAMES; i++) {
            (void)run_one();
        }
        hash_frame(hex);
        check_string("cheat state load survives digest", hex, on);
        free(state_buf);
    }

    /* Pro Action Replay over the work-RAM fixture: an eight-digit code reaches
       the instance table and changes the delivered frame, disabling it returns
       the baseline picture, and a state saved before the code existed restores
       the pre-write byte, which the immediate post-load re-apply turns into the
       code's byte with no frame run. That byte is the primary proof: S0 held the
       fixture's own $01 and only the re-apply can make it $2A without a frame.
       The reset-and-run hash after the load is the secondary proof, because
       p_reset preserves the table and the restarted fixture repaints the code-on
       colour, so the hash cannot be the restored static picture alone. $C200 is
       the fixture's observable byte (it writes its own $01 there before the
       first frame); the exported window starts at $C000, so index 0x200 is that
       byte. */
    cheat_reload(&ram_game);
    for (unsigned i = 0; i < FRAMES; i++) {
        (void)run_one();
    }
    hash_frame(hex);
    check_string("cheat ram baseline digest", hex, ram_baseline);
    state_size = p_serialize_size();
    CHECK(state_size != 0u);
    state_buf = (unsigned char *)malloc(state_size);
    CHECK(state_buf != NULL);
    if (state_buf != NULL) {
        CHECK_EQ_U64(p_serialize(state_buf, state_size), 1u);
        p_cheat_set(0u, true, CHEAT_RAM_ON);
        cheat_boot_hash(hex);
        check_string("cheat ram on digest", hex, ram_on);
        if (strcmp(ram_on, ram_baseline) == 0) {
            fprintf(stderr, "cheat ram: the code does not change the picture\n");
            check_failures++;
        }
        p_cheat_set(0u, false, CHEAT_RAM_ON);
        cheat_boot_hash(hex);
        check_string("cheat ram disabled digest", hex, ram_baseline);
        p_cheat_set(0u, true, CHEAT_RAM_ON);
        cheat_boot_hash(hex);
        check_string("cheat ram re-enabled digest", hex, ram_on);
        CHECK_EQ_U64(p_unserialize(state_buf, state_size), 1u);
        {
            const uint8_t *ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
            CHECK(ram != NULL);
            if (ram != NULL) {
                CHECK_EQ_HEX(ram[0x200], 0x2Au);
            }
        }
        cheat_boot_hash(hex);
        check_string("cheat ram state load survives digest", hex, ram_on);
        free(state_buf);
    }

    /* The mirror-kind proof and the ambiguity control: two spellings that decode
       to the same patch by different rules. The di fixture never accepts an
       interrupt, so the X-Terminator spelling writes nothing and its exported
       $C200 byte stays the guest's own $01; the bare eight-digit spelling stays
       Pro Action Replay and writes $2A at the frame origin. Only the kind the
       decode carried through the mirror can tell the two apart. */
    cheat_reload(&ram_game);
    {
        const uint8_t *ram;
        cheat_boot_hash(hex);
        ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            CHECK_EQ_HEX(ram[0x200], 0x01u);
        }
        p_cheat_set(0u, true, CHEAT_XT_RAM);
        cheat_boot_hash(hex);
        ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            CHECK_EQ_HEX(ram[0x200], 0x01u);
        }
        p_cheat_set(0u, true, CHEAT_RAM_ON);
        cheat_boot_hash(hex);
        ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            CHECK_EQ_HEX(ram[0x200], 0x2Au);
        }
    }

    /* The prefixed form through the adapter on the ei fixture: with no code the
       handler reads the $01 sentinel, the code's $42 lands before the handler's
       first instruction at the accepted $0038 interrupt, and disabling it
       returns the sentinel on the next boot. The exported RAM byte is the
       proof; the frame is a by-product and is hashed, not pinned. */
    cheat_reload(&xt_game);
    {
        const uint8_t *ram;
        cheat_boot_hash(hex);
        ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            CHECK_EQ_HEX(ram[0x300], 0x01u);
        }
        p_cheat_set(0u, true, CHEAT_XT_ON);
        cheat_boot_hash(hex);
        ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            CHECK_EQ_HEX(ram[0x300], 0x42u);
        }
        p_cheat_set(0u, false, CHEAT_XT_ON);
        cheat_boot_hash(hex);
        ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            CHECK_EQ_HEX(ram[0x300], 0x01u);
        }
    }

    /* The SG-1000 profile's add refusal: the 1 KiB 0x76 HALT image with a .sg
       name selects the profile, its exported work-RAM size proves it, and an
       add is refused with the fixed word, never the typed code. */
    {
        static uint8_t sg_halt[1024];
        unsigned before;
        memset(sg_halt, 0x76, sizeof sg_halt);
        game.path = "game.sg";
        game.data = sg_halt;
        game.size = sizeof sg_halt;
        CHECK(p_load_game(&game));
        CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 1024u);
        before = log_lines;
        p_cheat_set(0u, true, CHEAT_ON);
        CHECK_EQ_U64(log_lines, before + 1u);
        CHECK(strstr(last_log, "cheat range") != NULL);
        CHECK(strstr(last_log, CHEAT_ON) == NULL);
        /* A well-formed Pro Action Replay add is refused on the same profile with
           the same shipped fixed word, never the typed code. */
        before = log_lines;
        p_cheat_set(0u, true, CHEAT_RAM_ON);
        CHECK_EQ_U64(log_lines, before + 1u);
        CHECK(strstr(last_log, "cheat range") != NULL);
        CHECK(strstr(last_log, CHEAT_RAM_ON) == NULL);
        /* The third kind reaches the same fixed word: a well-formed X-Terminator
           add is refused on this profile with `cheat range`, never the typed
           code, so no new refusal word reaches the player. */
        before = log_lines;
        p_cheat_set(0u, true, CHEAT_XT_RAM);
        CHECK_EQ_U64(log_lines, before + 1u);
        CHECK(strstr(last_log, "cheat range") != NULL);
        CHECK(strstr(last_log, CHEAT_XT_RAM) == NULL);
    }

    CHECK_EQ_U64(video_bad, 0u);
    p_unload_game();
    p_deinit();
    return check_failures != 0 ? 1 : 0;
}

/* A load the adapter refuses drops the active code with one fixed word, never
   the typed code; the next successful load boots at the pinned baseline
   without re-sending, and re-sending restores the patched picture. */
static int cheat_failed_load_test(const char *path, const char *baseline, const char *on)
{
    static uint8_t image[32768];
    struct retro_game_info game = {0};
    FILE *f = fopen(path, "rb");
    char hex[65];
    if (f == NULL) {
        return 1;
    }
    size_t n = fread(image, 1u, sizeof image, f);
    CHECK_EQ_U64(n, sizeof image);
    CHECK_EQ_U64(fclose(f), 0u);
    game.data = image;
    game.size = n;
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();

    cheat_reload(&game);
    p_cheat_set(0u, true, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat failed load on digest", hex, on);

    {
        unsigned before = log_lines;
        CHECK_EQ_U64(cheat_refuse_load(&game), 0u);
        /* The refusal line and then the cheat-clear word: two lines, not one. */
        CHECK_EQ_U64(log_lines, before + 2u);
        CHECK(log_refusal != 0);
        CHECK(strstr(last_log, "cheat clear") != NULL);
        CHECK(strstr(last_log, CHEAT_ON) == NULL);
        log_refusal = 0;
    }

    /* The refused load ran lr_unload, so a later successful load starts with
       no code in force. */
    cheat_reload(&game);
    cheat_boot_hash(hex);
    check_string("cheat failed load baseline digest", hex, baseline);

    p_cheat_set(0u, true, CHEAT_ON);
    cheat_boot_hash(hex);
    check_string("cheat failed load restore digest", hex, on);

    CHECK_EQ_U64(video_bad, 0u);
    p_unload_game();
    p_deinit();
    return check_failures != 0 ? 1 : 0;
}

/* The core plays the image with MACHINE set when one is given (sms1, sms2 or gg, the Game Gear
   in Master System video mode) and with no option set otherwise: the frame after the given number
   of runs hashes to digest, the runner's digest of the same run. With PAD set to a held pad byte
   (base 0; `-` means no pad), the frontend holds bit 4 as B and bit 5 as A on port 0 and, after
   the digest check, a save, run, load and run must restore the same digest. With BOARD set, the
   load must log that board and its RAM, so one image is one board in both hosts; with SYS RAM
   set, the load must also log the Megacart line and export a 32 KiB SYSTEM_RAM with a non-NULL
   pointer and an empty SAVE_RAM with NULL, the persistence NONE fact. */
static int frame_test(const char *path, const char *frames, const char *digest, const char *machine,
                      const char *pad, const char *board, const char *ram, int check_sysram)
{
    static uint8_t image[4194816];
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return 1;
    }
    size_t n = fread(image, 1u, sizeof image, f);
    CHECK(n != 0u && feof(f));
    CHECK_EQ_U64(fclose(f), 0u);
    option_machine = machine;
    /* Text and multicolour draw only in Master System video mode, so the Game Gear profile asks
       for sms rather than its native screen. */
    option_mode = machine != NULL ? "sms" : NULL;
    int pad_held = pad != NULL && strcmp(pad, "-") != 0;
    frame_pad = pad_held ? (unsigned)strtoul(pad, NULL, 0) : 0u;
    frame_pad_set = pad_held ? 1 : 0;
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    struct retro_game_info game = {0};
    game.data = image;
    game.size = n;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    if (loaded) {
        char hex[65];
        unsigned count = parse(frames);
        if (board != NULL) {
            /* The parity assertion: the host loaded the same board the runner probed, with the
               same cartridge RAM, so one image is one board and one hash in both hosts. */
            CHECK(strcmp(log_board, board) == 0);
            CHECK_EQ_U64(log_board_ram, parse(ram));
        }
        if (check_sysram) {
            /* The board line and the two memory descriptors: the Megacart reports
               32 KiB of system RAM and no battery-backed save. */
            CHECK(log_megacart != 0);
            CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) != NULL);
            CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 32768u);
            CHECK(p_get_memory_data(RETRO_MEMORY_SAVE_RAM) == NULL);
            CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SAVE_RAM), 0u);
        }
        for (unsigned i = count; i != 0u; i--) {
            (void)run_one();
        }
        hash_frame(hex);
        check_string("frame digest", hex, digest);
        CHECK_EQ_U64(video_bad, 0u);
        if (frame_pad_set) {
            size_t state_size = p_serialize_size();
            CHECK(state_size != 0u);
            unsigned char *state_buf = (unsigned char *)malloc(state_size);
            CHECK(state_buf != NULL);
            if (state_buf != NULL) {
                CHECK_EQ_U64(p_serialize(state_buf, state_size), 1u);
                for (unsigned i = 0; i < count; i++) {
                    (void)run_one();
                }
                CHECK_EQ_U64(p_unserialize(state_buf, state_size), 1u);
                for (unsigned i = 0; i < count; i++) {
                    (void)run_one();
                }
                hash_frame(hex);
                check_string("menu state digest", hex, digest);
                free(state_buf);
            }
        }
        p_unload_game();
    }
    p_deinit();
    option_machine = NULL;
    option_mode = NULL;
    frame_pad = 0u;
    frame_pad_set = 0;
    log_megacart = 0;
    log_board[0] = '\0';
    log_board_ram = 0u;
    return loaded && check_failures == 0 ? 0 : 1;
}

/* The core with the sg1000 option set plays the SG-1000 board fixture: the
   frame after the given number of runs hashes to digest, the same crop the
   runner's sg1000 run pins. */
static int sgboard_test(const char *path, const char *frames, const char *digest)
{
    static uint8_t image[262144];
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return 1;
    }
    size_t n = fread(image, 1u, sizeof image, f);
    CHECK(n != 0u && feof(f));
    CHECK_EQ_U64(fclose(f), 0u);
    option_machine = "sg1000";
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    struct retro_game_info game = {0};
    game.data = image;
    game.size = n;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    if (loaded) {
        char hex[65];
        for (unsigned i = parse(frames); i != 0u; i--) {
            (void)run_one();
        }
        hash_frame(hex);
        check_string("frame digest", hex, digest);
        CHECK_EQ_U64(video_bad, 0u);
        p_unload_game();
    }
    p_deinit();
    option_machine = NULL;
    return loaded && check_failures == 0 ? 0 : 1;
}

/* The adapter's SC-3000 selection: the machine option selects the console, a 2 KiB HALT image
   loads with 2 KiB of work RAM, and a BIOS present in the system folder is never attached (the
   adapter asks no folder at all), so the load stays on the fast boot. */
static int sc3000_test(const char *dir)
{
    static uint8_t image[2048];
    memset(image, 0x76, sizeof image);
    option_machine = "sc3000";
    option_boot = "bios";
    system_dir = dir;
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    struct retro_game_info game = {0};
    game.path = "game.sms";
    game.data = image;
    game.size = sizeof image;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    if (loaded) {
        CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 2048u);
        CHECK_EQ_U64(system_dir_calls, 0u);
        CHECK(log_lines != 0u);
        CHECK(strstr(last_log, "SC-3000 has no BIOS support") != NULL);
        p_unload_game();
    }
    p_deinit();
    option_machine = NULL;
    option_boot = "fast";
    system_dir = NULL;
    return loaded && check_failures == 0 ? 0 : 1;
}

/* The adapter's 2 MiB load: an exact 2 MiB body is the MkII Multicart on the SC-3000, so the load
   succeeds and the old "not modelled" refusal line never appears. */
static int sc3000_length_test(void)
{
    static uint8_t image[2097152];
    memset(image, 0, sizeof image);
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    struct retro_game_info game = {0};
    game.path = "game.sc";
    game.data = image;
    game.size = sizeof image;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    CHECK(strstr(last_log, "2 MiB Multicart is not modelled") == NULL);
    /* The success report names the board and its RAM. A core that stops logging it, or logs only
       the Megacart for every Survivors board, fails here. */
    CHECK(log_multicart != 0);
    /* The control: the board line still names only the Megacart, so a core that logs the
       Megacart for every Survivors board fails here. */
    CHECK(log_megacart == 0);
    CHECK(strstr(last_log, "board megacart") == NULL);
    /* The absence control: a successful load never names a refusal, so a test that asserts the
       refusal token unconditionally cannot pass. */
    CHECK(log_refusal == 0);
    CHECK(strstr(last_log, "unsupported:") == NULL);
    p_deinit();
    log_multicart = 0;
    log_refusal = 0;
    return check_failures == 0 ? 0 : 1;
}

/* A refused load names its refusal in the runner's own words: the profile refusal for a 2 MiB
   Survivors board on a non-SC machine (the load-failure return), the size refusal for an
   oversized body (the probe-failure return), the generic board refusal for the 8 KiB Game Gear
   cheat device, and the doubtful-scan sentence for an image the scan cannot settle. expected is
   the profile sentence; board_expected is the doubtful-scan sentence. Deleting the adapter's
   logging call leaves log_refusal zero and this case red. */
static int refusal_test(const char *expected, const char *board_expected)
{
    static uint8_t survivors[2097152];
    static uint8_t oversized[4194305];
    static uint8_t gg_device[8192];
    static uint8_t doubtful[65536];
    struct retro_game_info game = {0};
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    memset(survivors, 0, sizeof survivors);
    memset(oversized, 0, sizeof oversized);
    memset(gg_device, 0, sizeof gg_device);
    memset(doubtful, 0, sizeof doubtful);

    /* The load-failure return: a 2 MiB Multicart body on a Game Gear is a profile refusal. */
    option_machine = "gg";
    game.path = "game.bin";
    game.data = survivors;
    game.size = sizeof survivors;
    CHECK_EQ_U64(p_load_game(&game), 0u);
    CHECK(log_refusal != 0);
    CHECK(strstr(last_log, "unsupported:") != NULL);
    CHECK(strstr(last_log, expected) != NULL);
    option_machine = NULL;
    log_refusal = 0;
    last_log[0] = '\0';

    /* The probe-failure return: a body one byte over 4 MiB is refused by size. */
    game.path = NULL;
    game.data = oversized;
    game.size = sizeof oversized;
    CHECK_EQ_U64(p_load_game(&game), 0u);
    CHECK(log_refusal != 0);
    CHECK(strstr(last_log, "unsupported:") != NULL);
    CHECK(strstr(last_log, "an image of") != NULL);
    log_refusal = 0;
    last_log[0] = '\0';

    /* The generic board refusal: an 8 KiB image on a Game Gear is the X-Terminator cheat device.
       The probe has no machine option, so the refused load re-probes to an ordinary small image
       and names the board only in the generic form. */
    option_machine = "gg";
    game.path = "game.gg";
    game.data = gg_device;
    game.size = sizeof gg_device;
    CHECK_EQ_U64(p_load_game(&game), 0u);
    CHECK(log_refusal != 0);
    CHECK(strstr(last_log, "unsupported:") != NULL);
    CHECK(strstr(last_log, "the cartridge's board") != NULL);
    option_machine = NULL;
    log_refusal = 0;
    last_log[0] = '\0';

    /* The doubtful-scan sentence: one Korean store site (LD ($A000),A) in a 64 KiB body is not
       enough to name the board, so the adapter prints the runner's scan sentence rather than the
       generic form. */
    doubtful[0] = 0x32u;
    doubtful[1] = 0x00u;
    doubtful[2] = 0xA0u;
    game.path = "game.bin";
    game.data = doubtful;
    game.size = sizeof doubtful;
    CHECK_EQ_U64(p_load_game(&game), 0u);
    CHECK(log_refusal != 0);
    CHECK(strstr(last_log, "unsupported:") != NULL);
    CHECK(strstr(last_log, board_expected) != NULL);
    log_refusal = 0;
    last_log[0] = '\0';
    p_deinit();
    return check_failures == 0 ? 0 : 1;
}

/* The keyboard poll reaches the PPI while no joypad is attached: an SC-3000 image selects row 0
   and reads port A into work RAM. With the keyboard device reporting row 0 col 0 down the byte is
   $FE; with nothing pressed it is $FF, so the poll is independent of the port devices. */
static int keyboard_test(void)
{
    /* di; ld sp,$DFF0; ld a,$92; out ($DF),a; xor a; out ($DE),a; in a,($DC); ld ($C000),a; halt */
    static const uint8_t code[] = {0xF3, 0x31, 0xF0, 0xDF, 0x3E, 0x92, 0xD3, 0xDF, 0xAF,
                                   0xD3, 0xDE, 0xDB, 0xDC, 0x32, 0x00, 0xC0, 0x76};
    static uint8_t image[2048];
    memset(image, 0x76, sizeof image);
    memcpy(image, code, sizeof code);
    option_machine = "sc3000";
    option_boot = "fast";
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    struct retro_game_info game = {0};
    game.path = "game.sms";
    game.data = image;
    game.size = sizeof image;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    if (loaded) {
        const uint8_t *ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        keyboard_mode = 1;
        (void)run_one();
        (void)run_one();
        if (ram != NULL) {
            CHECK_EQ_HEX(ram[0], 0xFEu);
        }
        keyboard_mode = 0;
        p_unload_game();
        loaded = p_load_game(&game);
        CHECK(loaded);
        if (loaded) {
            ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
            CHECK(ram != NULL);
            (void)run_one();
            (void)run_one();
            if (ram != NULL) {
                CHECK_EQ_HEX(ram[0], 0xFFu);
            }
            p_unload_game();
        }
    }
    p_deinit();
    option_machine = NULL;
    return loaded && check_failures == 0 ? 0 : 1;
}

/* The fixture leg: the same assembled sc3000_keyboard.sg the runner's mailbox test judges is loaded
   through the frontend, its 68-frame script supplied through the keyboard device (the 62 cells one
   key per frame, then the ghosting pattern and its control), the pads on frame 1 and Select on the
   RESET frames. Every record of the resulting mailbox must equal the oracle-validated CSV row, so
   the fixture's protocol is reachable through the libretro host as well as the runner. */
static void kb_set_frame(unsigned f)
{
    kb_key_count = 0;
    kb_p1 = 0u;
    kb_p2 = 0u;
    kb_reset = 0u;
    if (f == 1u) {
        kb_p1 = 0x21u;
        kb_p2 = 0x0Cu;
    }
    if ((f >= 11u && f <= 16u) || (f >= 35u && f <= 40u)) {
        kb_reset = 1u;
    }
    if (f <= 62u) {
        kb_keys[kb_key_count++] = lr_keyboard[f - 1u].retrok;
    } else if (f == 63u) {
        kb_keys[kb_key_count++] = lr_keyboard[0].retrok;
        kb_keys[kb_key_count++] = lr_keyboard[9].retrok;
        kb_keys[kb_key_count++] = lr_keyboard[1].retrok;
    } else if (f == 64u) {
        kb_keys[kb_key_count++] = lr_keyboard[9].retrok;
    }
}

/* Reads the sc3000 rows of the CSV into value[id]; returns 1 when the file opens. */
static int kb_csv(const char *path, unsigned *value, int *present)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return 0;
    }
    char line[1024];
    if (fgets(line, sizeof line, f) == NULL) {
        fclose(f);
        return 0;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        if (strncmp(line, "sc3000_keyboard,", 16u) != 0) {
            continue;
        }
        char *p = line + 16;
        char *c1 = strchr(p, ',');
        if (c1 == NULL) {
            continue;
        }
        *c1 = '\0';
        unsigned id = (unsigned)strtoul(p, NULL, 16);
        char *prof = c1 + 1;
        if (strncmp(prof, "sc3000,", 7u) != 0) {
            continue;
        }
        char *exp = prof + 7;
        char *c2 = strchr(exp, ',');
        if (c2 != NULL) {
            *c2 = '\0';
        }
        if (id <= 0x2Cu) {
            value[id] = (unsigned)strtoul(exp, NULL, 16);
            present[id] = 1;
        }
    }
    fclose(f);
    return 1;
}

static int keyboard_fixture(const char *image_path, const char *csv_path)
{
    static uint8_t image[32768];
    FILE *file = fopen(image_path, "rb");
    if (file == NULL) {
        fprintf(stderr, "keyboard: cannot open %s\n", image_path);
        return 1;
    }
    if (fread(image, 1u, sizeof image, file) != sizeof image) {
        fprintf(stderr, "keyboard: %s is not 32 KiB\n", image_path);
        fclose(file);
        return 1;
    }
    fclose(file);
    unsigned value[0x2D] = {0};
    int present[0x2D] = {0};
    if (!kb_csv(csv_path, value, present)) {
        fprintf(stderr, "keyboard: cannot read %s\n", csv_path);
        return 1;
    }
    option_machine = "sc3000";
    option_boot = "fast";
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    p_set_controller_port_device(0u, RETRO_DEVICE_JOYPAD);
    p_set_controller_port_device(1u, RETRO_DEVICE_JOYPAD);
    struct retro_game_info game = {0};
    game.path = "game.sg";
    game.data = image;
    game.size = sizeof image;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    if (loaded) {
        kb_fixture_mode = 1;
        for (unsigned f = 1u; f <= 68u; f++) {
            kb_set_frame(f);
            (void)run_one();
        }
        kb_fixture_mode = 0;
        const uint8_t *ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            const uint8_t *mb = ram + 0x100u;
            CHECK(memcmp(mb, "CMDG", 4u) == 0);
            CHECK_EQ_HEX(mb[5], 0x00u);
            CHECK_EQ_HEX(mb[7], 26u);
            unsigned count = mb[6];
            CHECK_EQ_U64(count, 44u);
            for (unsigned r = 0u; r < count && r < 60u; r++) {
                const uint8_t *rec = mb + 0x10u + 4u * r;
                unsigned id = rec[0];
                unsigned val = rec[2] | (unsigned)rec[3] << 8;
                if (id > 0x2Cu || !present[id]) {
                    fprintf(stderr, "keyboard: record %02X has no csv row\n", id);
                    check_failures++;
                    continue;
                }
                if (val != value[id]) {
                    fprintf(stderr, "keyboard: record %02X=%04X expected %04X\n", id, val,
                            value[id]);
                    check_failures++;
                }
            }
        }
        p_unload_game();
    }
    p_deinit();
    option_machine = NULL;
    return loaded && check_failures == 0 ? 0 : 1;
}

/* Reads the terebi rows of the CSV (rom terebi, profile sg1000) into value[id]; 1 when the file
   opens. */
static int terebi_csv(const char *path, unsigned *value, int *present)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return 0;
    }
    char line[1024];
    if (fgets(line, sizeof line, f) == NULL) {
        fclose(f);
        return 0;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        if (strncmp(line, "terebi,", 7u) != 0) {
            continue;
        }
        char *p = line + 7;
        char *c1 = strchr(p, ',');
        if (c1 == NULL) {
            continue;
        }
        *c1 = '\0';
        unsigned id = (unsigned)strtoul(p, NULL, 16);
        char *prof = c1 + 1;
        if (strncmp(prof, "sg1000,", 7u) != 0) {
            continue;
        }
        char *exp = prof + 7;
        char *c2 = strchr(exp, ',');
        if (c2 != NULL) {
            *c2 = '\0';
        }
        if (id <= 0x2Cu) {
            value[id] = (unsigned)strtoul(exp, NULL, 16);
            present[id] = 1;
        }
    }
    fclose(f);
    return 1;
}

/* The Terebi fixture's per-frame input: the pen down on the touching read (frame 2) and the samples
   (frames 4, 6 and 7), the pen up on the up and held reads (frames 3 and 5), and the aim the
   samples clamp. The program's first wait lands on frame 2, so frame 1 is set-up; the frames after
   7 are idle while the mailbox finishes. */
static void terebi_set_frame(unsigned f)
{
    terebi_pen = 0u;
    terebi_aim_x = 0u;
    terebi_aim_y = 0u;
    if (f == 2u || f == 4u) {
        terebi_pen = 1u;
        terebi_aim_x = 100u;
        terebi_aim_y = 50u;
    } else if (f == 6u) {
        terebi_pen = 1u;
        terebi_aim_x = 1u;
        terebi_aim_y = 50u;
    } else if (f == 7u) {
        terebi_pen = 1u;
        terebi_aim_x = 256u;
        terebi_aim_y = 50u;
    }
}

/* The Terebi Oekaki fixture leg: the same assembled terebi.bin the runner's mailbox test judges is
   loaded on the SG-1000 with the core's port option set to the phaser and the frontend's port 0 a
   lightgun, its 10-frame script supplied through the lightgun's screen aim and trigger. Every
   record of the resulting mailbox must equal the CSV row the runner leg uses, so the tablet's pen
   and both axes are reachable through the libretro host as well as the runner. */
static int terebi_test(const char *image_path, const char *csv_path)
{
    static uint8_t image[8192];
    FILE *file = fopen(image_path, "rb");
    if (file == NULL) {
        fprintf(stderr, "terebi: cannot open %s\n", image_path);
        return 1;
    }
    if (fread(image, 1u, sizeof image, file) != sizeof image) {
        fprintf(stderr, "terebi: %s is not 8 KiB\n", image_path);
        fclose(file);
        return 1;
    }
    fclose(file);
    unsigned value[0x2D] = {0};
    int present[0x2D] = {0};
    if (!terebi_csv(csv_path, value, present)) {
        fprintf(stderr, "terebi: cannot read %s\n", csv_path);
        return 1;
    }
    option_machine = "sg1000";
    option_port1 = "lphaser";
    option_boot = "fast";
    want_w = 256u;
    want_h = 192u;
    p_set_environment(env);
    p_init();
    set_callbacks();
    p_set_controller_port_device(0u, RETRO_DEVICE_LIGHTGUN);
    p_set_controller_port_device(1u, RETRO_DEVICE_NONE);
    struct retro_game_info game = {0};
    game.path = "game.sg";
    game.data = image;
    game.size = sizeof image;
    bool loaded = p_load_game(&game);
    CHECK(loaded);
    if (loaded) {
        terebi_mode = 1;
        for (unsigned f = 1u; f <= 10u; f++) {
            terebi_set_frame(f);
            (void)run_one();
        }
        terebi_mode = 0;
        const uint8_t *ram = (const uint8_t *)p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        CHECK(ram != NULL);
        if (ram != NULL) {
            const uint8_t *mb = ram + 0x100u;
            CHECK(memcmp(mb, "CMDG", 4u) == 0);
            CHECK_EQ_HEX(mb[5], 0x00u);
            CHECK_EQ_HEX(mb[7], 6u);
            unsigned count = mb[6];
            CHECK_EQ_U64(count, 8u);
            for (unsigned r = 0u; r < count && r < 60u; r++) {
                const uint8_t *rec = mb + 0x10u + 4u * r;
                unsigned id = rec[0];
                unsigned val = rec[2] | (unsigned)rec[3] << 8;
                if (id > 0x2Cu || !present[id]) {
                    fprintf(stderr, "terebi: record %02X has no csv row\n", id);
                    check_failures++;
                    continue;
                }
                if (val != value[id]) {
                    fprintf(stderr, "terebi: record %02X=%04X expected %04X\n", id, val, value[id]);
                    check_failures++;
                }
            }
        }
        p_unload_game();
    }
    p_deinit();
    option_machine = NULL;
    option_port1 = NULL;
    return loaded && check_failures == 0 ? 0 : 1;
}

/* The machine option resolves to a console whose work RAM is the profile's: auto/sms2/sms1/gg are
   8 KiB, sg1000 is 1 KiB and sc3000 is 2 KiB. The value list is asserted once, at registration. */
static int options_test(void)
{
    static const struct {
        const char *name;
        size_t ram;
    } machines[] = {{"auto", 8192u}, {"sms2", 8192u},   {"sms1", 8192u},
                    {"gg", 8192u},   {"sg1000", 1024u}, {"sc3000", 2048u}};
    static uint8_t image[2048];
    memset(image, 0x76, sizeof image);
    option_boot = "fast";
    want_w = 256u;
    want_h = 192u;
    options_mode = 1;
    p_set_environment(env);
    p_init();
    set_callbacks();
    int ok = 1;
    for (size_t i = 0u; i < sizeof machines / sizeof machines[0]; i++) {
        option_machine = machines[i].name;
        struct retro_game_info game = {0};
        game.path = "game.sms";
        game.data = image;
        game.size = sizeof image;
        bool loaded = p_load_game(&game);
        CHECK(loaded);
        if (loaded) {
            CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), machines[i].ram);
            p_unload_game();
        } else {
            ok = 0;
        }
    }
    p_deinit();
    option_machine = NULL;
    options_mode = 0;
    return ok && check_failures == 0 ? 0 : 1;
}

/* ---- the oracle mode: a foreign core, its own options, its own pixels ---- */

/* A released third-party core answers its own option keys and delivers its own
   geometry, so it cannot use the cogmaster env or video above: those assert
   cogmaster's option contract and crop. This mode installs a second pair of
   callbacks that assert nothing, converts whatever field the core delivers to
   the RGB444 triples mame_compare reads, and hashes the packed little-endian
   dot stream the runner's --hash hashes, so the two digests are comparable.
   The option values are the ones the core itself defines: Genesis Plus GX
   spells its hardware mode master system and game gear with spaces, and
   sg-1000 with a hyphen, and cogmaster's own core spells the same choices
   sms2, sms1, gg and sg1000. */
static const char *oracle_hw;           /* the GPGX hardware mode */
static const char *oracle_core_machine; /* cogmaster_machine */
static const char *oracle_region;       /* both cores' region key */
static char oracle_dir[1024];
static enum retro_pixel_format oracle_format = RETRO_PIXEL_FORMAT_0RGB1555;
static unsigned char oracle_frame[MAX_W * MAX_H * 3u];
static unsigned oracle_w, oracle_h;

/* The GPGX hardware-mode value for a machine token, or NULL when the token is
   none of the four. */
static const char *oracle_hw_value(const char *machine)
{
    if (strcmp(machine, "sms") == 0 || strcmp(machine, "sms1") == 0)
        return "master system";
    if (strcmp(machine, "gg") == 0)
        return "game gear";
    if (strcmp(machine, "sg") == 0)
        return "sg-1000";
    return NULL;
}

/* cogmaster's own core spells the same machine choices differently. */
static const char *oracle_core_machine_value(const char *machine)
{
    if (strcmp(machine, "sms") == 0)
        return "sms2";
    if (strcmp(machine, "sms1") == 0)
        return "sms1";
    if (strcmp(machine, "gg") == 0)
        return "gg";
    if (strcmp(machine, "sg") == 0)
        return "sg1000";
    return NULL;
}

/* The region token to both cores' value; the two spellings agree. */
static const char *oracle_region_value(const char *region)
{
    if (strcmp(region, "export") == 0)
        return "ntsc-u";
    if (strcmp(region, "japan") == 0)
        return "ntsc-j";
    if (strcmp(region, "pal") == 0)
        return "pal";
    return NULL;
}

/* The image's directory, as GET_SYSTEM_DIRECTORY answers it. */
static void oracle_set_dir(const char *path)
{
    size_t n = strlen(path), cut = 0u, i;
    for (i = 0; i < n; i++) {
        if (path[i] == '/' || path[i] == '\\') {
            cut = i;
        }
    }
    if (cut == 0u) {
        oracle_dir[0] = n != 0u && (path[0] == '/' || path[0] == '\\') ? path[0] : '.';
        oracle_dir[1] = '\0';
        return;
    }
    if (cut >= sizeof oracle_dir) {
        cut = sizeof oracle_dir - 1u;
    }
    memcpy(oracle_dir, path, cut);
    oracle_dir[cut] = '\0';
}

/* Writes nothing: the mode reports only its digest and its own errors. */
static void RETRO_CALLCONV oracle_log(enum retro_log_level level, const char *fmt, ...)
{
    (void)level;
    (void)fmt;
}

static bool RETRO_CALLCONV oracle_env(unsigned cmd, void *data)
{
    if (cmd == RETRO_ENVIRONMENT_GET_LOG_INTERFACE) {
        ((struct retro_log_callback *)data)->log = oracle_log;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_VARIABLE) {
        struct retro_variable *v = data;
        v->value = NULL;
        if (strcmp(v->key, "genesis_plus_gx_system_hw") == 0)
            v->value = oracle_hw;
        else if (strcmp(v->key, "genesis_plus_gx_region_detect") == 0)
            v->value = oracle_region;
        else if (strcmp(v->key, "genesis_plus_gx_overscan") == 0)
            v->value = "disabled";
        else if (strcmp(v->key, "cogmaster_machine") == 0)
            v->value = oracle_core_machine;
        else if (strcmp(v->key, "cogmaster_region") == 0)
            v->value = oracle_region;
        return v->value != NULL;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY) {
        *(const char **)data = oracle_dir;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION) {
        *(unsigned *)data = 2u;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE) {
        *(bool *)data = false;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT) {
        oracle_format = *(const enum retro_pixel_format *)data;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME ||
        cmd == RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2 ||
        cmd == RETRO_ENVIRONMENT_SET_CONTROLLER_INFO ||
        cmd == RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS) {
        return true;
    }
    return false;
}

/* Converts every dot of the last delivered frame to an RGB444 triple, each
   channel the four-bit value times 0x11, which is what mame_compare reads in
   rgb444 mode. A field over the buffer is an error, never a CHECK: a foreign
   core's geometry is untrusted. */
static void RETRO_CALLCONV oracle_video(const void *data, unsigned width, unsigned height,
                                        size_t pitch)
{
    size_t bpp = oracle_format == RETRO_PIXEL_FORMAT_XRGB8888 ? 4u : 2u;
    unsigned x, y;
    if (oracle_format != RETRO_PIXEL_FORMAT_RGB565 &&
        oracle_format != RETRO_PIXEL_FORMAT_XRGB8888) {
        fprintf(stderr, "oracle video: pixel format %u is neither RGB565 nor XRGB8888\n",
                (unsigned)oracle_format);
        exit(1);
    }
    if (data == NULL || width == 0u || width > MAX_W || height == 0u || height > MAX_H ||
        pitch < (size_t)width * bpp) {
        fprintf(stderr, "oracle video: %ux%u pitch %lu, expected at most %ux%u\n", width, height,
                (unsigned long)pitch, MAX_W, MAX_H);
        exit(1);
    }
    for (y = 0; y < height; y++) {
        const unsigned char *row = (const unsigned char *)data + (size_t)y * pitch;
        unsigned char *out = oracle_frame + (size_t)y * width * 3u;
        for (x = 0; x < width; x++) {
            unsigned r, g, b;
            if (oracle_format == RETRO_PIXEL_FORMAT_RGB565) {
                uint16_t px;
                memcpy(&px, row + 2u * x, sizeof px);
                r = (unsigned)((px >> 11) & 31u) >> 1;
                g = (unsigned)((px >> 5) & 63u) >> 2;
                b = (unsigned)(px & 31u) >> 1;
            } else {
                uint32_t px;
                memcpy(&px, row + 4u * x, sizeof px);
                r = ((px >> 16) & 0xFFu) >> 4;
                g = ((px >> 8) & 0xFFu) >> 4;
                b = (px & 0xFFu) >> 4;
            }
            out[3u * x + 0u] = (unsigned char)(r * 0x11u);
            out[3u * x + 1u] = (unsigned char)(g * 0x11u);
            out[3u * x + 2u] = (unsigned char)(b * 0x11u);
        }
    }
    oracle_w = width;
    oracle_h = height;
}

/* The oracle's audio and input callbacks are inert: the picture is the whole
   comparison, and a foreign core may call any of them. */
static void RETRO_CALLCONV oracle_silence(int16_t left, int16_t right)
{
    (void)left;
    (void)right;
}

static size_t RETRO_CALLCONV oracle_silence_batch(const int16_t *data, size_t frames)
{
    (void)data;
    return frames;
}

static void RETRO_CALLCONV oracle_idle(void)
{
}

static int16_t RETRO_CALLCONV oracle_no_input(unsigned port, unsigned device, unsigned index,
                                              unsigned id)
{
    (void)port;
    (void)device;
    (void)index;
    (void)id;
    return 0;
}

/* Hashes the kept frame exactly as cogmaster-run --hash hashes its crop: each
   dot packed into the core's RGB444 word and serialised low byte first. */
static void oracle_hash(char hex[65])
{
    cogmaster__sha256 s;
    uint8_t digest[32];
    uint8_t dot[2];
    size_t i;
    cogmaster__sha256_init(&s);
    for (i = 0; i < (size_t)oracle_w * oracle_h; i++) {
        const unsigned char *p = oracle_frame + 3u * i;
        uint16_t c = (uint16_t)((p[0] / 0x11u) | ((p[1] / 0x11u) << 4) | ((p[2] / 0x11u) << 8));
        dot[0] = (uint8_t)(c & 0xFFu);
        dot[1] = (uint8_t)(c >> 8);
        cogmaster__sha256_update(&s, dot, sizeof dot);
    }
    cogmaster__sha256_final(&s, digest);
    cogmaster__sha256_hex(digest, hex);
}

/* Runs a core in the oracle mode: its own environment, the image, a frame
   count, a raw RGB444 triple dump for mame_compare, a machine and region
   token, and an optional expected digest. The printed digest is over the
   packed little-endian dot stream, so it equals the runner's --hash. */
static int oracle_test(const char *path, const char *frames, const char *raw, const char *machine,
                       const char *region, const char *expected)
{
    static uint8_t image[262144];
    struct retro_system_info sys;
    struct retro_game_info game = {0};
    FILE *f;
    char hex[65];
    unsigned n = parse(frames), i, rc = 0;

    oracle_hw = oracle_hw_value(machine);
    oracle_core_machine = oracle_core_machine_value(machine);
    oracle_region = oracle_region_value(region);
    if (oracle_hw == NULL || oracle_core_machine == NULL || oracle_region == NULL) {
        fprintf(stderr, "oracle: unknown machine %s or region %s\n", machine, region);
        return 2;
    }
    oracle_set_dir(path);
    p_set_environment(oracle_env);
    p_init();
    memset(&sys, 0, sizeof sys);
    p_get_system_info(&sys);
    p_set_video_refresh(oracle_video);
    p_set_audio_sample(oracle_silence);
    p_set_audio_sample_batch(oracle_silence_batch);
    p_set_input_poll(oracle_idle);
    p_set_input_state(oracle_no_input);
    if (sys.need_fullpath) {
        /* A core that reads its own file gets the path and no data, as it
           asks through retro_system_info. */
        game.path = path;
    } else {
        f = fopen(path, "rb");
        if (f == NULL) {
            fprintf(stderr, "oracle: cannot read %s\n", path);
            p_deinit();
            return 1;
        }
        game.size = fread(image, 1u, sizeof image, f);
        if (game.size == 0u || !feof(f)) {
            fprintf(stderr, "oracle: %s is larger than the image buffer\n", path);
            fclose(f);
            p_deinit();
            return 1;
        }
        fclose(f);
        game.data = image;
    }
    if (!p_load_game(&game)) {
        fprintf(stderr, "oracle: the core refused %s\n", path);
        p_deinit();
        return 1;
    }
    for (i = 0; i < n; i++) {
        p_run();
    }
    if (oracle_w == 0u || oracle_h == 0u) {
        fprintf(stderr, "oracle: the core delivered no frame in %u runs\n", n);
        p_unload_game();
        p_deinit();
        return 1;
    }
    f = fopen(raw, "wb");
    if (f == NULL) {
        fprintf(stderr, "oracle: cannot write %s\n", raw);
        p_unload_game();
        p_deinit();
        return 1;
    }
    if (fwrite(oracle_frame, 1u, (size_t)oracle_w * oracle_h * 3u, f) !=
            (size_t)oracle_w * oracle_h * 3u ||
        fclose(f) != 0) {
        fprintf(stderr, "oracle: cannot write %s\n", raw);
        p_unload_game();
        p_deinit();
        return 1;
    }
    oracle_hash(hex);
    printf("oracle %ux%u frame=%u sha256=%s\n", oracle_w, oracle_h, n, hex);
    if (expected != NULL && strcmp(hex, expected) != 0) {
        fprintf(stderr, "frame digest %s, expected %s\n", hex, expected);
        rc = 1;
    }
    p_unload_game();
    p_deinit();
    return (int)rc;
}

#include "presentation.h"
#include "controls.h"
#include "battery.h"
#include "audio.h"
#include "gun.h"
#include "bios.h"

static void *span_alloc(void *user, size_t n)
{
    (void)user;
    return malloc(n);
}
static void span_free(void *user, void *p, size_t n)
{
    (void)user;
    (void)n;
    free(p);
}

#include "state.h"

/* The module's SAVE_RAM size must equal what the library reports for the same bytes, and the
   length the registration expects; the pointer is NULL exactly when the size is zero, and
   neither changes across frames. */
static int span_test(const char *path, const char *machine, const char *expected)
{
    static uint8_t image[262144];
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return 1;
    size_t n = fread(image, 1u, sizeof image, f);
    CHECK(n != 0u && feof(f));
    CHECK_EQ_U64(fclose(f), 0u);
    bool gg = strcmp(machine, "gg") == 0;
    option_machine = machine;
    option_mode = gg ? "gg" : "sms";
    want_w = gg ? 160u : 256u;
    want_h = gg ? 144u : 192u;
    cogmaster_config cfg = {0};
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = span_alloc;
    cfg.allocator.free = span_free;
    cogmaster *lib = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &lib), COGMASTER_STATUS_OK);
    if (lib == NULL)
        return 1;
    cogmaster_media media = {0};
    media.size = (uint32_t)sizeof media;
    media.machine = gg ? COGMASTER_MACHINE_GG : COGMASTER_MACHINE_SMS2;
    media.video_mode = gg ? COGMASTER_VIDEO_GG : COGMASTER_VIDEO_SMS;
    media.image = image;
    media.image_size = n;
    CHECK_EQ_U64(cogmaster_load(lib, &media), COGMASTER_STATUS_OK);
    cogmaster_battery b = {0};
    b.size = (uint32_t)sizeof b;
    CHECK_EQ_U64(cogmaster_get_battery(lib, &b), COGMASTER_STATUS_OK);
    p_set_environment(env);
    p_init();
    set_callbacks();
    CHECK(p_get_memory_data(RETRO_MEMORY_SAVE_RAM) == NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SAVE_RAM), 0u);
    struct retro_game_info game = {0};
    game.data = image;
    game.size = n;
    CHECK(p_load_game(&game));
    void *data = p_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t got = p_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    size_t want = (size_t)parse(expected);
    if (got != b.length || got != want) {
        fprintf(stderr, "span mismatch: module %lu, library %lu, expected %lu\n",
                (unsigned long)got, (unsigned long)b.length, (unsigned long)want);
        check_failures++;
    }
    CHECK(p_get_memory_data(RETRO_MEMORY_SAVE_RAM) == data);
    CHECK((data != NULL) == (got != 0u));
    for (uint32_t i = 0; i < 4u; i++)
        (void)run_one();
    CHECK(p_get_memory_data(RETRO_MEMORY_SAVE_RAM) == data);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SAVE_RAM), got);
    p_unload_game();
    CHECK(p_get_memory_data(RETRO_MEMORY_SAVE_RAM) == NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SAVE_RAM), 0u);
    p_deinit();
    cogmaster_destroy(lib);
    return check_failures != 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
    static unsigned char first[MAX_W * MAX_H * 4u];
    struct retro_system_info sys;
    struct retro_system_av_info av;
    struct retro_game_info game;
    static const unsigned char one_byte[1] = {0};
    char version[32];
    char hex[65];
    cogmaster_versions v;
    unsigned run, aspect_w, aspect_h, bad_counts = 0;
    size_t total = 0;

    if ((argc == 12 || argc == 13) && strcmp(argv[2], "bios") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : bios_test(argv + 3, argc == 13 ? argv[12] : "auto");
        module_close();
        return rc;
    }

    if (argc == 5 && strcmp(argv[2], "bios_fm") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : bios_fm_test(argv[3], argv[4]);
        module_close();
        return rc;
    }

    if (argc == 8 && strcmp(argv[2], "fm_option") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : fm_test(argv[3], argv[4], argv[5], argv[6], argv[7]);
        module_close();
        return rc;
    }

    if (argc == 7 && strcmp(argv[2], "audio") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : audio_test(argv[3], argv[4], argv[5], argv[6]);
        module_close();
        return rc;
    }

    if (argc == 6 && strcmp(argv[2], "span") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : span_test(argv[3], argv[4], argv[5]);
        module_close();
        return rc;
    }

    if (argc == 5 && strcmp(argv[2], "battery") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : battery_test(argv[3], argv[4]);
        module_close();
        return rc;
    }

    if (argc == 5 && strcmp(argv[2], "adapter") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL      ? 1
                 : gun_named(argv[3]) ? gun_test(argv[3])
                                      : adapter_test(argv[3], argv[4]);
        module_close();
        return rc;
    }

    if (argc == 4 && strcmp(argv[2], "controls") == 0) {
        rgb565 = strcmp(argv[3], "rgb565") == 0;
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : controls_test();
        module_close();
        return rc;
    }

    if (argc == 4 && strcmp(argv[2], "controls_late") == 0) {
        rgb565 = strcmp(argv[3], "rgb565") == 0;
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        control_late = 1;
        int rc = missing != NULL ? 1 : controls_test();
        module_close();
        return rc;
    }

    if (argc == 6 && strcmp(argv[2], "state") == 0 && strcmp(argv[3], "older") == 0) {
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : state_older(argv[4], argv[5]);
        module_close();
        return rc;
    }

    if (argc == 5 && strcmp(argv[2], "state") == 0) {
        rgb565 = strcmp(argv[4], "rgb565") == 0;
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : state_test(argv[3], argv[1]);
        module_close();
        return rc;
    }

    if (argc == 4 && strcmp(argv[2], "presentation") == 0) {
        rgb565 = strcmp(argv[3], "rgb565") == 0;
        if (!module_open(argv[1]))
            return 1;
        resolve_all();
        int rc = missing != NULL ? 1 : presentation_test();
        module_close();
        return rc;
    }

    if (argc == 10 && strcmp(argv[2], "cheat") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL
                     ? 1
                     : cheat_test(argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9]);
        module_close();
        return rc;
    }
    if (argc == 6 && strcmp(argv[2], "cheat_failed_load") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : cheat_failed_load_test(argv[3], argv[4], argv[5]);
        module_close();
        return rc;
    }
    if ((argc == 6 || argc == 7 || argc == 8 || argc == 10 ||
         (argc == 11 && strcmp(argv[10], "sysram") == 0)) &&
        strcmp(argv[2], "frame") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL
                     ? 1
                     : frame_test(argv[3], argv[4], argv[5], argc >= 7 ? argv[6] : NULL,
                                  argc >= 8 ? argv[7] : NULL, argc >= 10 ? argv[8] : NULL,
                                  argc >= 10 ? argv[9] : NULL, argc == 11);
        module_close();
        return rc;
    }
    if (argc == 6 && strcmp(argv[2], "sgboard") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : sgboard_test(argv[3], argv[4], argv[5]);
        module_close();
        return rc;
    }
    if (argc == 4 && strcmp(argv[2], "sc3000") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : sc3000_test(argv[3]);
        module_close();
        return rc;
    }
    if (argc == 3 && strcmp(argv[2], "sc3000_length") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : sc3000_length_test();
        module_close();
        return rc;
    }
    if (argc == 5 && strcmp(argv[2], "refusal") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : refusal_test(argv[3], argv[4]);
        module_close();
        return rc;
    }
    if (argc == 5 && strcmp(argv[2], "keyboard") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : keyboard_test();
        int fixture = missing != NULL ? 1 : keyboard_fixture(argv[3], argv[4]);
        module_close();
        return rc || fixture;
    }
    if (argc == 5 && strcmp(argv[2], "terebi") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : terebi_test(argv[3], argv[4]);
        module_close();
        return rc;
    }
    if (argc == 3 && strcmp(argv[2], "options") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        int rc = missing != NULL ? 1 : options_test();
        module_close();
        return rc;
    }
    if ((argc == 8 || argc == 9) && strcmp(argv[2], "oracle") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        if (missing != NULL) {
            fprintf(stderr, "missing entry point %s\n", missing);
            module_close();
            return 1;
        }
        int rc =
            oracle_test(argv[3], argv[4], argv[5], argv[6], argv[7], argc == 9 ? argv[8] : NULL);
        module_close();
        return rc;
    }
    if (argc == 5 && strcmp(argv[2], "content") == 0) {
        if (!module_open(argv[1])) {
            return 1;
        }
        resolve_all();
        if (missing != NULL) {
            module_close();
            return 1;
        }
        int rc = content_test(argv[3], argv[4]);
        module_close();
        return rc;
    }
    if (argc != 8 || (strcmp(argv[2], "xrgb8888") != 0 && strcmp(argv[2], "rgb565") != 0) ||
        strlen(argv[3]) != 64u) {
        fprintf(stderr, "usage: cogmaster-test-libretro-host <module> xrgb8888|rgb565 <sha256> "
                        "W H AW AH\n");
        return 2;
    }
    rgb565 = strcmp(argv[2], "rgb565") == 0;
    want_w = parse(argv[4]);
    want_h = parse(argv[5]);
    aspect_w = parse(argv[6]);
    aspect_h = parse(argv[7]);
    if (want_w == 0u || want_w > MAX_W || want_h == 0u || want_h > MAX_H || aspect_w == 0u ||
        aspect_h == 0u) {
        fprintf(stderr, "cogmaster-test-libretro-host: bad geometry\n");
        return 2;
    }
    if (!module_open(argv[1])) {
        fprintf(stderr, "cannot load %s\n", argv[1]);
        return 1;
    }
    /* Every entry point, before anything else is called. */
    resolve_all();
    if (missing != NULL) {
        fprintf(stderr, "missing entry point %s\n", missing);
        module_close();
        return 1;
    }

    memset(&v, 0, sizeof v);
    v.size = (uint32_t)sizeof v;
    CHECK_EQ_U64(cogmaster_get_versions(&v), COGMASTER_STATUS_OK);
    snprintf(version, sizeof version, "%u.%u.%u", (unsigned)v.library_major,
             (unsigned)v.library_minor, (unsigned)v.library_patch);

    CHECK_EQ_U64(p_api_version(), RETRO_API_VERSION);
    p_set_environment(env);
    CHECK_EQ_U64(no_game_calls, 1);
    CHECK_EQ_U64(options_calls, 1u);
    CHECK_EQ_U64(no_game_value, 1);
    p_init();

    memset(&sys, 0, sizeof sys);
    p_get_system_info(&sys);
    check_string("library_name", sys.library_name, "cogmaster");
    check_string("library_version", sys.library_version, version);
    check_string("valid_extensions", sys.valid_extensions, "sms|gg|bin|rom|sg|sc");
    CHECK_EQ_U64(sys.need_fullpath, 0);
    set_callbacks();

    /* Content is refused; only the test card runs in this release. */
    memset(&game, 0, sizeof game);
    game.data = one_byte;
    game.size = sizeof one_byte;
    CHECK_EQ_U64(p_load_game(&game), 0);
    CHECK_EQ_U64(p_load_game_special(0, &game, 1), 0);
    CHECK_EQ_U64(pixel_format_calls, 0);

    /* A .sg path selects the SG-1000: the HALT image loads and exports its 1 KiB of work RAM. */
    static uint8_t sg_halt[1024];
    memset(sg_halt, 0x76, sizeof sg_halt);
    game.path = "game.sg";
    game.data = sg_halt;
    game.size = sizeof sg_halt;
    CHECK_EQ_U64(p_load_game(&game), 1);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 1024u);
    p_unload_game();

    /* The sg1000 option selects the SG-1000 for content whose path does not. */
    option_machine = "sg1000";
    game.path = "game.sms";
    CHECK_EQ_U64(p_load_game(&game), 1);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 1024u);
    p_unload_game();
    option_machine = NULL;

    /* No content: the pixel format is set before load returns (L861-865). */
    pixel_format_calls = 0;
    CHECK_EQ_U64(p_load_game(NULL), 1);
    CHECK_EQ_U64(pixel_format_calls, 1);
    CHECK_EQ_U64(pixel_format, rgb565 ? RETRO_PIXEL_FORMAT_RGB565 : RETRO_PIXEL_FORMAT_XRGB8888);
    CHECK_EQ_U64(p_get_region(), RETRO_REGION_NTSC);

    memset(&av, 0, sizeof av);
    p_get_system_av_info(&av);
    CHECK_EQ_U64(av.geometry.base_width, want_w);
    CHECK_EQ_U64(av.geometry.base_height, want_h);
    CHECK_EQ_U64(av.geometry.max_width, MAX_W);
    CHECK_EQ_U64(av.geometry.max_height, MAX_H);
    CHECK_EQ_DBL(av.geometry.aspect_ratio, (float)aspect_w / (float)aspect_h);
    CHECK_EQ_DBL(av.timing.fps, 1640625.0 / 27379.0);
    CHECK_EQ_DBL(av.timing.sample_rate, 48000.0);

    /* Save states and the system-RAM export both work after a load. The state
       is larger than the frame buffer, so it gets its own buffer. */
    size_t state_size = p_serialize_size();
    CHECK(state_size != 0u);
    unsigned char *state_buf = (unsigned char *)malloc(state_size);
    CHECK(state_buf != NULL);
    if (state_buf != NULL) {
        CHECK_EQ_U64(p_serialize(NULL, state_size), 0u);
        CHECK_EQ_U64(p_serialize(state_buf, state_size - 1u), 0u);
        CHECK_EQ_U64(p_serialize(state_buf, state_size), 1u);
        CHECK_EQ_U64(p_unserialize(state_buf, state_size - 1u), 0u);
        CHECK_EQ_U64(p_unserialize(state_buf, state_size), 1u);
        free(state_buf);
    }
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SAVE_RAM), 0);
    CHECK(p_get_memory_data(RETRO_MEMORY_SAVE_RAM) == NULL);
    CHECK(p_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) != NULL);
    CHECK_EQ_U64(p_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), 8192u);
    p_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    p_cheat_reset();
    p_cheat_set(0, true, "");

    /* 60 frames, one video call each, every one equal to the first although
       the copy is poisoned before each; frame 60 hashes to the pin. Audio is
       counted from the first frame on. */
    for (run = 1; run <= AUDIO_FRAMES; run++) {
        size_t n = run_one();
        total += n;
        if (n != 801u && n != 802u) {
            if (bad_counts == 0) {
                fprintf(stderr, "frame %u delivered %lu stereo frames, expected 801 or 802\n", run,
                        (unsigned long)n);
            }
            bad_counts++;
        }
        if (run == 1u) {
            memcpy(first, frame, sizeof first);
        } else if (run <= FRAMES) {
            check_same(first, run);
        }
        if (run == FRAMES) {
            CHECK_EQ_U64(video_calls, FRAMES);
            hash_frame(hex);
            if (strcmp(hex, argv[3]) != 0) {
                fprintf(stderr, "frame 60 sha256 %s, expected %s: the digest differs\n", hex,
                        argv[3]);
                check_failures++;
            }
        }
    }
    CHECK_EQ_U64(video_calls, AUDIO_FRAMES);
    CHECK_EQ_U64(video_bad, 0);
    CHECK_EQ_U64(bad_counts, 0);
    CHECK_EQ_U64(total, AUDIO_SAMPLES);
    CHECK_EQ_U64(batch_calls, rgb565 ? 0u : AUDIO_FRAMES);
    CHECK_EQ_U64(rgb565 ? sample_frames : batch_frames, AUDIO_SAMPLES);
    CHECK_EQ_U64(batch_nonzero, 0);
    CHECK_EQ_U64(sample_nonzero, 0);

    /* A power cycle shows the same card. */
    p_reset();
    (void)run_one();
    check_same(first, AUDIO_FRAMES + 1u);

    /* Unload, deinit and start again: no state survives, so the first frame
       is the card and its audio starts from a zero remainder (801). */
    p_unload_game();
    p_deinit();
    no_game_calls = 0;
    pixel_format_calls = 0;
    p_set_environment(env);
    p_init();
    set_callbacks();
    CHECK_EQ_U64(no_game_calls, 1);
    CHECK_EQ_U64(p_load_game(NULL), 1);
    CHECK_EQ_U64(pixel_format_calls, 1);
    video_calls = 0;
    CHECK_EQ_U64(run_one(), 801u);
    CHECK_EQ_U64(video_calls, 1);
    check_same(first, 1u);

    p_unload_game();
    p_deinit();
    module_close();
    CHECK_DONE();
}
