/* The libretro adapter: the 25 entry points of libretro.h, written as a thin
 * client of cogmaster.h. "Lnnn" is a line of the vendored libretro.h
 * (RetroArch v1.22.2, see PROVENANCE.md).
 *
 * retro_load_game(NULL) loads the built-in test card; game.data loads a
 * cartridge through the public library API. Audio is whatever the library
 * delivers each frame, so a frontend that paces on audio runs at the core's
 * rate. The av_info division is the only floating point in the shipped
 * code; the core itself is integer only. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aim.h"
#include "bios.h"
#include "cogmaster.h"
#include "eyes.h"
#include "decode.h"
#include "libretro.h"
#include "keyboard.h"
#include "palette.h"

/* The library renders at 48 kHz only. */
#define LR_SAMPLE_RATE 48000u
/* The most sample frames one video frame holds: 966 on PAL. */
#define LR_AUDIO_CAPACITY 966u

#ifdef COGMASTER_LIBRETRO_RGB565
typedef uint16_t lr_pixel;
#define LR_PIXEL_FORMAT RETRO_PIXEL_FORMAT_RGB565
#define LR_CONVERT cogmaster__rgb444_to_rgb565
#else
typedef uint32_t lr_pixel;
#define LR_PIXEL_FORMAT RETRO_PIXEL_FORMAT_XRGB8888
#define LR_CONVERT cogmaster__rgb444_to_rgb888
#endif

/* The machine a no-content load shows: the Master System card, or the Game
   Gear card in a test-only build. */
#ifdef COGMASTER_LIBRETRO_TEST_GG
#define LR_NO_CONTENT_MACHINE COGMASTER_MACHINE_GG
#else
#define LR_NO_CONTENT_MACHINE COGMASTER_MACHINE_SMS2
#endif

/* All adapter state. A frontend may keep the module loaded between sessions,
   so retro_deinit returns every one of these to its initial value (L7607),
   and retro_load_game resets the per-game ones. */
static retro_environment_t env_cb;
static retro_video_refresh_t video_cb;
static retro_audio_sample_t audio_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t input_poll_cb;
static retro_input_state_t input_state_cb;
static cogmaster *inst;
static int loaded;
static size_t serialize_size;
static cogmaster_info info;
static uint16_t *native;
static lr_pixel *pixels;
static int16_t audio_pcm[LR_AUDIO_CAPACITY * 2u];
static unsigned controllers[2] = {RETRO_DEVICE_JOYPAD, RETRO_DEVICE_JOYPAD};
static int full_field, square_pixels;
static struct retro_game_geometry geometry;
/* What each port carries (COGMASTER_DEVICE_*), chosen at load. */
static uint32_t port_device[2];
static int status_logged;
/* The 3-D view: a pure host rule over the pictures; nothing here is hashed or saved. `stereo` is
   4 for the frames after the shutter eye changed, `last_eye` the eye before, and the retained
   pictures are one per eye plus the red-cyan mix, all in the native RGB444 layout. */
enum { LR_VIEW_LEFT, LR_VIEW_RIGHT, LR_VIEW_ALTERNATE, LR_VIEW_ANAGLYPH, LR_VIEW_OFF };
#define LR_STEREO_FRAMES 4u
static int eye_view;
static unsigned stereo, last_eye;
static uint16_t *eye_mem, *eye_pic[2], *eye_mix;

/* The Light Phaser: the picture's rectangle at the last completed frame (the aim is mapped through
   it, one frame late after a mode change), a cursor per port for a frontend that gives a pad, the
   aim sent last (0 0 for none) and the crosshair's options. Presentation only: nothing here is
   hashed or saved. */
static struct cogmaster__aim_rect aim_rect;
static uint32_t phaser_cursor[2][2], phaser_aim[2][2];
static int crosshair;
static uint16_t crosshair_colour;

#include "options.h"

static void lr_cursors(void)
{
    for (unsigned port = 0u; port < 2u; port++) {
        phaser_cursor[port][0] = phaser_cursor[port][1] = COGMASTER_AIM_CURSOR_UNSET;
        phaser_aim[port][0] = phaser_aim[port][1] = 0u;
    }
}

static void lr_presentation(void)
{
    /* The native RGB444 layout 0000BBBBGGGGRRRR, which LR_CONVERT reads. */
    static const uint16_t colours[4] = {
        0x0FFF, /* white */
        0x000F, /* red */
        0x00F0, /* green */
        0x00FF, /* yellow */
    };
    crosshair = !lr_option("cogmaster_crosshair", "off");
    crosshair_colour = lr_option("cogmaster_crosshair_colour", "red")      ? colours[1]
                       : lr_option("cogmaster_crosshair_colour", "green")  ? colours[2]
                       : lr_option("cogmaster_crosshair_colour", "yellow") ? colours[3]
                                                                           : colours[0];
    full_field = lr_option("cogmaster_gg_view", "full");
    square_pixels = lr_option("cogmaster_gg_aspect", "square");
    eye_view = lr_option("cogmaster_3d_view", "right")       ? LR_VIEW_RIGHT
               : lr_option("cogmaster_3d_view", "alternate") ? LR_VIEW_ALTERNATE
               : lr_option("cogmaster_3d_view", "anaglyph")  ? LR_VIEW_ANAGLYPH
               : lr_option("cogmaster_3d_view", "off")       ? LR_VIEW_OFF
                                                             : LR_VIEW_LEFT;
}

/* One line to the frontend's log, when it offers one. */
static void lr_log(const char *message)
{
    struct retro_log_callback cb = {0};
    if (env_cb != NULL && env_cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &cb) && cb.log != NULL) {
        cb.log(RETRO_LOG_WARN, "cogmaster: %s\n", message);
    }
}

static struct retro_game_geometry lr_geometry(uint32_t w, uint32_t h)
{
    struct retro_game_geometry g;
    uint32_t pn = info.par_num, pd = info.par_den;
    if (info.video_mode == COGMASTER_VIDEO_GG && square_pixels) {
        pn = pd = 1u;
    }
    g.base_width = w;
    g.base_height = h;
    g.max_width = info.max_w;
    g.max_height = info.max_h;
    g.aspect_ratio = (float)((double)w * pn / ((double)h * pd));
    return g;
}

static const struct retro_controller_description lr_devices[] = {
    {"Control Pad", RETRO_DEVICE_JOYPAD},
    {"None", RETRO_DEVICE_NONE},
    {"Light Phaser", RETRO_DEVICE_LIGHTGUN}};
static struct retro_controller_info lr_ports[] = {{lr_devices, 3u}, {lr_devices, 3u}, {NULL, 0u}};
static struct retro_input_descriptor lr_inputs[] = {
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_UP, "Up"},
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_DOWN, "Down"},
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_LEFT, "Left"},
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_RIGHT, "Right"},
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_B, "Button 1"},
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_A, "Button 2"},
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_START, "Pause / Start"},
    {0u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_SELECT, "Console Reset"},
    {1u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_UP, "Up"},
    {1u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_DOWN, "Down"},
    {1u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_LEFT, "Left"},
    {1u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_RIGHT, "Right"},
    {1u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_B, "Button 1"},
    {1u, RETRO_DEVICE_JOYPAD, 0u, RETRO_DEVICE_ID_JOYPAD_A, "Button 2"},
    {0u, RETRO_DEVICE_LIGHTGUN, 0u, RETRO_DEVICE_ID_LIGHTGUN_TRIGGER, "Trigger"},
    {1u, RETRO_DEVICE_LIGHTGUN, 0u, RETRO_DEVICE_ID_LIGHTGUN_TRIGGER, "Trigger"},
    {0u, RETRO_DEVICE_LIGHTGUN, 0u, RETRO_DEVICE_ID_LIGHTGUN_START, "Pause / Start"},
    {0u, RETRO_DEVICE_LIGHTGUN, 0u, RETRO_DEVICE_ID_LIGHTGUN_SELECT, "Console Reset"},
    {0u, 0u, 0u, 0u, NULL}};

/* The allocator the adapter hands the core: the C library's malloc and free. */
static void *lr_alloc(void *user, size_t size)
{
    (void)user;
    return malloc(size);
}

static void lr_free(void *user, void *ptr, size_t size)
{
    (void)user;
    (void)size;
    free(ptr);
}

/* The frontend's typed codes, one slot per index. This is a bounded mirror used
   only to rebuild the instance table on every set and reset: the instance table
   stays the single source of truth the CPU consults, and nothing here is saved
   or hashed. `compare` is meaningful only when `has_compare` is set; `kind` is
   the decode's kind for a Game Genie, Pro Action Replay or X-Terminator code,
   copied from the decoded value and never inferred from the digits, and is host
   input like the rest, never written to a state or a hash. */
static struct {
    uint16_t address, compare;
    uint8_t data, has_compare, present, enabled, kind;
} lr_cheat[COGMASTER_CHEAT_MAX];

/* Empties the mirror and, when an instance exists, the instance table. The one
   path behind retro_cheat_reset and every content change. */
static void lr_cheat_clear(void)
{
    memset(lr_cheat, 0, sizeof lr_cheat);
    if (inst != NULL) {
        (void)cogmaster_cheat_clear(inst);
    }
}

/* The word a refused add logs, from the closed vocabulary: the public status,
   or NULL when nothing is logged. ERR_CHEAT_FULL and ERR_NO_CONTENT are mapped
   for the two statuses the public surface can tell apart, but neither is
   reachable from lr_cheat_rebuild, which clears the table first, bounds the
   walk by COGMASTER_CHEAT_MAX and returns early when nothing is loaded, so the
   two tokens are future-proofing only. ERR_ARGUMENT and ERR_STRUCT_SIZE are
   impossible from cogmaster_cheat_add through this call site and log nothing.
   The one refusal reachable for a well-formed X-Terminator code is the
   profile rule: on the SG-1000 profile the add is refused and CHEAT_RANGE maps
   to the fixed word `cheat range`, exactly as a refused Pro Action Replay add
   is. A prefixed address outside $C000-$DFFF is refused by the decoder's
   `address` token before the mirror is reached, so the add never sees it and no
   new word is added for the third kind. */
static const char *lr_cheat_refusal(cogmaster_status status)
{
    switch (status) {
    case COGMASTER_STATUS_ERR_CHEAT_FULL:
        return "table_full";
    case COGMASTER_STATUS_ERR_NO_CONTENT:
        return "no_content";
    case COGMASTER_STATUS_ERR_CHEAT_RANGE:
        return "cheat range";
    default:
        return NULL;
    }
}

/* Rebuilds the instance table from the mirror in index order, so the lowest
   enabled match wins exactly as the core documents. A slot the core refuses
   cannot be patched on this content: it is dropped with a fixed word, never the
   code the frontend typed, and the walk never restarts. */
static void lr_cheat_rebuild(void)
{
    unsigned i;
    if (inst == NULL || !loaded) {
        return;
    }
    (void)cogmaster_cheat_clear(inst);
    for (i = 0u; i < COGMASTER_CHEAT_MAX; i++) {
        cogmaster_cheat c;
        cogmaster_status status;
        if (!lr_cheat[i].present || !lr_cheat[i].enabled) {
            continue;
        }
        memset(&c, 0, sizeof c);
        c.size = (uint32_t)sizeof c;
        c.address = lr_cheat[i].address;
        c.data = lr_cheat[i].data;
        c.kind = lr_cheat[i].kind;
        c.compare = lr_cheat[i].has_compare ? lr_cheat[i].compare : (uint16_t)COGMASTER_CHEAT_ANY;
        status = cogmaster_cheat_add(inst, &c);
        if (status != COGMASTER_STATUS_OK) {
            const char *word = lr_cheat_refusal(status);
            if (word != NULL) {
                lr_log(word);
            }
            lr_cheat[i].present = 0u;
        }
    }
}

/* Whether any mirror slot holds a code. retro_load_game reads this before its
   leading lr_unload clears the mirror, so a refused load names the drop only
   when the player had a code to lose. */
static int lr_cheat_any(void)
{
    unsigned i;
    for (i = 0u; i < COGMASTER_CHEAT_MAX; i++) {
        if (lr_cheat[i].present) {
            return 1;
        }
    }
    return 0;
}

/* Frees the frame buffers and forgets the loaded game. A code from the previous
   content must never reach the next one, so the cheat mirror is cleared here:
   load, unload and deinit all pass through. The drop is not named here, because
   this also runs at the head of every load and on a plain unload or deinit; only
   a refused load, which costs the player a code, logs `cheat clear`, from
   retro_load_game's failure returns. */
static void lr_unload(void)
{
    free(native);
    native = NULL;
    free(pixels);
    pixels = NULL;
    free(eye_mem);
    eye_mem = eye_mix = eye_pic[0] = eye_pic[1] = NULL;
    stereo = last_eye = 0u;
    lr_cursors();
    lr_cheat_clear();
    memset(&aim_rect, 0, sizeof aim_rect);
    port_device[0] = port_device[1] = COGMASTER_DEVICE_PAD;
    status_logged = 0;
    loaded = 0;
    serialize_size = 0u;
    memset(&info, 0, sizeof info);
    full_field = square_pixels = 0;
    memset(&geometry, 0, sizeof geometry);
}

/* L7511: called before retro_init. Declaring no-game support (L1051) makes
   the frontend call retro_load_game(NULL). */
void retro_set_environment(retro_environment_t cb)
{
    bool no_game = true;
    env_cb = cb;
    if (cb != NULL) {
        (void)cb(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &no_game);
        lr_register_options(cb);
    }
}

void retro_set_video_refresh(retro_video_refresh_t cb)
{
    video_cb = cb;
}

/* L7448-7465: the frontend may register either audio callback; retro_run
   prefers the batch callback when both are registered. */
void retro_set_audio_sample(retro_audio_sample_t cb)
{
    audio_cb = cb;
}

void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb)
{
    audio_batch_cb = cb;
}

void retro_set_input_poll(retro_input_poll_t cb)
{
    input_poll_cb = cb;
}

void retro_set_input_state(retro_input_state_t cb)
{
    input_state_cb = cb;
}

/* L7582: the one instance lives from here to retro_deinit. A failed create
   leaves inst NULL and retro_load_game then refuses. */
void retro_init(void)
{
    cogmaster_config cfg;
    if (inst != NULL) {
        return;
    }
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = lr_alloc;
    cfg.allocator.free = lr_free;
    if (cogmaster_create(&cfg, &inst) != COGMASTER_STATUS_OK) {
        inst = NULL;
    }
}

/* L7607: reset every static; the module may be initialised again. */
void retro_deinit(void)
{
    lr_unload();
    cogmaster_destroy(inst);
    inst = NULL;
    env_cb = NULL;
    video_cb = NULL;
    audio_cb = NULL;
    audio_batch_cb = NULL;
    input_poll_cb = NULL;
    input_state_cb = NULL;
    controllers[0] = RETRO_DEVICE_JOYPAD;
    controllers[1] = RETRO_DEVICE_JOYPAD;
}

unsigned retro_api_version(void)
{
    return RETRO_API_VERSION;
}

/* Whether a content path ends in ext, case-insensitively. The frontend may give
   in-memory content with no path. */
static int lr_has_extension(const char *path, const char *ext)
{
    size_t n = path != NULL ? strlen(path) : 0u, e = strlen(ext);
    if (n <= e) {
        return 0;
    }
    for (size_t i = 0u; i < e; i++) {
        char c = path[n - e + i];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c != ext[i]) {
            return 0;
        }
    }
    return 1;
}

/* L7627: in-memory content enables frontend archive extraction and patches. */
void retro_get_system_info(struct retro_system_info *sys)
{
    if (sys == NULL) {
        return;
    }
    memset(sys, 0, sizeof *sys);
    sys->library_name = "cogmaster";
    sys->library_version = COGMASTER_LIBRETRO_VERSION;
    sys->valid_extensions = "sms|gg|bin|rom|sg|sc";
    sys->need_fullpath = false;
    sys->block_extract = false;
}

/* L7642: geometry and timing, all from cogmaster_get_info of the loaded
   machine. The base size is the crop, the maximum the largest field. The
   display aspect is the crop's width times the pixel aspect ratio over its
   height: 256 x 8/7 over 192 = 32/21 for the Master System. */
void retro_get_system_av_info(struct retro_system_av_info *av)
{
    if (av == NULL) {
        return;
    }
    memset(av, 0, sizeof *av);
    if (!loaded) {
        return;
    }
    av->geometry = geometry;
    av->timing.fps = (double)info.fps_num / (double)info.fps_den;
    av->timing.sample_rate = (double)LR_SAMPLE_RATE;
}

void retro_set_controller_port_device(unsigned port, unsigned device)
{
    if (port < 2u) {
        controllers[port] = device == RETRO_DEVICE_JOYPAD || device == RETRO_DEVICE_LIGHTGUN
                                ? device
                                : RETRO_DEVICE_NONE;
    }
}

static uint32_t lr_button(unsigned port, unsigned id)
{
    return input_poll_cb != NULL && input_state_cb != NULL &&
                   controllers[port] == RETRO_DEVICE_JOYPAD &&
                   input_state_cb(port, RETRO_DEVICE_JOYPAD, 0u, id) != 0
               ? 1u
               : 0u;
}

/* Pause and Reset: the Pause and Select buttons of a control pad, or Start and Select of a
   frontend's light gun on port 0, which then has no pad to give them. */
static uint32_t lr_console(unsigned pad_id, unsigned gun_id)
{
    if (controllers[0] != RETRO_DEVICE_LIGHTGUN) {
        return lr_button(0u, pad_id);
    }
    return input_poll_cb != NULL && input_state_cb != NULL &&
                   input_state_cb(0u, RETRO_DEVICE_LIGHTGUN, 0u, gun_id) != 0
               ? 1u
               : 0u;
}

/* How far a stick moves a Sports Pad or Paddle: k counts per frame at full deflection. These
   numbers are judged locally, as is the dead zone. RetroArch's
   delivery of a mouse to a port that is not set to a mouse is unmeasured, so the stick and the
   D-pad are the sure way to move the device. */
#define LR_STICK_SPORTS 6
#define LR_STICK_PADDLE 4
#define LR_STICK_PHASER 4
#define LR_STICK_DEAD 6554 /* 20 percent of the full 32768 */
#define LR_DPAD_COUNTS 2
#define LR_AXIS_MAX 32767

static uint32_t lr_mouse_button(unsigned port, unsigned id)
{
    return input_state_cb(port, RETRO_DEVICE_MOUSE, 0u, id) != 0 ? 1u : 0u;
}

/* One axis of a motion port, 0 for x and 1 for y: the mouse delta (already relative), the left
   stick past the dead zone and the D-pad, summed and held inside what the library accepts. pad
   holds the D-pad bits, up, down, left, right from bit 0. Only base device ids are asked. The
   stick's k counts are cut toward zero, which gives k - 1 at +32767 and k at -32768; the phaser's
   cursor asks for rounding (nearest), so that full deflection is k counts to either side. */
static int32_t lr_axis(unsigned port, unsigned axis, int32_t k, int nearest, uint32_t pad)
{
    static const unsigned mouse_id[2] = {RETRO_DEVICE_ID_MOUSE_X, RETRO_DEVICE_ID_MOUSE_Y};
    static const unsigned stick_id[2] = {RETRO_DEVICE_ID_ANALOG_X, RETRO_DEVICE_ID_ANALOG_Y};
    int32_t mouse = input_state_cb(port, RETRO_DEVICE_MOUSE, 0u, mouse_id[axis]);
    int32_t stick =
        input_state_cb(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, stick_id[axis]);
    uint32_t more = axis == 0u ? pad >> 3 : pad >> 1;
    uint32_t less = axis == 0u ? pad >> 2 : pad;
    int32_t dpad = (int32_t)(more & 1u) - (int32_t)(less & 1u);
    int32_t half = nearest ? (stick < 0 ? -16384 : 16384) : 0;
    int32_t sum =
        mouse + (stick > -LR_STICK_DEAD && stick < LR_STICK_DEAD ? 0 : (stick * k + half) / 32768) +
        dpad * LR_DPAD_COUNTS;
    return sum > LR_AXIS_MAX ? LR_AXIS_MAX : (sum < -LR_AXIS_MAX ? -LR_AXIS_MAX : sum);
}

/* The aim and trigger of the Light Phaser on a port, sent as the 1-based field aim (0 0 for none).
   A frontend light gun gives the pointer, mapped through the picture's rectangle; a control pad
   gives a cursor that moves like a Sports Pad and is always on the picture. Returns the trigger
   as p bit 4. */
static uint32_t lr_phaser(unsigned port, uint32_t pad)
{
    uint32_t *at = phaser_aim[port];
    if (controllers[port] == RETRO_DEVICE_LIGHTGUN) {
        int32_t sx =
            input_state_cb(port, RETRO_DEVICE_LIGHTGUN, 0u, RETRO_DEVICE_ID_LIGHTGUN_SCREEN_X);
        int32_t sy =
            input_state_cb(port, RETRO_DEVICE_LIGHTGUN, 0u, RETRO_DEVICE_ID_LIGHTGUN_SCREEN_Y);
        int off = input_state_cb(port, RETRO_DEVICE_LIGHTGUN, 0u,
                                 RETRO_DEVICE_ID_LIGHTGUN_IS_OFFSCREEN) != 0;
        cogmaster__aim_from_screen(&aim_rect, sx, sy, off, &at[0], &at[1]);
        return input_state_cb(port, RETRO_DEVICE_LIGHTGUN, 0u, RETRO_DEVICE_ID_LIGHTGUN_TRIGGER) !=
                       0
                   ? 1u << 4
                   : 0u;
    }
    cogmaster__aim_step(&aim_rect, &phaser_cursor[port][0], &phaser_cursor[port][1],
                        lr_axis(port, 0u, LR_STICK_PHASER, 1, pad),
                        lr_axis(port, 1u, LR_STICK_PHASER, 1, pad));
    at[0] = phaser_cursor[port][0];
    at[1] = phaser_cursor[port][1];
    return ((pad >> 4 | pad >> 5 | lr_mouse_button(port, RETRO_DEVICE_ID_MOUSE_LEFT)) & 1u) << 4;
}

/* The SK-1100 keyboard, polled once a frame on the frontend's keyboard device, independent of the
   joypad devices: a key reaches the core while a port holds no pad. Guarded only by the input
   callbacks. The map is rows 0-6, so a pressed cell's bit stays below 84 and the reserved tail is
   never set. */
static void lr_keys(uint32_t keys[3])
{
    keys[0] = keys[1] = keys[2] = 0u;
    if (input_poll_cb == NULL || input_state_cb == NULL) {
        return;
    }
    for (size_t i = 0u; i < sizeof lr_keyboard / sizeof lr_keyboard[0]; i++) {
        const struct lr_key *key = &lr_keyboard[i];
        if (input_state_cb(0u, RETRO_DEVICE_KEYBOARD, 0u, key->retrok) != 0) {
            unsigned bit = key->row * 12u + key->col;
            keys[bit >> 5] |= 1u << (bit & 31u);
        }
    }
}

static void lr_input(const uint32_t keys[3])
{
    static const unsigned buttons[6] = {RETRO_DEVICE_ID_JOYPAD_UP,   RETRO_DEVICE_ID_JOYPAD_DOWN,
                                        RETRO_DEVICE_ID_JOYPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_RIGHT,
                                        RETRO_DEVICE_ID_JOYPAD_B,    RETRO_DEVICE_ID_JOYPAD_A};
    cogmaster_input in = {0};
    uint32_t pad[2] = {0u, 0u};
    int32_t axis[2][2] = {{0, 0}, {0, 0}};
    int connected = input_poll_cb != NULL && input_state_cb != NULL;
    in.size = sizeof in;
    memset(phaser_aim, 0, sizeof phaser_aim);
    for (unsigned port = 0u; port < 2u; port++) {
        uint32_t device = connected && controllers[port] != RETRO_DEVICE_NONE
                              ? port_device[port]
                              : COGMASTER_DEVICE_NONE;
        if (port == 0u) {
            in.port1 = device;
        } else {
            in.port2 = device;
        }
        if (device == COGMASTER_DEVICE_NONE) {
            continue;
        }
        for (unsigned bit = 0u; bit < 6u; bit++) {
            pad[port] |= lr_button(port, buttons[bit]) << bit;
        }
        if (device == COGMASTER_DEVICE_LIGHT_PHASER) {
            pad[port] = lr_phaser(port, pad[port]);
            axis[port][0] = (int32_t)phaser_aim[port][0];
            axis[port][1] = (int32_t)phaser_aim[port][1];
        } else if (controllers[port] == RETRO_DEVICE_JOYPAD &&
                   (device == COGMASTER_DEVICE_SPORTS_PAD || device == COGMASTER_DEVICE_PADDLE)) {
            /* A frontend light gun on a port whose option is not the phaser is ignored. */
            int32_t k = device == COGMASTER_DEVICE_SPORTS_PAD ? LR_STICK_SPORTS : LR_STICK_PADDLE;
            axis[port][0] = lr_axis(port, 0u, k, 0, pad[port]);
            axis[port][1] = lr_axis(port, 1u, k, 0, pad[port]);
            /* Buttons 1 and 2: RetroPad B and A, or the mouse buttons. */
            pad[port] = (pad[port] & 0x30u) |
                        lr_mouse_button(port, RETRO_DEVICE_ID_MOUSE_LEFT) << 4 |
                        lr_mouse_button(port, RETRO_DEVICE_ID_MOUSE_RIGHT) << 5;
        }
    }
    in.p1 = pad[0];
    in.p2 = pad[1];
    in.x1 = axis[0][0];
    in.y1 = axis[0][1];
    in.x2 = axis[1][0];
    in.y2 = axis[1][1];
    in.keys[0] = keys[0];
    in.keys[1] = keys[1];
    in.keys[2] = keys[2];
    if (info.machine == COGMASTER_MACHINE_GG) {
        in.start = lr_console(RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_LIGHTGUN_START);
    } else {
        in.pause = lr_console(RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_LIGHTGUN_START);
        in.reset = lr_console(RETRO_DEVICE_ID_JOYPAD_SELECT, RETRO_DEVICE_ID_LIGHTGUN_SELECT);
    }
    if (cogmaster_set_input(inst, &in) != COGMASTER_STATUS_OK && !status_logged) {
        status_logged = 1;
        lr_log("the input call was refused");
    }
}

/* The device a port carries: the option when it names one, else the library's table default,
   which it has already cut back to a pad where the machine cannot take it. libretro cannot refuse
   an option, so a choice this machine cannot take is a pad, with one line in the log. */
static uint32_t lr_choose(unsigned port, const char *key, uint32_t table)
{
    static const char *const names[5] = {"pad", "none", "paddle", "sports", "lphaser"};
    cogmaster_input probe = {0};
    uint32_t choice = table;
    for (uint32_t device = 0u; device < 5u; device++) {
        if (lr_option(key, names[device])) {
            choice = device;
        }
    }
    probe.size = sizeof probe;
    if (port == 0u) {
        probe.port1 = choice;
    } else {
        probe.port2 = choice;
    }
    if (cogmaster_set_input(inst, &probe) == COGMASTER_STATUS_ERR_PROFILE_REJECTED) {
        lr_log("this console cannot take that controller; using a control pad");
        choice = COGMASTER_DEVICE_PAD;
    }
    return choice;
}

/* L7680 prefers soft reset. Frontend Restart reapplies the hand-off on SMS,
   or power-cycles GG; Select is the separate physical Reset pin. */
void retro_reset(void)
{
    stereo = last_eye = 0u;
    lr_cursors();
    if (loaded) {
        (void)cogmaster_reset(inst, info.machine == COGMASTER_MACHINE_GG ? COGMASTER_RESET_POWER
                                                                         : COGMASTER_RESET_SOFT);
    }
}

/* Takes this frame's samples from the library and sends them: one batch call
   when the frontend registered it, else one single-sample call each. A mono
   machine is widened to equal left and right in place, last frame first. The
   library paces the count (801 or 802 frames on NTSC, 965 or 966 on PAL) and
   the adapter keeps no pacing state; it never calls with zero frames. */
static void lr_audio(void)
{
    cogmaster_audio a;
    uint32_t i;

    memset(&a, 0, sizeof a);
    a.size = (uint32_t)sizeof a;
    a.samples = audio_pcm;
    a.capacity = LR_AUDIO_CAPACITY;
    if (cogmaster_get_audio(inst, &a) != COGMASTER_STATUS_OK || a.written == 0u ||
        a.written > LR_AUDIO_CAPACITY) {
        return;
    }
    if (a.channels == 1u) {
        for (i = a.written; i-- > 0u;) {
            int16_t v = audio_pcm[i];
            audio_pcm[2u * i] = v;
            audio_pcm[2u * i + 1u] = v;
        }
    }
    if (audio_batch_cb != NULL) {
        (void)audio_batch_cb(audio_pcm, a.written);
    } else if (audio_cb != NULL) {
        for (i = 0; i < a.written; i++) {
            audio_cb(audio_pcm[2u * i], audio_pcm[2u * i + 1u]);
        }
    }
}

/* The shutter eye of this frame against the last eye seen: a title that alternates it, which is
   what a 3-D title does, sets stereo for the next frames; a title that wrote it once, or never,
   leaves stereo at 0 and its frames go out as they are. */
static void lr_stereo(uint32_t eye)
{
    if (stereo > 0u) {
        stereo--;
    }
    if (eye != COGMASTER_GLASSES_NONE) {
        if (last_eye != 0u && eye != last_eye) {
            stereo = LR_STEREO_FRAMES;
        }
        last_eye = eye;
    }
}

/* The picture to convert and send: the native frame, or while the eyes alternate the held
   picture of the chosen eye or the red-cyan mix. The pictures of both eyes are kept as the frames
   arrive, so the held one is there when the view needs it. */
static const uint16_t *lr_view(uint32_t eye, size_t dots)
{
    if (eye_mem == NULL || eye == COGMASTER_GLASSES_NONE) {
        return native;
    }
    memcpy(eye_pic[eye == COGMASTER_GLASSES_LEFT ? 0 : 1], native, dots * sizeof *native);
    if (stereo == 0u || eye_view == LR_VIEW_ALTERNATE || eye_view == LR_VIEW_OFF) {
        return native;
    }
    if (eye_view == LR_VIEW_ANAGLYPH) {
        cogmaster__eyes_anaglyph(eye_pic[0], eye_pic[1], eye_mix, dots);
        return eye_mix;
    }
    return eye_pic[eye_view == LR_VIEW_LEFT ? 0 : 1];
}

/* L7694: one frame. Input is polled once and not yet read; the frame's audio
   is drained before the video work, even with no callback registered, then the
   crop is converted into the frame buffer and sent with one video call. A
   frame the library refuses to run sends no video or audio. */
void retro_run(void)
{
    cogmaster_frame io;
    cogmaster_run_result result;
    const uint16_t *shown = native;
    uint32_t x, y;
    bool updated = false;

    if (env_cb != NULL && env_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated) {
        lr_presentation();
    }

    if (input_poll_cb != NULL) {
        input_poll_cb();
    }
    if (loaded) {
        uint32_t keys[3];
        /* The keyboard is polled once a frame, outside the per-port loop: a key must reach the
           core whether or not a port carries a joypad. */
        lr_keys(keys);
        lr_input(keys);
    }
    memset(&result, 0, sizeof result);
    result.size = (uint32_t)sizeof result;
    if (!loaded || cogmaster_run_frame(inst, &result) != COGMASTER_STATUS_OK) {
        return;
    }
    lr_stereo(result.glasses);
    lr_audio();
    memset(&io, 0, sizeof io);
    io.size = (uint32_t)sizeof io;
    io.pixels = native;
    io.pitch_bytes = info.max_w * 2u;
    if (info.video_mode == COGMASTER_VIDEO_GG && full_field) {
        io.flags = COGMASTER_FRAME_FULL_FIELD;
    }
    if (cogmaster_get_frame(inst, &io) != COGMASTER_STATUS_OK || io.w > info.max_w ||
        io.h > info.max_h) {
        return;
    }
    /* Completed metadata and pixels belong to the same field. A refusal
       affects frontend presentation, never bounded core delivery. */
    (void)cogmaster_get_info(inst, &info);
    struct retro_game_geometry next = lr_geometry(io.w, io.h);
    if (next.base_width != geometry.base_width || next.base_height != geometry.base_height ||
        next.aspect_ratio != geometry.aspect_ratio) {
        geometry = next;
        if (env_cb != NULL) {
            (void)env_cb(RETRO_ENVIRONMENT_SET_GEOMETRY, &geometry);
        }
    }
    aim_rect.x = io.x;
    aim_rect.y = io.y;
    aim_rect.w = io.w;
    aim_rect.h = io.h;
    shown = lr_view(result.glasses, (size_t)info.max_w * info.max_h);
    for (y = 0; y < io.h; y++) {
        const uint16_t *src = shown + (size_t)y * info.max_w;
        lr_pixel *dst = pixels + (size_t)y * io.w;
        for (x = 0; x < io.w; x++) {
            dst[x] = LR_CONVERT(src[x]);
        }
    }
    /* The crosshair of each Light Phaser that has an aim, drawn into the output buffer only and
       after the conversion above has rewritten every dot of it, so a moved aim leaves no residue.
       The native frame and the eye pictures are never touched, so the library's frame and every
       hash are the same with it on or off. It marks the aim, not the dot the sensor sees lit. */
    for (unsigned port = 0u; crosshair && port < 2u; port++) {
        struct cogmaster__aim_pt pts[COGMASTER_AIM_CROSS_MAX];
        uint32_t n = cogmaster__aim_cross(&aim_rect, phaser_aim[port][0], phaser_aim[port][1], pts);
        for (uint32_t i = 0u; i < n; i++) {
            pixels[(size_t)(pts[i].y - aim_rect.y) * aim_rect.w + (pts[i].x - aim_rect.x)] =
                LR_CONVERT(crosshair_colour);
        }
    }
    if (video_cb != NULL) {
        video_cb(pixels, io.w, io.h, (size_t)io.w * sizeof pixels[0]);
    }
}

/* L7707: the size is cached from the public state call after a successful
   load, so the frontend allocates once. A save writes exactly that many bytes
   and zeroes the rest of the caller's buffer, so two saves compare equal; a
   load reads exactly that many bytes and ignores a longer tail, so a padded
   rewind buffer is not refused. */
size_t retro_serialize_size(void)
{
    return serialize_size;
}

bool retro_serialize(void *data, size_t len)
{
    if (data == NULL || serialize_size == 0u || len < serialize_size) {
        return false;
    }
    if (cogmaster_state_save(inst, data, serialize_size) != COGMASTER_STATUS_OK) {
        return false;
    }
    memset((unsigned char *)data + serialize_size, 0, len - serialize_size);
    return true;
}

bool retro_unserialize(const void *data, size_t len)
{
    /* The frontend's length against the cached size, so the real host's
       save/rewind/run-ahead traffic is observable in the log. Only the two
       integers are printed, never a state byte, a buffer address or a path. */
    if (data != NULL && serialize_size != 0u) {
        char line[96];
        (void)snprintf(line, sizeof line, "unserialize len=%zu size=%zu", len, serialize_size);
        lr_log(line);
    }
    if (data == NULL || serialize_size == 0u || len < serialize_size) {
        return false;
    }
    /* Rollback netplay runs both players' cores over one state, so only the strict load keeps
       them on one behaviour revision (libretro.h, RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT).
       Every other context, and a frontend that does not answer, is a player loading a save,
       which may come from an older release (docs/states.md). */
    int context = RETRO_SAVESTATE_CONTEXT_NORMAL;
    int netplay = env_cb != NULL && env_cb(RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT, &context) &&
                  context == RETRO_SAVESTATE_CONTEXT_ROLLBACK_NETPLAY;
    cogmaster_status st = netplay ? cogmaster_state_load(inst, data, serialize_size)
                                  : cogmaster_state_load_older(inst, data, serialize_size);
    if (st != COGMASTER_STATUS_OK) {
        char line[48];
        (void)snprintf(line, sizeof line, "unserialize refused, status %u", (unsigned)st);
        lr_log(line);
    }
    return st == COGMASTER_STATUS_OK;
}

void retro_cheat_reset(void)
{
    lr_cheat_clear();
}

/* L7779: the frontend owns the index list; the adapter decodes one code and
   rebuilds the instance table. An index outside the bound, an empty code and a
   malformed code are all no-ops on the picture. A refused decode logs only its
   closed token, never the text; the decoder reads at most COGMASTER_CHEAT_TEXT_MAX
   characters, so a hostile string is bounded here too. A well-formed code the
   core refuses on this content is dropped by the rebuild with the shipped fixed
   word `cheat range`, exactly as a refused Game Genie add is, so no new refusal
   word reaches the player and the typed string is never logged. */
void retro_cheat_set(unsigned index, bool enabled, const char *code)
{
    struct cogmaster__cheat_code decoded;
    uint32_t reason;

    if (index >= COGMASTER_CHEAT_MAX) {
        lr_log("cheat index");
        return;
    }
    if (code == NULL || code[0] == '\0') {
        return;
    }
    reason = cogmaster__cheat_decode(code, &decoded);
    if (reason != COGMASTER__CHEAT_OK) {
        lr_log(cogmaster__cheat_token(reason));
        return;
    }
    lr_cheat[index].address = decoded.address;
    lr_cheat[index].data = decoded.data;
    lr_cheat[index].compare = decoded.compare;
    lr_cheat[index].has_compare = decoded.has_compare;
    lr_cheat[index].kind = decoded.kind;
    lr_cheat[index].present = 1u;
    lr_cheat[index].enabled = enabled ? 1u : 0u;
    lr_cheat_rebuild();
}

/* Boots from a BIOS when the player asked for it. The system folder is the only place read and the
   file is chosen by the resolved machine: a Game Gear reads bios.gg, and a Master System picks by
   region and TV among bios_J.sms, bios_E.sms and bios_U.sms (Japan, then PAL, then the export
   file), with no name falling back to another. A Game Gear takes only a 1024-byte image and a
   Master System one of the 8, 128 or 256 KiB sizes; any other refusal logs one line that names the
   file and the size its machine expects, never the folder, and leaves the load on the fast boot: a
   frontend user cannot read an exit code. An SG-1000 or SC-3000 has no BIOS and is refused
   before the folder is read. The image is only handed to the library, which copies it at once;
   nothing here recognises or prints a digest. */
static uint8_t lr_bios_image[COGMASTER_BIOS_READ_CAP];

static void lr_bios(cogmaster_media *media)
{
    int gg = media->machine == COGMASTER_MACHINE_GG;
    const char *name = gg                                        ? "bios.gg"
                       : media->region == COGMASTER_REGION_JAPAN ? "bios_J.sms"
                       : media->tv == COGMASTER_TV_PAL           ? "bios_E.sms"
                                                                 : "bios_U.sms";
    const char *dir = NULL;
    char path[512];
    char line[128];
    size_t n = 0u;
    int rc = COGMASTER_BIOS_READ_ABSENT;

    if (media->machine == COGMASTER_MACHINE_SG1000 || media->machine == COGMASTER_MACHINE_SC3000) {
        lr_log("an SG-1000 or SC-3000 has no BIOS support in this release; using fast boot");
        return;
    }
    if (env_cb != NULL && env_cb(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &dir) && dir != NULL &&
        dir[0] != '\0' && (size_t)snprintf(path, sizeof path, "%s/%s", dir, name) < sizeof path) {
        rc = cogmaster__bios_read(path, lr_bios_image, &n);
    }
    if (rc == COGMASTER_BIOS_READ_OK &&
        (gg ? n == COGMASTER_BIOS_SIZE_GG
            : cogmaster__host_bios_size_ok(n) && n != COGMASTER_BIOS_SIZE_GG)) {
        media->bios = lr_bios_image;
        media->bios_size = n;
        return;
    }
    (void)snprintf(line, sizeof line, "no usable %s (%s) in the system folder; using fast boot",
                   name, gg ? "1024 bytes" : "8192, 131072 or 262144 bytes");
    lr_log(line);
}

/* Applies the machine, Game Gear mode, region/TV and FM options to media. Both a content load
   and a no-content BIOS boot call it, so the two cannot disagree on an option. The machine
   option is applied after the content probe, so a positive guess never overrides it. */
static void lr_apply_profile(cogmaster_media *media)
{
    if (lr_option("cogmaster_machine", "sms2"))
        media->machine = COGMASTER_MACHINE_SMS2;
    if (lr_option("cogmaster_machine", "sms1"))
        media->machine = COGMASTER_MACHINE_SMS1;
    if (lr_option("cogmaster_machine", "gg"))
        media->machine = COGMASTER_MACHINE_GG;
    if (lr_option("cogmaster_machine", "sg1000"))
        media->machine = COGMASTER_MACHINE_SG1000;
    if (lr_option("cogmaster_machine", "sc3000"))
        media->machine = COGMASTER_MACHINE_SC3000;
    if (lr_option("cogmaster_gg_mode", "sms"))
        media->video_mode = COGMASTER_VIDEO_SMS;
    if (lr_option("cogmaster_gg_mode", "gg"))
        media->video_mode = COGMASTER_VIDEO_GG;
    if (lr_option("cogmaster_region", "pal")) {
        media->tv = COGMASTER_TV_PAL;
        media->region = COGMASTER_REGION_EXPORT;
    }
    if (lr_option("cogmaster_region", "ntsc-u")) {
        media->tv = COGMASTER_TV_NTSC;
        media->region = COGMASTER_REGION_EXPORT;
    }
    if (lr_option("cogmaster_region", "ntsc-j")) {
        media->tv = COGMASTER_TV_NTSC;
        media->region = COGMASTER_REGION_JAPAN;
    }
    /* Automatic attaches the FM unit on Japanese content only; Off never does. On forces it
       on a Master System, and on a Game Gear or an SG-1000 family console, which have none,
       stays automatic so the content still loads. */
    if (lr_option("cogmaster_fm", "off"))
        media->fm = COGMASTER_FM_OFF;
    if (lr_option("cogmaster_fm", "on") && media->machine != COGMASTER_MACHINE_GG &&
        media->machine != COGMASTER_MACHINE_SG1000 && media->machine != COGMASTER_MACHINE_SC3000)
        media->fm = COGMASTER_FM_ON;
}

/* The names the catalog uses for COGMASTER_BOARD_*, copied from runner/probe.c's
   cogmaster__board_name so the adapter's doubtful-scan sentence matches the runner's byte for
   byte. 0 and anything out of range read unsupported. */
static const char *lr_board_name(uint32_t board)
{
    static const char *const names[] = {"unsupported", "none",      "sega",          "codemasters",
                                        "korean",      "korean_nb", "hicom",         "zemina",
                                        "nemesis",     "hes_4pak",  "sega_eeprom",   "megacart",
                                        "janggun",     "seojin",    "korean_188in1", "multicart",
                                        "cardcatcher", "level3",    "music_editor",  "terebi"};
    return names[board < sizeof names / sizeof names[0] ? board : 0u];
}

/* The boards the load line names, each with its cartridge RAM in bytes. A board with no row is
   not named, so the line stays one table lookup and the nine boards share one call site. */
static const struct {
    uint32_t board;
    uint32_t ram;
} lr_named_boards[] = {
    {COGMASTER_BOARD_MEGACART, 32768u}, {COGMASTER_BOARD_MULTICART, 32768u},
    {COGMASTER_BOARD_BASIC_L3, 32768u}, {COGMASTER_BOARD_MUSIC_EDITOR, 8192u},
    {COGMASTER_BOARD_CARDCATCHER, 0u},  {COGMASTER_BOARD_TEREBI, 0u},
    {COGMASTER_BOARD_JANGGUN, 0u},      {COGMASTER_BOARD_SEOJIN, 0u},
    {COGMASTER_BOARD_KOREAN_188, 0u},
};

/* Fills *ram from the table above and returns true for a board the load line names; returns
   false, leaving *ram untouched, for any other board. */
static int lr_board_ram(uint32_t board, uint32_t *ram)
{
    for (size_t i = 0; i < sizeof lr_named_boards / sizeof lr_named_boards[0]; i++) {
        if (lr_named_boards[i].board == board) {
            *ram = lr_named_boards[i].ram;
            return 1;
        }
    }
    return 0;
}

/* Names a refused load in the runner's own words (runner/main.c load_status), so a frontend and
   the runner cannot describe the same refusal differently. Prints the status, the image size, the
   probe's unsupported_reason or, for a doubtful scan, the runner's scan sentence: never a path,
   digest or image byte. */
static void lr_refusal(cogmaster_status st, const uint8_t *image, size_t size, uint32_t machine)
{
    char line[256];
    switch (st) {
    case COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE:
        (void)snprintf(line, sizeof line,
                       "unsupported: an image of %lu bytes; the body after any 512-byte copier "
                       "header must be 1024 bytes to 4 MiB, where an exact 2 MiB body is the MkII "
                       "Multicart and an exact 4 MiB body is the Megacart",
                       (unsigned long)size);
        lr_log(line);
        return;
    case COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD: {
        cogmaster_cart_info cart = {0};
        cart.size = (uint32_t)sizeof cart;
        if (image != NULL) {
            (void)cogmaster_probe(image, size, &cart);
        }
        if (cart.unsupported_reason[0] != '\0') {
            (void)snprintf(line, sizeof line, "unsupported: board %s", cart.unsupported_reason);
        } else if (cart.board_candidate != 0u) {
            /* The runner's third board sentence (runner/probe.c cogmaster__refusal_board): a
               doubtful image never plays, and both hosts name the board the scan pointed at. */
            const char *name = lr_board_name(cart.board_candidate);
            (void)snprintf(line, sizeof line,
                           "unsupported: the board scan is not sure about %s (sega %lu, %s %lu, "
                           "runner-up %lu)",
                           name, (unsigned long)cart.scan_sega, name,
                           (unsigned long)cart.scan_candidate, (unsigned long)cart.scan_runner_up);
        } else {
            (void)snprintf(line, sizeof line, "unsupported: the cartridge's board");
        }
        lr_log(line);
        return;
    }
    case COGMASTER_STATUS_ERR_PROFILE_REJECTED: {
        cogmaster_cart_info cart = {0};
        cart.size = (uint32_t)sizeof cart;
        uint32_t survivor = 0u;
        if (image != NULL && machine != COGMASTER_MACHINE_SC3000 &&
            cogmaster_probe(image, size, &cart) == COGMASTER_STATUS_OK)
            survivor = cart.board;
        if (survivor == COGMASTER_BOARD_MEGACART || survivor == COGMASTER_BOARD_MULTICART) {
            (void)snprintf(line, sizeof line, "unsupported: the %s is accepted on the SC-3000 only",
                           survivor == COGMASTER_BOARD_MEGACART ? "Megacart" : "Multicart");
        } else {
            (void)snprintf(line, sizeof line,
                           "unsupported: no such console was made for this machine, region and FM "
                           "setting");
        }
        lr_log(line);
        return;
    }
    default:
        (void)snprintf(line, sizeof line, "cogmaster_load failed with status %lu",
                       (unsigned long)st);
        lr_log(line);
        return;
    }
}

/* L7761. A NULL game loads the test card; content uses game.data and size.
   XRGB8888, or RGB565 in the test build, is requested here (L865);
   the default 0RGB1555 is deprecated. The frame buffers are allocated once,
   here, at the largest field. */
bool retro_load_game(const struct retro_game_info *game)
{
    enum retro_pixel_format format = LR_PIXEL_FORMAT;
    cogmaster_media media;
    size_t dots;
    int had;
    int boot_bios;
    uint32_t board = 0u;

    /* The leading unload cleans the previous game and clears the cheat mirror,
       so record here whether a code is about to be dropped. The word is logged
       only on a failure return: a refused load costs the player a code, while a
       successful load replaces it silently like any other per-game state. The
       guard reads this captured flag, never the mirror, because the leading
       unload has already emptied it. */
    had = lr_cheat_any();
    lr_unload();
    if (inst == NULL || (game != NULL && (game->data == NULL || game->size == 0u))) {
        if (had) {
            lr_log("cheat clear");
        }
        return false;
    }
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.machine = game == NULL ? LR_NO_CONTENT_MACHINE : COGMASTER_MACHINE_AUTO;
    boot_bios = lr_option("cogmaster_boot", "bios");
    if (game != NULL) {
        cogmaster_cart_info cart = {0};
        cart.size = sizeof cart;
        cogmaster_status probe_status = cogmaster_probe(game->data, game->size, &cart);
        if (probe_status != COGMASTER_STATUS_OK) {
            /* A refused probe names its refusal in the runner's own words and never a board: the
               board line below runs only on a successful load. */
            lr_refusal(probe_status, game->data, game->size, media.machine);
            if (had) {
                lr_log("cheat clear");
            }
            return false;
        }
        board = cart.board;
        media.machine = cart.machine_guess;
        media.region = cart.region_guess;
        /* A .sg or .sc content name selects the SG-1000 when the probe and the
           header named no machine; a positive guess wins, as in the runner. */
        if (media.machine == COGMASTER_MACHINE_AUTO &&
            (lr_has_extension(game->path, ".sg") || lr_has_extension(game->path, ".sc")))
            media.machine = COGMASTER_MACHINE_SG1000;
        lr_apply_profile(&media);
        media.image = game->data;
        media.image_size = game->size;
        if (boot_bios)
            lr_bios(&media);
    } else if (boot_bios) {
        /* With no content the boot option chooses the BIOS alone. The machine, region, TV, video
           mode and FM options resolve the profile and the file name before lr_bios reads it,
           exactly as they do for content. A refusal (an SG-1000, an absent, short or wrongly
           sized file) logs one line and leaves media.bios NULL, so the ordinary no-content load
           draws the test card. */
        lr_apply_profile(&media);
        lr_bios(&media);
        /* A refused BIOS leaves the ordinary test card; its machine option still picks which
           test card. The retry below drops a region, TV, video mode or FM the library refuses
           on that machine, so the refusal never fails the load. */
    }
    info.size = (uint32_t)sizeof info;
    cogmaster_status st = cogmaster_load(inst, &media);
    if (st == COGMASTER_STATUS_ERR_PROFILE_REJECTED && game == NULL) {
        /* A no-content load never fails on a profile the machine cannot take: PAL is refused on
           a Game Gear or SG-1000, and a Game Gear video mode on a Master System. The region, TV,
           video mode and FM return to automatic and the machine option keeps its test card or
           its BIOS boot, which then runs in the machine's own video mode. The gate is "no
           content", not "the BIOS was refused", because a loaded BIOS meets the same refusal;
           a content load keeps the refusal. */
        media.region = COGMASTER_REGION_AUTO;
        media.tv = COGMASTER_TV_AUTO;
        media.video_mode = COGMASTER_VIDEO_AUTO;
        media.fm = COGMASTER_FM_AUTO;
        st = cogmaster_load(inst, &media);
    }
    if (st != COGMASTER_STATUS_OK || cogmaster_get_info(inst, &info) != COGMASTER_STATUS_OK ||
        info.fps_num == 0u) {
        lr_unload();
        lr_refusal(st, game != NULL ? game->data : NULL, game != NULL ? game->size : 0u,
                   media.machine);
        if (had) {
            lr_log("cheat clear");
        }
        return false;
    }
    /* The frontend calls retro_serialize_size once and allocates once, so the
       size is cached from the public call after a successful load and returned
       unchanged until unload. */
    serialize_size = cogmaster_state_size(inst);
    if (serialize_size == 0u) {
        lr_unload();
        if (had) {
            lr_log("cheat clear");
        }
        return false;
    }
    if (env_cb == NULL || !env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
        lr_unload();
        if (had) {
            lr_log("cheat clear");
        }
        return false;
    }
    (void)env_cb(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO, lr_ports);
    (void)env_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, lr_inputs);
    dots = (size_t)info.max_w * info.max_h;
    /* Zeroed: a frame fills only its crop, and the eye copy and mix read all the dots. */
    native = (uint16_t *)calloc(dots, sizeof *native);
    pixels = (lr_pixel *)malloc(dots * sizeof *pixels);
    if (native == NULL || pixels == NULL) {
        lr_unload();
        if (had) {
            lr_log("cheat clear");
        }
        return false;
    }
    /* A failed allocation costs the 3-D views only: every frame then goes out as it is. */
    eye_mem = (uint16_t *)malloc(3u * dots * sizeof *eye_mem);
    if (eye_mem == NULL) {
        lr_log("no memory for the 3-D views; frames go out as they are");
    } else {
        eye_pic[0] = eye_mem;
        eye_pic[1] = eye_mem + dots;
        eye_mix = eye_mem + 2u * dots;
    }
    port_device[0] = lr_choose(0u, "cogmaster_port1", info.default_port1);
    port_device[1] = lr_choose(1u, "cogmaster_port2", info.default_port2);
    aim_rect.w = info.crop_w;
    aim_rect.h = info.crop_h;
    /* The libretro API exposes no board field, so the adapter reports it in its
       one-line load style. The line names only the board and its RAM, never a
       path, digest or image byte. It sits after every refusal return and before
       `loaded`: a refused load names its refusal and never a board. */
    {
        uint32_t ram;
        if (lr_board_ram(board, &ram)) {
            char line[48];
            (void)snprintf(line, sizeof line, "board %s ram %lu", lr_board_name(board),
                           (unsigned long)ram);
            lr_log(line);
        }
    }
    loaded = 1;
    lr_presentation();
    geometry = lr_geometry(
        info.video_mode == COGMASTER_VIDEO_GG && full_field ? info.field_w : info.crop_w,
        info.video_mode == COGMASTER_VIDEO_GG && full_field ? info.field_h : info.crop_h);
    return true;
}

bool retro_load_game_special(unsigned game_type, const struct retro_game_info *game,
                             size_t num_info)
{
    (void)game_type;
    (void)game;
    (void)num_info;
    return false;
}

/* L7798: the frame buffers go with the game; the instance stays. */
void retro_unload_game(void)
{
    lr_unload();
}

/* L7812: the test card runs at the NTSC rate. */
unsigned retro_get_region(void)
{
    return loaded && info.tv == COGMASTER_TV_PAL ? RETRO_REGION_PAL : RETRO_REGION_NTSC;
}

/* L7826: only the classified persistent span is SAVE_RAM. Its lifetime
   follows load/unload, not mapper enable; the frontend owns file I/O. */
static cogmaster_battery lr_battery(unsigned id)
{
    cogmaster_battery b = {0};
    b.size = sizeof b;
    if (loaded && id == RETRO_MEMORY_SAVE_RAM)
        (void)cogmaster_get_battery(inst, &b);
    return b;
}

/* L7826: the writable RAM the CPU sees at $C000-$FFFF: 8 KiB on the Master
   System and Game Gear, 1 KiB on the SG-1000, or the 8 KiB cartridge RAM on an
   SG-1000 Dahjee B board, which replaces that window. `cogmaster_get_system_ram`
   returns a stable pointer (the inline array, or the board's buffer), so its
   address is stable across a state load and both resets. It is fetched on every
   call and never cached: an achievements host may hold the pointer across
   frames, and an unload or reload must not leave it with a stale address. The
   adapter's `loaded` is not the accessor's: `lr_unload` forgets the frontend game
   without unloading the core instance, so the accessor still reports its RAM and
   this flag must gate the export. The outputs stay NULL/0 unless the adapter has
   a game and the accessor returns OK; the accessor also zeroes them on its own
   refusals. */
static int lr_system_ram(uint8_t **data, size_t *length)
{
    *data = NULL;
    *length = 0u;
    if (!loaded || cogmaster_get_system_ram(inst, data, length) != COGMASTER_STATUS_OK) {
        *data = NULL;
        *length = 0u;
        return 0;
    }
    return 1;
}

void *retro_get_memory_data(unsigned id)
{
    if (id == RETRO_MEMORY_SYSTEM_RAM) {
        uint8_t *data = NULL;
        size_t length = 0u;
        return lr_system_ram(&data, &length) ? data : NULL;
    }
    return lr_battery(id).data;
}

size_t retro_get_memory_size(unsigned id)
{
    if (id == RETRO_MEMORY_SYSTEM_RAM) {
        uint8_t *data = NULL;
        size_t length = 0u;
        return lr_system_ram(&data, &length) ? length : 0u;
    }
    return lr_battery(id).length;
}
