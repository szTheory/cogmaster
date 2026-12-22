/* The SG-1000 family memory map, the RAM-window boards and TMS9918A port decode through the bus,
   read through src/internal.h: cogmaster-test-sg-bus <case>. The 8 KiB Master System and Game Gear
   mirror and port decode are pinned by the bus, VDP and I/O tests, so this binary covers only the
   SG-1000 family profiles (the 1 KiB SG-1000 and the 2 KiB SC-3000) and the SG-1000 board windows. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "../check.h"

#define IMAGE_SIZE 1024u
#define SC_IMAGE_SIZE 2048u
#define BOARD_IMAGE_SIZE 32768u
#define STATE_BUF_SIZE 393216u

static uint8_t image[IMAGE_SIZE];
static uint8_t sc_image[SC_IMAGE_SIZE];
static uint8_t board_image[BOARD_IMAGE_SIZE];
static uint8_t state_buf[STATE_BUF_SIZE];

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

/* A new, unloaded SG-1000 profile. */
static cogmaster *make_sg(void)
{
    cogmaster_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.size = (uint32_t)sizeof cfg;
    cfg.allocator.alloc = test_alloc;
    cfg.allocator.free = test_free;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    if (m == NULL) {
        exit(1);
    }
    return m;
}

/* An SG-1000 media record over the image bytes img, size in length. */
static cogmaster_media sg_media(const uint8_t *img, size_t size)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img;
    media.image_size = size;
    media.machine = COGMASTER_MACHINE_SG1000;
    return media;
}

/* A new SG-1000 instance running the image bytes img, size in length. */
static cogmaster *load_sg_image(const uint8_t *img, size_t size)
{
    cogmaster *m = make_sg();
    cogmaster_media media = sg_media(img, size);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* A new SG-1000 instance running a 1 KiB HALT image. */
static cogmaster *load_sg(void)
{
    memset(image, 0, sizeof image);
    image[0] = 0x76u;
    return load_sg_image(image, sizeof image);
}

/* An SC-3000 media record over the image bytes img, size in length. */
static cogmaster_media sc_media(const uint8_t *img, size_t size)
{
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = img;
    media.image_size = size;
    media.machine = COGMASTER_MACHINE_SC3000;
    return media;
}

/* A new SC-3000 instance running the image bytes img, size in length. */
static cogmaster *load_sc_image(const uint8_t *img, size_t size)
{
    cogmaster *m = make_sg();
    cogmaster_media media = sc_media(img, size);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

/* $C000-$FFFF is 1 KiB of RAM mirrored: $C000, $C400 and $FC00 alias, and
   $FFF8-$FFFF reaches no mapper or 3-D glasses register and no $3E latch. */
static void test_sg_ram(void)
{
    cogmaster *m = load_sg();
    CHECK_EQ_U64(m->ram_length, 1024u);
    CHECK_EQ_HEX(m->ram_mask, 0x3FFu);

    cogmaster__bus_write(m, 0xC000u, 0x5Au);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x5A);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x5A);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xFC00u), 0x5A);

    cogmaster__bus_write(m, 0xC400u, 0xA5u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0xA5);

    /* $FFF8: the byte lands in RAM, but nothing notes the 3-D glasses eye. */
    cogmaster__bus_write(m, 0xFFF8u, 0x01u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC3F8u), 0x01);
    CHECK_EQ_U64(m->io.glasses, COGMASTER_GLASSES_NONE);
    /* $FFFC: a mapper address on a Master System; on SG it is only RAM. */
    cogmaster__bus_write(m, 0xFFFCu, 0x7Fu);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xFFFCu), 0x7F);
    CHECK_EQ_U64(m->io.glasses, COGMASTER_GLASSES_NONE);

    /* $3E is not decoded: a write changes neither the control byte nor the
       derived slow flag. */
    cogmaster__bus_out(m, 0x3Eu, 0x30u);
    CHECK_EQ_U64(m->mem_slow, 0u);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xABu);

    /* The host accessor exposes the same 1 KiB the CPU sees: a write through it
       lands at $C000 and mirrors to $C400. */
    uint8_t *host = NULL;
    size_t host_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &host, &host_len), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(host_len, 1024u);
    if (host != NULL && host_len == 1024u) {
        host[0] = 0x6Du;
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x6D);
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x6D);
    }
    cogmaster_destroy(m);
}

/* The TMS9918A answers $80-$BF with A0 selecting data/control; $40/$41 and
   $3E/$3F are absent and open bus is $FF; $DC-$DF answer the controllers and
   $40-$7F reach the PSG. */
static void test_sg_ports(void)
{
    cogmaster *m = load_sg();

    /* $BF is control: a register write sequence sets R7. */
    cogmaster__bus_out(m, 0xBFu, 0x05u);
    cogmaster__bus_out(m, 0xBFu, 0x87u);
    CHECK_EQ_HEX(m->vdp.reg[7], 0x05);
    /* $BE is data: after a VRAM-write address setup the byte lands in VRAM. */
    cogmaster__bus_out(m, 0xBFu, 0x00u);
    cogmaster__bus_out(m, 0xBFu, 0x40u);
    cogmaster__bus_out(m, 0xBEu, 0x42u);
    CHECK_EQ_HEX(m->vdp.vram[0], 0x42);

    /* $40/$41 are not the beam counters and $3E/$3F are absent: all open bus. */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x40u), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x41u), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x3Eu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x3Fu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x10u), 0xFF);

    /* $DC-$DF answer the two controller ports and count as an input read,
       not as open bus. */
    uint32_t open_before = m->counters.open_bus_reads;
    static const uint16_t pad_ports[] = {0xDCu, 0xDDu, 0xDEu, 0xDFu};
    for (size_t i = 0; i < sizeof pad_ports / sizeof pad_ports[0]; i++) {
        m->input_read = 0u;
        (void)cogmaster__bus_in(m, pad_ports[i]);
        CHECK_EQ_U64(m->input_read, 1u);
    }
    CHECK_EQ_U64(m->counters.open_bus_reads, open_before);

    /* $40-$7F reach the SN76489: a latch byte sets the latch and the tone
       period, and a data byte on $40 changes the period again. */
    cogmaster__bus_out(m, 0x7Fu, 0x8Au);
    CHECK_EQ_U64(m->psg.latch, 0u);
    CHECK_EQ_HEX(m->psg.period[0], 0x00Au);
    cogmaster__bus_out(m, 0x40u, 0x05u);
    CHECK_EQ_HEX(m->psg.period[0], 0x05Au);

    cogmaster_destroy(m);
}

/* A headerless 32 KiB image with The Castle's documented signature loads as sg on the ROM-only
   board: the board's 8 KiB window answers $8000-$9FFF, and $A000 stays the ROM-only fill, so a
   window write never reaches the image. An image without the signature maps no RAM. */
static void test_sg_board(void)
{
    memset(board_image, 0, sizeof board_image);
    board_image[0] = 0x76u;
    memcpy(board_image + 0x1CC3u, "ASCII 1986", 10u);
    cogmaster *m = load_sg_image(board_image, sizeof board_image);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_CASTLE);
    CHECK_EQ_U64(m->cart.ram_size, 8192u);

    cogmaster__bus_write(m, 0x8000u, 0x5Au);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 0x5A);
    cogmaster__bus_write(m, 0x9FFFu, 0xA5u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000u), 0x5A);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x9FFFu), 0xA5);

    /* $A000 is past the 32 KiB image and outside the window: the ROM-only fill. */
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xA000u), 0xFF);
    cogmaster_destroy(m);

    /* The same image without the signature gets no window and no cartridge RAM. */
    memset(board_image + 0x1CC3u, 0, 10u);
    m = load_sg_image(board_image, sizeof board_image);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_NONE);
    CHECK_EQ_U64(m->cart.ram_size, 0u);
    cogmaster_destroy(m);
}

/* A 32 KiB body carrying the Codemasters header at $7FE0: two 16 KiB pages, a
   BCD year of 93, a complementary checksum word pair and $7FEF zero. The body
   is $FF, so a ROM read is distinguishable from an open-bus value. */
static void make_codemasters_image(void)
{
    memset(board_image, 0xFF, sizeof board_image);
    board_image[0x7FE0] = 2u;
    board_image[0x7FE3] = 0x93u;
    memset(board_image + 0x7FE6, 0, 4u);
    board_image[0x7FEF] = 0u;
}

/* A Codemasters-header image on an SG-1000-family profile keeps no cartridge
   RAM: the family's board RAM is the RAM window, and the window here is none.
   A $4000 write that enables the $A000 window must therefore leave the read to
   the ROM bank and drop the $A000 write, never index the NULL buffer. */
static void test_sg_codemasters(void)
{
    make_codemasters_image();
    for (uint32_t sc = 0u; sc < 2u; sc++) {
        cogmaster *m = sc != 0u ? load_sc_image(board_image, sizeof board_image)
                                : load_sg_image(board_image, sizeof board_image);
        CHECK_EQ_U64(m->cart.board, COGMASTER__BOARD_CODEMASTERS);
        CHECK_EQ_U64(m->cart.ram_size, 0u);
        cogmaster__bus_write(m, 0x4000u, 0x80u);
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xA000u), 0xFF);
        cogmaster__bus_write(m, 0xA000u, 0x5Au);
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xA000u), 0xFF);
        cogmaster_destroy(m);
    }
}

/* count LD (nn),A stores beginning at $0100 with target nn, at instruction boundaries. */
static void put_stores_n(uint16_t target, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        board_image[0x100u + 3u * i] = 0x32u;
        board_image[0x101u + 3u * i] = (uint8_t)(target & 0xFFu);
        board_image[0x102u + 3u * i] = (uint8_t)(target >> 8);
    }
}

/* The eleven stores the Dahjee A probe needs. */
static void put_stores(uint16_t target)
{
    put_stores_n(target, 11u);
}

/* A 32 KiB image with eleven stores into $2000-$3FFF and that span reading all $FF loads as
   Dahjee A: its 8 KiB window answers $2000-$3FFF, and $C000-$FFFF stays the machine's 1 KiB
   work-RAM mirror. */
static void test_sg_dahjee_a(void)
{
    memset(board_image, 0, sizeof board_image);
    board_image[0] = 0x76u;
    put_stores(0x2000u);
    memset(board_image + 0x2000u, 0xFF, 0x2000u);
    cogmaster *m = load_sg_image(board_image, sizeof board_image);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_DAHJEE_A);
    CHECK_EQ_U64(m->cart.ram_size, 8192u);

    cogmaster__bus_write(m, 0x2000u, 0x11u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0x11);
    cogmaster__bus_write(m, 0x3FFFu, 0x22u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x3FFFu), 0x22);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0x11);

    /* $C000-$FFFF is the machine's 1 KiB mirror, not the board. */
    cogmaster__bus_write(m, 0xC000u, 0x33u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x33);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x33);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0x11);
    /* The accessor still reports that 1 KiB machine mirror, not the $2000 window. */
    uint8_t *host = NULL;
    size_t host_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &host, &host_len), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(host_len, 1024u);
    if (host != NULL && host_len == 1024u) {
        host[0] = 0x77u;
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x77);
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0x11);
    }
    cogmaster_destroy(m);
}

/* A 32 KiB image with 64 stores into $D000-$F000 loads as Dahjee B: its 8 KiB window covers
   $C000-$FFFF and replaces the machine's 1 KiB mirror, so separate 8 KiB offsets hold separately
   and the top of the span answers. */
static void test_sg_dahjee_b(void)
{
    memset(board_image, 0, sizeof board_image);
    board_image[0] = 0x76u;
    put_stores_n(0xD000u, 64u);
    cogmaster *m = load_sg_image(board_image, sizeof board_image);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_DAHJEE_B);
    CHECK_EQ_U64(m->cart.ram_size, 8192u);

    cogmaster__bus_write(m, 0xC000u, 0x33u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x33);
    /* A 1 KiB machine mirror would alias $C400 onto $C000; the board's 8 KiB buffer does not. */
    cogmaster__bus_write(m, 0xC400u, 0x44u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x44);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x33);
    cogmaster__bus_write(m, 0xFFFFu, 0x55u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xFFFFu), 0x55);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x44);

    /* The host accessor must expose the board's 8 KiB window, the RAM the CPU
       actually sees: a write through it shows at $C000 and at $FFFF, and the
       mirror the 1 KiB machine RAM would have made does not apply. */
    uint8_t *host = NULL;
    size_t host_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &host, &host_len), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(host_len, 8192u);
    if (host != NULL && host_len == 8192u) {
        CHECK_EQ_HEX(host[0x1FFFu], 0x55);
        host[0] = 0x66u;
        host[0x400] = 0x77u;
        host[0x1FFFu] = 0x99u;
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x66);
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x77);
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xFFFFu), 0x99);
    }
    cogmaster_destroy(m);
}

/* Two documented SG-1000 signatures at once are refused before anything is allocated; the same
   stores without the Castle signature load as Dahjee A. The board RAM then round-trips through
   the public state API: a saved state restores a byte overwritten after the save. */
static void test_sg_tie(void)
{
    memset(board_image, 0, sizeof board_image);
    board_image[0] = 0x76u;
    put_stores(0x2000u);
    memset(board_image + 0x2000u, 0xFF, 0x2000u);
    memcpy(board_image + 0x1CC3u, "ASCII 1986", 10u);

    cogmaster *m = make_sg();
    cogmaster_media media = sg_media(board_image, sizeof board_image);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);

    /* The control, with the same stores and fill but no Castle signature, loads as Dahjee A. */
    memset(board_image + 0x1CC3u, 0, 10u);
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_DAHJEE_A);

    cogmaster__bus_write(m, 0x2000u, 0x5Au);
    size_t size = cogmaster_state_size(m);
    CHECK(size > 0u && size <= sizeof state_buf);
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    CHECK_EQ_U64(COGMASTER_STATE_FORMAT_VERSION, 19u);
    CHECK_EQ_U64(cogmaster_state_save(m, state_buf, sizeof state_buf), COGMASTER_STATUS_OK);
    cogmaster__bus_write(m, 0x2000u, 0xA5u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0xA5);
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x2000u), 0x5A);
    CHECK_EQ_U64(cogmaster_state_size(m), size);
    cogmaster_destroy(m);
}

/* The SC-3000: 2 KiB of work RAM mirrored every 2 KiB, no $3E/$3F latch, no
   mapper or 3-D glasses register, the cartridge at $0000, the TMS9918A port
   decode and the fast-boot SP 0. A Dahjee B SC-3000 keeps its 8 KiB window,
   and its 2 KiB state is refused on the 1 KiB SG-1000. */
static void test_sg_sc3000_map(void)
{
    memset(sc_image, 0, sizeof sc_image);
    sc_image[0] = 0x76u;
    cogmaster *m = load_sc_image(sc_image, sizeof sc_image);

    CHECK_EQ_U64(m->ram_length, 0x800u);
    CHECK_EQ_HEX(m->ram_mask, 0x7FFu);
    CHECK_EQ_U64(m->z80.sp, 0u);
    /* The cartridge maps at $0000. */
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x0000u), 0x76);

    /* $3E/$3F are undecoded: each write counts as unmapped and latches nothing. */
    uint32_t unmapped = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0x3Eu, 0x30u);
    cogmaster__bus_out(m, 0x3Fu, 0x00u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, unmapped + 2u);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xABu);
    CHECK_EQ_HEX(m->io.io_ctrl, 0xFFu);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x3Eu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x3Fu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x10u), 0xFF);

    /* $FFF8-$FFFF is work RAM: no mapper register latches and no glasses eye. */
    cogmaster__bus_write(m, 0xFFF8u, 0x01u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xFFF8u), 0x01);
    CHECK_EQ_U64(m->io.glasses, COGMASTER_GLASSES_NONE);
    CHECK_EQ_U64(m->mapper.ctrl, 0u);
    cogmaster__bus_write(m, 0xFFFCu, 0x7Fu);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xFFFCu), 0x7F);
    CHECK_EQ_U64(m->mapper.ctrl, 0u);

    /* The TMS9918A port decode: $40/$41 are open bus, $BF control and $BE data
       answer with A0, and $7F is the PSG's, not the VDP's. */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x40u), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x41u), 0xFF);
    cogmaster__bus_out(m, 0xBFu, 0x05u);
    cogmaster__bus_out(m, 0xBFu, 0x87u);
    CHECK_EQ_HEX(m->vdp.reg[7], 0x05);
    cogmaster__bus_out(m, 0xBFu, 0x00u);
    cogmaster__bus_out(m, 0xBFu, 0x40u);
    cogmaster__bus_out(m, 0xBEu, 0x42u);
    CHECK_EQ_HEX(m->vdp.vram[0], 0x42);
    uint8_t r0_before = m->vdp.reg[0];
    cogmaster__bus_out(m, 0x7Fu, 0x00u);
    CHECK_EQ_HEX(m->vdp.reg[0], r0_before);
    cogmaster_destroy(m);

    /* A Dahjee B SC-3000 keeps its 8 KiB window ahead of the 2 KiB work RAM. */
    memset(board_image, 0, sizeof board_image);
    board_image[0] = 0x76u;
    put_stores_n(0xD000u, 64u);
    m = load_sc_image(board_image, sizeof board_image);
    CHECK_EQ_U64(m->cart.sg_window, COGMASTER__SG_WINDOW_DAHJEE_B);
    CHECK_EQ_U64(m->cart.ram_size, 8192u);
    cogmaster__bus_write(m, 0xC000u, 0x33u);
    cogmaster__bus_write(m, 0xC400u, 0x44u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x33);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0x44);
    cogmaster_destroy(m);

    /* A 2 KiB SC-3000 state round-trips on machine 5 and its size is refused on
       the 1 KiB SG-1000 (the header cross-check). */
    m = load_sc_image(sc_image, sizeof sc_image);
    size_t size = cogmaster_state_size(m);
    CHECK(size > 0u && size <= sizeof state_buf);
    CHECK_EQ_U64(cogmaster_state_save(m, state_buf, sizeof state_buf), COGMASTER_STATUS_OK);
    cogmaster *m2 = load_sc_image(sc_image, sizeof sc_image);
    CHECK_EQ_U64(cogmaster_state_load(m2, state_buf, size), COGMASTER_STATUS_OK);
    cogmaster_destroy(m2);
    cogmaster_destroy(m);

    m = load_sg();
    CHECK_EQ_U64(cogmaster_state_load(m, state_buf, size), COGMASTER_STATUS_ERR_STATE_SIZE);
    cogmaster_destroy(m);
}

/* The SC-3000's 2 KiB of work RAM: every $800 base aliases offset 0, the
   second KiB at $C400-$C7FF is distinct, the host pointer exposes all 2,048
   bytes, and the 1 KiB SG-1000 control masks $C400 and $CC00 to offset 0. */
static void test_sg_sc3000_ram(void)
{
    memset(sc_image, 0, sizeof sc_image);
    sc_image[0] = 0x76u;
    cogmaster *m = load_sc_image(sc_image, sizeof sc_image);
    CHECK_EQ_U64(m->ram_length, 0x800u);
    CHECK_EQ_HEX(m->ram_mask, 0x7FFu);

    uint8_t *host = NULL;
    size_t host_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &host, &host_len), COGMASTER_STATUS_OK);
    CHECK(host != NULL);
    CHECK_EQ_U64(host_len, 2048u);

    /* One write at $C000 answers at every $800 base, so all eight alias
       offset 0. */
    cogmaster__bus_write(m, 0xC000u, 0x5Au);
    static const uint16_t bases[] = {0xC800u, 0xD000u, 0xD800u,
                                     0xE000u, 0xE800u, 0xF000u, 0xF800u};
    for (size_t i = 0; i < sizeof bases / sizeof bases[0]; i++) {
        CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, bases[i]), 0x5A);
    }

    /* $C400 is the second KiB's first byte: it does not alias $C000, and
       $CC00 (offset $400 through the mirror) reads it back. */
    cogmaster__bus_write(m, 0xC400u, 0xA5u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0x5A);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC400u), 0xA5);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xCC00u), 0xA5);
    cogmaster_destroy(m);

    /* The 1 KiB SG-1000 control: $C400 and $CC00 both mask to offset 0, so
       neither sees a second KiB. */
    memset(image, 0, sizeof image);
    image[0] = 0x76u;
    m = load_sg_image(image, sizeof image);
    CHECK_EQ_U64(m->ram_length, 1024u);
    host = NULL;
    host_len = 0u;
    CHECK_EQ_U64(cogmaster_get_system_ram(m, &host, &host_len), COGMASTER_STATUS_OK);
    CHECK(host != NULL);
    CHECK_EQ_U64(host_len, 1024u);
    cogmaster__bus_write(m, 0xC400u, 0xB1u);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC000u), 0xB1);
    CHECK_EQ_HEX(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xCC00u), 0xB1);
    cogmaster_destroy(m);
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        void (*run)(void);
    } cases[] = {
        {"sg_codemasters", test_sg_codemasters},
        {"sg_board", test_sg_board},       {"sg_dahjee_a", test_sg_dahjee_a},
        {"sg_dahjee_b", test_sg_dahjee_b}, {"sg_ports", test_sg_ports},
        {"sg_ram", test_sg_ram},           {"sg_sc3000_map", test_sg_sc3000_map},
        {"sg_sc3000_ram", test_sg_sc3000_ram}, {"sg_tie", test_sg_tie},
    };
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-sg-bus <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "cogmaster-test-sg-bus: unknown case %s\n", argv[1]);
    return 2;
}
