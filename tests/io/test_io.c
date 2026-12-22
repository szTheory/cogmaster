/* The I/O ports per machine and region: a small image is loaded through the
   public API, and the ports are read and written through the bus in
   src/internal.h: cogmaster-test-io <case>. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cogmaster.h"
#include "internal.h"
#include "diag_stats.h"
#include "../check.h"

#define IMAGE_SIZE 1024u
#define STAMP_AT 0x0100u
#define STAMP 0x5Au

static uint8_t image[IMAGE_SIZE];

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

/* A new instance of the profile with a 1 KiB image of HALTs stamped at
   $0100, in the video mode given (0 lets the machine choose). */
static cogmaster *load_video(uint32_t machine, uint32_t region, uint32_t tv, uint32_t video)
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
    memset(image, 0x76, sizeof image);
    image[STAMP_AT] = STAMP;
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    media.machine = machine;
    media.region = region;
    media.tv = tv;
    media.video_mode = video;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    return m;
}

static cogmaster *load(uint32_t machine, uint32_t region, uint32_t tv)
{
    return load_video(machine, region, tv, 0u);
}

static cogmaster *export_sms(void)
{
    return load(COGMASTER_MACHINE_SMS2, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
}

static cogmaster *japan_sms(void)
{
    return load(COGMASTER_MACHINE_SMS2, COGMASTER_REGION_JAPAN, COGMASTER_TV_NTSC);
}

static cogmaster *gg(uint32_t region)
{
    return load(COGMASTER_MACHINE_GG, region, COGMASTER_TV_NTSC);
}

static cogmaster_fault fault_of(const cogmaster *m)
{
    cogmaster_fault f;
    memset(&f, 0, sizeof f);
    f.size = (uint32_t)sizeof f;
    CHECK_EQ_U64(cogmaster_get_fault(m, &f), COGMASTER_STATUS_OK);
    return f;
}

/* $3E b6 disables the cartridge and b4 work RAM: their reads return open
   bus, counted, and record unmapped_read on the cartridge or on RAM;
   re-enabling brings the bytes back. Toggling the bits alone is no fault. */
static void test_port3e(void)
{
    cogmaster *m = export_sms();
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xAB);
    cogmaster__bus_write(m, 0xC010u, 0x11u);
    for (uint32_t i = 0; i < 4u; i++) {
        cogmaster__bus_out(m, 0x003Eu, 0xEBu);
        cogmaster__bus_out(m, 0x003Eu, 0xBBu);
        cogmaster__bus_out(m, 0x003Eu, 0xABu);
    }
    CHECK_EQ_U64(fault_of(m).present, 0);
    CHECK_EQ_HEX(cogmaster__bus_read(m, STAMP_AT), STAMP);
    cogmaster__bus_out(m, 0x003Eu, 0xEBu);
    uint32_t before = m->counters.open_bus_reads;
    CHECK_EQ_HEX(cogmaster__bus_read(m, STAMP_AT), 0xFF);
    CHECK_EQ_U64(m->counters.open_bus_reads, before + 1u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0xC010u), 0x11);
    cogmaster_fault f = fault_of(m);
    CHECK_EQ_U64(f.present, 1);
    CHECK_EQ_U64(f.kind, COGMASTER__FAULT_UNMAPPED_READ);
    CHECK_EQ_U64(f.device, COGMASTER__DEVICE_CART);
    CHECK_EQ_HEX(f.addr, STAMP_AT);
    cogmaster__bus_out(m, 0x003Eu, 0xABu);
    CHECK_EQ_HEX(cogmaster__bus_read(m, STAMP_AT), STAMP);
    cogmaster_destroy(m);

    m = export_sms();
    cogmaster__bus_write(m, 0xC010u, 0x11u);
    cogmaster__bus_out(m, 0x003Eu, 0xBBu);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0xC010u), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0xE010u), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_read(m, STAMP_AT), STAMP);
    f = fault_of(m);
    CHECK_EQ_U64(f.kind, COGMASTER__FAULT_UNMAPPED_READ);
    CHECK_EQ_U64(f.device, COGMASTER__DEVICE_RAM);
    CHECK_EQ_HEX(f.addr, 0xC010);
    cogmaster__bus_out(m, 0x003Eu, 0xABu);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0xC010u), 0x11);
    cogmaster_destroy(m);
}

/* Region detection: $3F = $F5 makes both TH lines outputs at 1, $55 at 0.
   The export console reads them back on $DD b7-6 (%11, then %00); the
   Japanese console does not, so the first answer differs. $FF makes them
   inputs again, pulled up. */
static void test_port3f_region(void)
{
    const uint32_t regions[] = {COGMASTER_REGION_EXPORT, COGMASTER_REGION_JAPAN};
    for (size_t k = 0; k < 2u; k++) {
        cogmaster *m = load(COGMASTER_MACHINE_SMS2, regions[k], COGMASTER_TV_NTSC);
        CHECK_EQ_HEX(m->io.io_ctrl, 0xFF);
        m->bus.line = 20u;
        m->bus.t = 0u;
        m->bus.at = m->ticks;
        cogmaster__bus_out(m, 0x003Fu, 0xF5u);
        CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DDu) & 0xC0u, k == 0u ? 0xC0 : 0x00);
        CHECK_EQ_U64(m->vdp.hheld, 0u);
        cogmaster__bus_out(m, 0x003Fu, 0x55u);
        CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DDu) & 0xC0u, 0x00);
        m->bus.t = 96u;
        cogmaster__bus_out(m, 0x003Fu, 0xF5u);
        /* The Japanese output remains low despite the level-bit write. */
        CHECK_EQ_U64(m->vdp.hheld, k == 0u ? 1u : 0u);
        m->bus.t = 560u;
        cogmaster__bus_out(m, 0x003Fu, 0x55u);
        cogmaster__bus_out(m, 0x003Fu, 0xFFu);
        CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DDu) & 0xC0u, 0xC0);
        CHECK_EQ_HEX(cogmaster__bus_in(m, 0x7Fu), 0xE9u);
        CHECK_EQ_U64(fault_of(m).present, 0);
        cogmaster_destroy(m);
    }
}

/* With nothing pressed $DC reads $FF; $DD reads $FF: port B released, b4
   the absent reset button (1), b5 1 on the SMS and the Game Gear, TH
   inputs pulled up. */
static void test_port_dc_dd(void)
{
    cogmaster *ms[] = {
        export_sms(),
        japan_sms(),
        load(COGMASTER_MACHINE_SMS2, COGMASTER_REGION_EXPORT, COGMASTER_TV_PAL),
        gg(COGMASTER_REGION_EXPORT),
    };
    for (size_t k = 0; k < sizeof ms / sizeof ms[0]; k++) {
        CHECK_EQ_HEX(cogmaster__bus_in(ms[k], 0x00DCu), 0xFF);
        uint8_t dd = cogmaster__bus_in(ms[k], 0x00DDu);
        CHECK_EQ_HEX(dd, 0xFF);
        CHECK_EQ_HEX(dd & 0x30u, 0x30);
        CHECK_EQ_U64(fault_of(ms[k]).present, 0);
        cogmaster_destroy(ms[k]);
    }
}

/* The SC-3000's 8255 PPI at $DC-$DF (ares sg/ppi/ppi.cpp at pin
   9408cb43d494; MAME src/devices/bus/sg1000_exp/sk1100.cpp at pin
   1d7a454ed79e; preparation SK1100-KEYBOARD section 4). Reset is control
   $9B and the latches $FF, so row 7 is the boot row: $DC is pins1 |
   ((pins2 & 3) << 6), $DD is ((pins2 >> 2) & $0F) | $70, and $DE/$DF read
   $FF. Every read sets input_read. A write stores the latch; $DF = $92 makes
   both C nibbles outputs, so $DE then reads the row latch. The SG-1000 keeps
   its old bytes and still counts the write unmapped. */
static void test_sc3000_ppi(void)
{
    cogmaster *m = load(COGMASTER_MACHINE_SC3000, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
    cogmaster_input in = {0};
    in.size = sizeof in;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);

    /* Released: port A $FF and port B $7F, and every read is an input read. */
    static const uint8_t released[4] = {0xFFu, 0x7Fu, 0xFFu, 0xFFu};
    for (uint32_t p = 0u; p < 4u; p++) {
        m->input_read = 0u;
        CHECK_EQ_HEX(cogmaster__bus_in(m, (uint16_t)(0xDCu + p)), released[p]);
        CHECK_EQ_U64(m->input_read, 1u);
    }

    /* A held bit on each pad walks the closed form. */
    in.p1 = 0x21u; /* Up and TR */
    in.p2 = 0x0Cu; /* Left and Right */
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    uint32_t p1pins = ~in.p1 & 0x3Fu;
    uint32_t p2pins = ~in.p2 & 0x3Fu;
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), (uint8_t)(p1pins | ((p2pins & 3u) << 6)));
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), (uint8_t)(((p2pins >> 2) & 0x0Fu) | 0x70u));
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDFu), 0xFF);

    /* All pressed: port A $00 and port B $70. */
    in.p1 = 0x3Fu;
    in.p2 = 0x3Fu;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0x00);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x70);

    /* A write to $DC-$DF stores the latch and counts nothing unmapped. The
       four zero writes leave control at $9B and row 0; $92 then makes both C
       nibbles outputs, and $DE = $07 selects the pad row, which still reads
       the all-pressed pads. */
    uint32_t before = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0xDCu, 0x00u);
    cogmaster__bus_out(m, 0xDDu, 0x00u);
    cogmaster__bus_out(m, 0xDEu, 0x00u);
    cogmaster__bus_out(m, 0xDFu, 0x00u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    cogmaster__bus_out(m, 0xDFu, 0x92u);
    cogmaster__bus_out(m, 0xDEu, 0x07u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0x00);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x70);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x07);
    cogmaster_destroy(m);

    /* The SG-1000 reads the old bytes: $DD carries the TH bits and $DE/$DF
       answer the port bytes rather than $FF, and the write still counts
       unmapped. */
    m = load(COGMASTER_MACHINE_SG1000, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0x00);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0xF0);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x00);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDFu), 0xF0);
    before = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0xDCu, 0x00u);
    cogmaster__bus_out(m, 0xDDu, 0x00u);
    cogmaster__bus_out(m, 0xDEu, 0x00u);
    cogmaster__bus_out(m, 0xDFu, 0x00u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before + 4u);
    cogmaster_destroy(m);
}

/* The writable PPI's and the keyboard matrix's worked vectors V1-V8, on a
   fresh SC-3000 through the bus (ares I8255 at pin 9408cb43d494; the matrix
   and ghosting model are src/ppi.c). They are a derivation from the model, not
   a measurement. */
static void test_sc3000_keyboard(void)
{
    cogmaster *m = load(COGMASTER_MACHINE_SC3000, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
    cogmaster_input in = {0};
    in.size = sizeof in;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    uint32_t unmapped = m->diag_stats.unmapped_writes;

    /* V1: reset is control $9B and latches $FF, so row 7 answers the pads;
       the control register reads $FF even after a non-$FF control write. */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDFu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7F);
    cogmaster__bus_out(m, 0xDFu, 0x92u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDFu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0xFF);

    /* V2: port C readback is nibble-wise from the direction bits. */
    cogmaster__bus_out(m, 0xDFu, 0x92u);
    cogmaster__bus_out(m, 0xDEu, 0x05u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x05);
    cogmaster__bus_out(m, 0xDFu, 0x93u); /* C upper out, C lower in */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x0F);
    cogmaster__bus_out(m, 0xDFu, 0x98u); /* C upper in, C lower out */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0xF5);

    /* V3: $9B re-applies the directions without clearing the latch. */
    cogmaster__bus_out(m, 0xDFu, 0x9Bu);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7F);
    cogmaster__bus_out(m, 0xDFu, 0x92u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x05);

    /* V4: a write stores the A/B latch even in input mode. */
    cogmaster__bus_out(m, 0xDFu, 0x9Bu);
    cogmaster__bus_out(m, 0xDCu, 0x12u);
    cogmaster__bus_out(m, 0xDDu, 0x34u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7F);
    cogmaster__bus_out(m, 0xDFu, 0x80u); /* all four groups output */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0x12);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x34);
    cogmaster__bus_out(m, 0xDFu, 0x9Bu);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);
    cogmaster__bus_out(m, 0xDFu, 0x80u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0x12);

    /* V5: the control bit set/reset form moves one C bit and the row. */
    cogmaster__bus_out(m, 0xDFu, 0x92u);
    cogmaster__bus_out(m, 0xDEu, 0x00u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x00);
    cogmaster__bus_out(m, 0xDFu, 0x03u); /* set C bit 1 */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x02);
    cogmaster__bus_out(m, 0xDFu, 0x02u); /* clear C bit 1 */
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDEu), 0x00);

    /* V6: row 3 column 8 is the minus key, a real cell. Bit 3*12+8 = 44 is
       keys[1] bit 12. Row 3 reads $FF/$7E; row 4, which does not carry it,
       reads $FF/$7F. */
    in.keys[0] = 0u;
    in.keys[1] = 1u << 12;
    in.keys[2] = 0u;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0xDFu, 0x92u);
    cogmaster__bus_out(m, 0xDEu, 0x03u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7E);
    cogmaster__bus_out(m, 0xDEu, 0x04u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7F);

    /* V7: row 7 bypasses the matrix. The same held key is invisible ($FF/$7F,
       released pads); with p1 = $21 and p2 = $0C the pads answer $DE/$7C. */
    cogmaster__bus_out(m, 0xDEu, 0x07u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7F);
    in.p1 = 0x21u; /* Up and TR */
    in.p2 = 0x0Cu; /* Left and Right */
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0xDEu, 0x07u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xDE);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7C);

    /* V8: ghosting. With (0,0), (0,1) and (1,0) held (keys[0] = $1003), row 1
       reads $FC/$7F: column 0 is low through its own edge and column 1 is
       reachable through row 0, so it reads low with no key of its own. The
       one-key controls: only (1,0) -> $FE, and only (0,0) with row 1 selected
       -> $FF (a lone key cannot ghost into another row). */
    in.p1 = 0u;
    in.p2 = 0u;
    in.keys[0] = 0x00001003u;
    in.keys[1] = 0u;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0xDEu, 0x01u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFC);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0x7F);
    in.keys[0] = 1u << 12; /* only (1,0) */
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0xDEu, 0x01u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFE);
    in.keys[0] = 1u; /* only (0,0) */
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    cogmaster__bus_out(m, 0xDEu, 0x01u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFF);

    /* Every write above reached the PPI, so none counted unmapped. */
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, unmapped);
    cogmaster_destroy(m);
}

/* Game Gear $00: b7 Start released, b6 0 on a Japanese unit, b5 0 for
   NTSC, the only standard it was made for ($C0 at power-on, SMS-SYSTEM
   section 8). $01-$06 power on as $7F $FF $00 $FF $00 $FF; the link and
   stereo registers keep what is written, RX does not. $3E decodes in Game
   Gear mode as the memory-control latch, because the BIOS writes it to
   disable itself. */
static void test_gg_ports(void)
{
    cogmaster *m = gg(COGMASTER_REGION_EXPORT);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x0000u), 0xC0);
    static const uint8_t reset[6] = {0x7Fu, 0xFFu, 0x00u, 0xFFu, 0x00u, 0xFFu};
    for (uint32_t p = 1; p <= 6u; p++) {
        CHECK_EQ_HEX(cogmaster__bus_in(m, (uint16_t)p), reset[p - 1u]);
    }
    CHECK_EQ_U64(fault_of(m).present, 0);
    cogmaster__bus_out(m, 0x0002u, 0x12u);
    cogmaster__bus_out(m, 0x0004u, 0x34u);
    cogmaster__bus_out(m, 0x0006u, 0x56u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x0002u), 0x12);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x0004u), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x0006u), 0x56);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xA8);
    cogmaster__bus_out(m, 0x003Eu, 0xFFu);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xFF);
    CHECK_EQ_U64(m->mem_slow, 1u);
    cogmaster__bus_out(m, 0x003Eu, 0xA8u);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xA8);
    cogmaster__bus_out(m, 0x3Fu, 0x55u);
    cogmaster__bus_out(m, 0x3Fu, 0xFFu);
    CHECK_EQ_U64(m->vdp.hheld, 0u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, STAMP_AT), STAMP);
    cogmaster_destroy(m);

    m = gg(COGMASTER_REGION_JAPAN);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x0000u), 0x80);
    cogmaster_destroy(m);
}

/* The Game Gear's address-based map fixes the cartridge's write side too:
   with $3E bit 6 set a write to $4000 records no fault and a read of the
   same address still answers the cartridge, so reads and writes agree there
   (SMS-SYSTEM section 3). The loaded board is ROM-only, so the write is a
   no-op: the test proves the bus answers the cartridge, not that the byte
   lands. The rule holds with no BIOS attached as well, where the cartridge
   answers the whole range. */
static void test_gg_cart_write(void)
{
    static uint8_t bios[1024];
    memset(bios, 0, sizeof bios);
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
    memset(image, 0x76, sizeof image);
    image[STAMP_AT] = STAMP;
    cogmaster_media media;
    memset(&media, 0, sizeof media);
    media.size = (uint32_t)sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    media.machine = COGMASTER_MACHINE_GG;
    media.region = COGMASTER_REGION_EXPORT;
    media.tv = COGMASTER_TV_NTSC;
    media.bios = bios;
    media.bios_size = sizeof bios;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    /* A BIOS boots with $E0: bit 6 set, the cartridge off on a Master System. */
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xE0);
    CHECK_EQ_U64(m->io.mem_ctrl & 0x40u, 0x40u);
    uint8_t before = cogmaster__bus_read(m, 0x4000u);
    CHECK_EQ_U64(fault_of(m).present, 0u);
    cogmaster__bus_write(m, 0x4000u, 0x5Au);
    CHECK_EQ_U64(fault_of(m).present, 0u);
    CHECK_EQ_HEX(cogmaster__bus_read(m, 0x4000u), before);
    cogmaster_destroy(m);

    /* With no BIOS attached the cartridge answers the whole range, so the
       same $3E write still leaves reads and writes answered. */
    m = gg(COGMASTER_REGION_EXPORT);
    cogmaster__bus_out(m, 0x003Eu, 0xE0u);
    CHECK_EQ_U64(m->io.mem_ctrl & 0x40u, 0x40u);
    cogmaster__bus_read(m, 0x4000u);
    CHECK_EQ_U64(fault_of(m).present, 0u);
    cogmaster__bus_write(m, 0x4000u, 0x5Au);
    CHECK_EQ_U64(fault_of(m).present, 0u);
    cogmaster_destroy(m);

    /* The same write on a Master System is still gated off by bit 6. */
    m = export_sms();
    cogmaster__bus_out(m, 0x003Eu, 0xEBu);
    cogmaster__bus_write(m, 0x4000u, 0x5Au);
    cogmaster_fault f = fault_of(m);
    CHECK_EQ_U64(f.present, 1u);
    CHECK_EQ_U64(f.kind, COGMASTER__FAULT_UNMAPPED_WRITE);
    CHECK_EQ_U64(f.device, COGMASTER__DEVICE_CART);
    cogmaster_destroy(m);
}

/* A Game Gear console running in Master System video mode has no $00-$06
   and decodes $3E and $3F as a full-decode Master System does (SMS-SYSTEM
   section 4), while its pad pins, full decode and $DD are unchanged: $3E
   latches (powering on at the Master System's $AB), $3F latches, reads of
   $00-$06 are open bus, a write to $06 latches nothing, and a reset puts
   $3E back at $AB. */
static void test_gg_sms_mode(void)
{
    cogmaster *m = load_video(COGMASTER_MACHINE_GG, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC,
                              COGMASTER_VIDEO_SMS);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xAB);
    cogmaster__bus_out(m, 0x003Eu, 0xAFu);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xAF);
    cogmaster__bus_out(m, 0x003Fu, 0x55u);
    CHECK_EQ_HEX(m->io.io_ctrl, 0x55);
    CHECK_EQ_U64(fault_of(m).present, 0);
    /* Full decode: a mirror of $3E latches nothing and is no fault. */
    cogmaster__bus_out(m, 0x0002u, 0xABu);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xAF);
    CHECK_EQ_U64(fault_of(m).present, 0);
    cogmaster__bus_out(m, 0x003Eu, 0xABu);

    /* $00-$06 read open bus, and a write to $06 changes nothing. */
    uint32_t before = m->counters.open_bus_reads;
    for (uint32_t p = 0; p <= 6u; p++) {
        CHECK_EQ_HEX(cogmaster__bus_in(m, (uint16_t)p), 0xFF);
    }
    CHECK_EQ_U64(m->counters.open_bus_reads, before + 7u);
    cogmaster__bus_out(m, 0x0006u, 0xF0u);
    CHECK_EQ_HEX(m->io.gg[5], 0xFF);

    /* The pad answers at $DC, $DD and $C0, $C1, and the chip's other
       mirrors stay open bus. Port B has no pad on a Game Gear. */
    cogmaster_input in;
    memset(&in, 0, sizeof in);
    in.size = (uint32_t)sizeof in;
    in.p1 = 1u;
    in.p2 = 3u;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DCu), 0xFE);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00C0u), 0xFE);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DDu), 0xFF);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DEu), 0xFF);

    /* A reset returns $3E to the Master System's value. */
    cogmaster__bus_out(m, 0x003Eu, 0xAFu);
    CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xAB);
    cogmaster_destroy(m);
}

/* An undriven port reads $FF on the SMS2 and the Game Gear and counts one
   open-bus read each time. */
static void test_open_bus(void)
{
    cogmaster *sms1 = load(COGMASTER_MACHINE_SMS1, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
    CHECK_EQ_HEX(sms1->bus.data, 0xFFu);
    cogmaster__bus_write(sms1, 0xC100u, 0x6Au);
    CHECK_EQ_HEX(cogmaster__bus_in(sms1, 0x3Fu), 0x6Au);
    (void)cogmaster__bus_fetch(sms1, 0u, 0u);
    CHECK_EQ_HEX(cogmaster__bus_in(sms1, 0x3Fu), image[0]);
    cogmaster__bus_write(sms1, 0xC100u, 0x55u);
    (void)cogmaster__bus_read(sms1, 0xC100u);
    CHECK_EQ_HEX(cogmaster__bus_in(sms1, 0x3Fu), 0x55u);
    cogmaster__bus_out(sms1, 0x3Eu, 0xAFu);
    CHECK_EQ_HEX(cogmaster__bus_in(sms1, 0xDCu), 0xAFu);
    cogmaster__bus_out(sms1, 0x3Eu, 0xEBu);
    uint32_t count = sms1->counters.open_bus_reads;
    CHECK_EQ_HEX(cogmaster_peek(sms1, COGMASTER_SPACE_BUS, 0u), 0xEBu);
    CHECK_EQ_U64(sms1->counters.open_bus_reads, count);
    CHECK_EQ_HEX(cogmaster__bus_read(sms1, 0u), 0xEBu);
    cogmaster_destroy(sms1);
    static const struct {
        uint32_t machine, region;
        uint16_t port;
    } reads[] = {
        {COGMASTER_MACHINE_SMS2, COGMASTER_REGION_EXPORT, 0x0000u},
        {COGMASTER_MACHINE_SMS2, COGMASTER_REGION_EXPORT, 0x003Fu},
        {COGMASTER_MACHINE_SMS2, COGMASTER_REGION_JAPAN, 0x00C0u},
        {COGMASTER_MACHINE_SMS2, COGMASTER_REGION_JAPAN, 0x0010u},
        {COGMASTER_MACHINE_GG, COGMASTER_REGION_EXPORT, 0x0007u},
        {COGMASTER_MACHINE_GG, COGMASTER_REGION_EXPORT, 0x00DEu},
    };
    for (size_t k = 0; k < sizeof reads / sizeof reads[0]; k++) {
        cogmaster *m = load(reads[k].machine, reads[k].region, COGMASTER_TV_NTSC);
        for (uint32_t i = 1; i <= 3u; i++) {
            CHECK_EQ_HEX(cogmaster__bus_in(m, reads[k].port), 0xFF);
            CHECK_EQ_U64(m->counters.open_bus_reads, i);
        }
        cogmaster_destroy(m);
    }
}

/* The export console decodes A7, A6 and A0: $C0-$FF answer as $DC (even)
   and $DD (odd), and $00-$3F latch as $3E (even) and $3F (odd). With $3E
   b2 set the I/O chip is off and $C0-$FF read open bus, which is no fault.
   The Japanese console and the Game Gear answer only at $DC, $DD, $3E and
   $3F (SMS-SYSTEM section 4). $3F = $55 makes $DD read $3F. */
static void test_decode_mirrors(void)
{
    cogmaster *m = export_sms();
    cogmaster__bus_out(m, 0x0001u, 0x55u);
    CHECK_EQ_HEX(m->io.io_ctrl, 0x55);
    static const uint16_t odd[] = {0x00C1u, 0x00DDu, 0x00DFu, 0x00F1u, 0x00FFu, 0x12DDu};
    static const uint16_t even[] = {0x00C0u, 0x00DCu, 0x00DEu, 0x00F0u, 0x00F2u, 0x00FEu};
    for (size_t i = 0; i < 6u; i++) {
        CHECK_EQ_HEX(cogmaster__bus_in(m, odd[i]), 0x3F);
        CHECK_EQ_HEX(cogmaster__bus_in(m, even[i]), 0xFF);
    }
    CHECK_EQ_U64(m->counters.open_bus_reads, 0);
    cogmaster__bus_out(m, 0x0002u, 0xAFu);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xAF);
    for (size_t i = 0; i < 6u; i++) {
        CHECK_EQ_HEX(cogmaster__bus_in(m, odd[i]), 0xFF);
    }
    CHECK_EQ_U64(m->counters.open_bus_reads, 6);
    cogmaster__bus_out(m, 0x0002u, 0xABu);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00C1u), 0x3F);
    CHECK_EQ_U64(fault_of(m).present, 0);
    cogmaster_destroy(m);

    cogmaster *full[] = {japan_sms(), gg(COGMASTER_REGION_EXPORT)};
    for (size_t k = 0; k < 2u; k++) {
        m = full[k];
        cogmaster__bus_out(m, 0x003Fu, 0x55u);
        CHECK_EQ_HEX(m->io.io_ctrl, 0x55);
        uint8_t dd = k == 0u ? 0x3Fu : 0xFFu; /* the Game Gear has no TH lines */
        CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DDu), dd);
        CHECK_EQ_HEX(cogmaster__bus_in(m, 0x00DCu), 0xFF);
        static const uint16_t others[] = {0x00C0u, 0x00C1u, 0x00DEu, 0x00DFu, 0x00F1u, 0x00FFu};
        for (size_t i = 0; i < 6u; i++) {
            CHECK_EQ_HEX(cogmaster__bus_in(m, others[i]), 0xFF);
        }
        CHECK_EQ_U64(m->counters.open_bus_reads, k == 0u ? 6u : 4u);
        cogmaster__bus_out(m, 0x0001u, 0xFFu);
        CHECK_EQ_HEX(m->io.io_ctrl, 0x55);
        cogmaster_destroy(m);
    }
}

/* The diagnostic counters: an undecoded write raises unmapped_writes by
   exactly one on every profile, while a write a rule or device decodes
   raises nothing. The private accessors agree with the members, and an
   undriven read raises open_bus_reads alone. */
static void check_accessors(const cogmaster *m)
{
    CHECK_EQ_U64(cogmaster__open_bus_reads(m), m->counters.open_bus_reads);
    CHECK_EQ_U64(cogmaster__unmapped_writes(m), m->diag_stats.unmapped_writes);
}

static void test_diagnose_counters(void)
{
    /* SG-1000: no write port is decoded, so one write counts. */
    cogmaster *m = load(COGMASTER_MACHINE_SG1000, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
    uint32_t before = m->diag_stats.unmapped_writes;
    check_accessors(m);
    cogmaster__bus_out(m, 0x0001u, 0x55u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before + 1u);
    check_accessors(m);
    cogmaster_destroy(m);

    /* Export SMS2: $00-$3F decode as $3E/$3F, so an I/O-chip-range write
       above $3F is the undecoded one; every decoded arm stays put. */
    m = export_sms();
    before = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0x00C0u, 0x55u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before + 1u);
    check_accessors(m);
    before = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0x003Eu, 0xABu);
    cogmaster__bus_out(m, 0x003Fu, 0x55u);
    cogmaster__bus_out(m, 0x0020u, 0xABu); /* the memory-control arm below $3E */
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    check_accessors(m);
    /* A work-RAM write and a cartridge/mapper write never reach io_out. */
    uint32_t reads = m->counters.open_bus_reads;
    cogmaster__bus_write(m, 0xC000u, 0x11u);
    cogmaster__bus_write(m, 0x0000u, 0x12u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    CHECK_EQ_U64(m->counters.open_bus_reads, reads);
    check_accessors(m);
    /* A memory write no board maps is the fault's job, not this counter's: with $3E bit 4
       deasserting work RAM, a write at $C000 reaches nothing, records unmapped_write against
       RAM and leaves the I/O-port count where it was. */
    cogmaster__bus_out(m, 0x003Eu, 0x10u);
    cogmaster__bus_write(m, 0xC000u, 0x11u);
    cogmaster_fault f = fault_of(m);
    CHECK_EQ_U64(f.present, 1u);
    CHECK_EQ_U64(f.kind, COGMASTER_FAULT_KIND_UNMAPPED_WRITE);
    CHECK_EQ_U64(f.device, COGMASTER_FAULT_DEVICE_RAM);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    check_accessors(m);
    cogmaster__bus_out(m, 0x003Eu, 0x00u);
    /* An undriven read counts an open-bus read and no write. */
    cogmaster__bus_in(m, 0x0000u);
    CHECK_EQ_U64(m->counters.open_bus_reads, reads + 1u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    check_accessors(m);
    cogmaster_destroy(m);

    /* Japan SMS2: a port below $3E is undecoded; $3E/$3F decode. */
    m = japan_sms();
    before = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0x0010u, 0x55u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before + 1u);
    check_accessors(m);
    before = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0x003Eu, 0xABu);
    cogmaster__bus_out(m, 0x003Fu, 0x55u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    check_accessors(m);
    cogmaster_destroy(m);

    /* Game Gear: $07 is undecoded; $01-$06 (the link and stereo registers,
       $04 included), $3E and $3F decode. A native Game Gear latches $3E as
       the memory-control port because the BIOS writes it to disable itself. */
    m = gg(COGMASTER_REGION_EXPORT);
    before = m->diag_stats.unmapped_writes;
    cogmaster__bus_out(m, 0x0007u, 0x55u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before + 1u);
    check_accessors(m);
    before = m->diag_stats.unmapped_writes;
    for (uint32_t p = 1u; p <= 6u; p++) {
        cogmaster__bus_out(m, (uint16_t)p, 0x12u);
    }
    cogmaster__bus_out(m, 0x0004u, 0x34u);
    cogmaster__bus_out(m, 0x0006u, 0x56u);
    cogmaster__bus_out(m, 0x003Fu, 0x55u);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    check_accessors(m);
    cogmaster__bus_out(m, 0x003Eu, 0xFFu);
    CHECK_EQ_U64(m->diag_stats.unmapped_writes, before);
    CHECK_EQ_HEX(m->io.mem_ctrl, 0xFFu);
    CHECK_EQ_U64(m->mem_slow, 1u);
    check_accessors(m);
    cogmaster_destroy(m);
}

static void test_absolute_input(void)
{
    cogmaster *m = export_sms();
    cogmaster_input in = {0};
    in.size = sizeof in;
    in.p1 = 63u;
    in.p2 = 63u;
    in.reset = 1u;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFFu);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0u);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0xF0u);
    in.p1 = 64u;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0u);
    in.p1 = 63u;
    in.port1 = COGMASTER_DEVICE_NONE;
    in.port2 = COGMASTER_DEVICE_NONE;
    in.reset = 0u;
    CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 0xFFu);
    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 0xFFu);
    cogmaster_destroy(m);
}

#include "input_cases.h"

static const struct {
    const char *name;
    void (*run)(void);
} cases[] = {
    {"absolute_input", test_absolute_input},
    {"diagnose_counters", test_diagnose_counters},
    {"pad_pins", test_pad_pins},
    {"pause_history", test_pause_history},
    {"reset_history", test_reset_history},
    {"lag_decode", test_lag_decode},
    {"decode_mirrors", test_decode_mirrors},
    {"gg_cart_write", test_gg_cart_write},
    {"gg_ports", test_gg_ports},
    {"gg_sms_mode", test_gg_sms_mode},
    {"open_bus", test_open_bus},
    {"port3e", test_port3e},
    {"port3f_region", test_port3f_region},
    {"port_dc_dd", test_port_dc_dd},
    {"sc3000_ppi", test_sc3000_ppi},
    {"sc3000_keyboard", test_sc3000_keyboard},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: cogmaster-test-io <case>\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            CHECK_DONE();
        }
    }
    fprintf(stderr, "cogmaster-test-io: unknown case %s\n", argv[1]);
    return 2;
}
