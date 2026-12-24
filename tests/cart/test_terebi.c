/* The SG-1000 Terebi Oekaki drawing tablet: a headerless 8 KiB body carrying "annakmn" at $13B3
   probes as board 19 on the SG-1000. A $6000 write with bit 0 clear latches the Y sample
   (y - 1 clamped to 0..191, then + $20) and with bit 0 set latches the X sample (x - 1 clamped to
   4..251); $8000 reads the pen port only (0 touching, 1 up) with no BUSY bit 7; $A000 reads the
   latched sample unconditionally, even with the pen up, and a $A000 write is a no-op. The 16 KiB
   page mirrors $0000-$3FFF at $4000-$7FFF, so an 8 KiB body reads the same byte at $4000 and $FF
   at $6000. The latch lives in mapper.ctrl and survives a save at the SG-1000 base size. Run as
   cogmaster-test-terebi <case>. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"
#include "../core/state_size.h"

#define BODY 8192u
#define SIG 0x13B3u
#define SIG_LEN 7u
#define PEN 0x10u /* p1 bit 4, the Light Phaser's trigger, reused as the pen */

static uint8_t image[BODY];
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

/* A headerless 8 KiB body whose first byte is the program's di and whose $13B3 carries the seven
   signature bytes. No other byte identifies a board, so the signature is the only route. */
static void make_image(void)
{
    memset(image, 0xFF, BODY);
    image[0x0000u] = 0xF3u;
    memcpy(image + SIG, "annakmn", SIG_LEN);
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

static uint32_t peek(cogmaster *m, uint16_t addr)
{
    return cogmaster_peek(m, COGMASTER_SPACE_BUS, addr);
}

/* Stores one frame's input through the public call and advances the frame snapshot, so the board
   reads it. A Light Phaser port keeps its absolute aim; a device other than the phaser would drop
   it.
 */
static void set_pen(cogmaster *m, uint32_t pen, int32_t x, int32_t y)
{
    cogmaster_input in;
    memset(&in, 0, sizeof in);
    in.size = (uint32_t)sizeof in;
    in.port1 = COGMASTER_DEVICE_LIGHT_PHASER;
    in.p1 = pen ? PEN : 0u;
    in.x1 = x;
    in.y1 = y;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    /* The frame boundary's two steps: the ports frame consumes motion, then the pending record is
       latched whole into the snapshot the board reads. */
    cogmaster__ports_frame(m);
    m->input = m->pending_input;
}

static cogmaster *load_terebi(void)
{
    cogmaster *m = make_instance();
    if (m == NULL)
        return NULL;
    cogmaster_media media = image_media(image, BODY, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* The board's map: the signature decides the board and the machine, the 16 KiB page mirrors
   $0000-$3FFF at $4000-$7FFF with the $FF fill at $6000, and the three ports answer as MAME's code
   does. */
static void test_map(void)
{
    cogmaster_cart_info info;
    memset(&info, 0, sizeof info);
    info.size = (uint32_t)sizeof info;
    CHECK_EQ_U64(cogmaster_probe(image, BODY, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.board, COGMASTER_BOARD_TEREBI);
    CHECK_EQ_U64(info.board_source, COGMASTER_BOARD_SOURCE_DEFAULT);
    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);
    CHECK_EQ_U64(info.persistent_size, 0u);

    cogmaster *m = load_terebi();
    if (m == NULL)
        return;
    cogmaster_info got;
    memset(&got, 0, sizeof got);
    got.size = (uint32_t)sizeof got;
    CHECK_EQ_U64(cogmaster_get_info(m, &got), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(got.machine, COGMASTER_MACHINE_SG1000);
    CHECK_EQ_U64(m->cart.ram_size, 0u);
    CHECK_EQ_U64(m->cart.pages, 1u);
    /* The ROM window and its 16 KiB page mirror. */
    CHECK_EQ_U64(peek(m, 0x0000u), 0xF3u);
    CHECK_EQ_U64(peek(m, 0x4000u), 0xF3u);
    CHECK_EQ_U64(peek(m, 0x6000u), 0xFFu); /* the $FF fill of the rounded second 8 KiB */

    /* The pen port: 0 while touching (p1 bit 4 set), 1 up, and bit 7 always 0. */
    set_pen(m, 1u, 100, 50);
    CHECK_EQ_U64(peek(m, 0x8000u), 0u);
    set_pen(m, 0u, 0, 0);
    CHECK_EQ_U64(peek(m, 0x8000u), 1u);
    CHECK((peek(m, 0x8000u) & 0x80u) == 0u);

    /* The axis latch: $6000 with bit 0 clear latches the Y sample, with bit 0 set the X sample. */
    set_pen(m, 1u, 100, 50);
    cogmaster__bus_write(m, 0x6000u, 0x00u);
    CHECK_EQ_U64(m->mapper.ctrl, 0x51u); /* 50 - 1 + $20 */
    CHECK_EQ_U64(peek(m, 0xA000u), 0x51u);
    cogmaster__bus_write(m, 0x6000u, 0x01u);
    CHECK_EQ_U64(m->mapper.ctrl, 99u); /* 100 - 1 */
    CHECK_EQ_U64(peek(m, 0xA000u), 99u);

    /* $A000 is the latched sample unconditionally, even with the pen up; a write changes nothing.
     */
    set_pen(m, 0u, 0, 0);
    CHECK_EQ_U64(peek(m, 0xA000u), 99u);
    cogmaster__bus_write(m, 0xA000u, 0x00u);
    CHECK_EQ_U64(peek(m, 0xA000u), 99u);

    /* The clamps: X 1 -> 4 and 256 -> 251; Y 0 -> $20, 191 -> $DE and 192 -> $DF. */
    set_pen(m, 1u, 1, 50);
    cogmaster__bus_write(m, 0x6000u, 0x01u);
    CHECK_EQ_U64(peek(m, 0xA000u), 4u);
    set_pen(m, 1u, 256, 50);
    cogmaster__bus_write(m, 0x6000u, 0x01u);
    CHECK_EQ_U64(peek(m, 0xA000u), 251u);
    set_pen(m, 1u, 100, 0);
    cogmaster__bus_write(m, 0x6000u, 0x00u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0x20u);
    set_pen(m, 1u, 100, 191);
    cogmaster__bus_write(m, 0x6000u, 0x00u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0xDEu);
    set_pen(m, 1u, 100, 192);
    cogmaster__bus_write(m, 0x6000u, 0x00u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0xDFu);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

/* The latch is one byte in mapper.ctrl: a power reset clears it, and a save and a load round-trip
   it beside the console's work RAM. */
static void test_latch(void)
{
    cogmaster *m = load_terebi();
    if (m == NULL)
        return;
    set_pen(m, 1u, 100, 50);
    cogmaster__bus_write(m, 0x6000u, 0x01u);
    CHECK_EQ_U64(m->mapper.ctrl, 99u);
    /* A power reset clears the latched sample, as MAME's device_reset clears m_tvdraw_data. */
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 0u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0u);

    /* A save and a load carry the latch and the work RAM. */
    size_t size = cogmaster_state_size(m);
    CHECK_EQ_U64(size, STATE_TEREBI_SG1000_SIZE);
    static uint8_t state[STATE_TEREBI_SG1000_SIZE];
    if (size > sizeof state) {
        CHECK(size <= sizeof state);
        cogmaster_destroy(m);
        return;
    }
    set_pen(m, 1u, 100, 50);
    cogmaster__bus_write(m, 0x6000u, 0x00u); /* latch the Y sample, $51 */
    cogmaster__bus_write(m, 0xC000u, 0x5Au);
    CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(state[8], 20u);
    CHECK_EQ_U64(state[9], 0u);
    set_pen(m, 1u, 256, 50);
    cogmaster__bus_write(m, 0x6000u, 0x01u); /* latch the X sample, $FB */
    cogmaster__bus_write(m, 0xC000u, 0x11u);
    CHECK_EQ_U64(cogmaster_state_load(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 0x51u);
    CHECK_EQ_U64(peek(m, 0xA000u), 0x51u);
    CHECK_EQ_U64(peek(m, 0xC000u), 0x5Au);

    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

/* The state is the SG-1000 base, because the board maps no RAM and keeps its one-byte latch in the
   byte mapper.ctrl already saves; the format does not move. */
static void test_state(void)
{
    cogmaster *m = load_terebi();
    if (m == NULL)
        return;
    size_t size = cogmaster_state_size(m);
    CHECK_EQ_U64(size, STATE_TEREBI_SG1000_SIZE);
    static uint8_t state[STATE_TEREBI_SG1000_SIZE];
    if (size > sizeof state) {
        CHECK(size <= sizeof state);
        cogmaster_destroy(m);
        return;
    }
    set_pen(m, 1u, 100, 50);
    cogmaster__bus_write(m, 0x6000u, 0x01u);
    CHECK_EQ_U64(cogmaster_state_save(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(state[8], 20u);
    CHECK_EQ_U64(state[9], 0u);
    m->mapper.ctrl = 0u;
    CHECK_EQ_U64(cogmaster_state_load(m, state, size), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->mapper.ctrl, 99u);
    cogmaster_destroy(m);
    CHECK_EQ_U64(allocs, frees);
}

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"map", test_map},
    {"latch", test_latch},
    {"state", test_state},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-terebi <case>\n");
        return 2;
    }
    make_image();
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "unknown case %s\n", argv[1]);
    return 2;
}
