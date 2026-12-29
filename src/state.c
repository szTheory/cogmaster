/* The internal state visitor over the instance (ARCHITECTURE section 7).

   Layout. A 64-byte header, then the body:
     header  magic, format version 20, header size, total size, behaviour
             revision, API version, profile (machine, region, TV and video
             mode), ROM CRC-32, body CRC-32,
             frame, ticks, the FM unit, the boot mode, the BIOS CRC-32, 6 reserved zero bytes
     body    the counters, the first-fault record, the Z80, the beam and the
             frame deadline, the VDP with its 16 KiB of VRAM and, after it, the
             sprite class, the sprite size and the latched fifth sprite. Each
             sprite slot carries attr before cram, so the fields after vram are
             the appended tail and cram, vram and every later offset moved when
             state format 17 landed. Then a u16 ram_length and exactly that
             many work-RAM bytes (1 KiB on the SG-1000, 2 KiB on the SC-3000,
             8 KiB otherwise), the
             board, the mapper registers, on the Sega EEPROM board the chip's
             command state, and the cartridge RAM
             (none, 128 bytes, 8 KiB or 32 KiB, fixed by the image),
             then the I/O ports, the synthesiser (cadence phase, ring
             slots, integrator, DC estimate, levels) and the PSG (step
             origin, periods, counters, flip-flops, attenuations, noise
             control, shift register, latch), then, only with the FM unit,
             the YM2413 at a fixed size (registers, counters, noise, the
             last sum, the user instrument, each of 18 operator slots with
             its derived values and pending requests, the next sample's
             tick), and last the 64-byte reserved device block: the three BIOS
             page registers, one byte each, then 61 zero bytes, so the
             format's tail offsets never move again. Format 19 and the
             body size are unchanged by the page registers; the whole-state
             CRC authenticates every tail byte.
   One field list drives every pass (state.h), so they cannot drift apart. A
   struct is never copied as a whole: padding, pointers and the allocator
   never reach the bytes. The emitted field and render cursor are saved so a partially drawn
   field survives restoration. The cartridge
   image is the media, not state; its CRC-32 ties a state to it. The body
   CRC-32 is chained over header bytes 0 to 31, four zero bytes where the
   checksum field itself sits, and body bytes 36 to the end; state_crc names
   the exact ranges. */
#include <string.h>

#include "state.h"

#define STATE_HEADER_SIZE 64u

_Static_assert(COGMASTER_STATE_OLDEST_BEHAVIOUR <= COGMASTER_BEHAVIOUR_REVISION,
               "the oldest revision the older load takes is one already made");

/* Header offsets, in the order header_io visits them: magic 0, format
   version 8, header size 10, total size 12, behaviour revision 16, API
   version 20, machine 24, region 25, TV 26, video mode 27, ROM CRC-32 28,
   body CRC-32 32, frame 36, ticks 44, FM unit 52, boot mode 53, BIOS CRC-32
   54, reserved 58. */
#define H_BODY_CRC 32u
#define H_RESERVED 58u
#define H_RESERVED_SIZE 6u
_Static_assert(H_RESERVED + H_RESERVED_SIZE == STATE_HEADER_SIZE, "the header is 64 bytes");

/* A loaded state's ticks are capped at 2^62, far from 2^64 wrapping
   (ARCHITECTURE section 2); the frame cap follows from it on the shorter
   (NTSC) frame. */
#define STATE_TICKS_MAX (UINT64_C(1) << 62)
#define STATE_FRAME_MAX (STATE_TICKS_MAX / COGMASTER__TICKS_PER_FRAME_NTSC)

/* PNG-style magic: a high-bit byte, "CGM", CR LF, DOS end of file, LF. A
   text-mode transfer that strips the high bit or rewrites line ends breaks
   it. */
static const uint8_t state_magic[8] = {0x8Au, 0x43u, 0x47u, 0x4Du, 0x0Du, 0x0Au, 0x1Au, 0x0Au};

/* Tripwires: a field added to one of these structs fails the build until
   its visitor visits it. */
_Static_assert(sizeof(struct cogmaster__counters) == 12u, "counters changed: update counters_io");
_Static_assert(sizeof(struct cogmaster__z80) == 38u, "z80 changed: update z80_io");
_Static_assert(sizeof(struct cogmaster__bus) == 32u, "bus changed: update bus_io");
_Static_assert(sizeof(struct cogmaster__vdp) == 16520u, "vdp changed: update vdp_io");
_Static_assert(sizeof(struct cogmaster__mapper) == 12u, "mapper changed: update mapper_io");
_Static_assert(sizeof(struct cogmaster__eeprom) == 8u, "eeprom changed: update eeprom_io");
_Static_assert(sizeof(struct cogmaster__io) == 15u, "io changed: update io_io");
/* The saved synth fields are the ring, integrator, DC estimate, head, levels,
   gained levels and the cadence phase. The trace counters, the stats and the
   PCM the host has not taken are its queue and counters, not state, so a new
   field either joins synth_io or is added to this size. */
_Static_assert(sizeof(struct cogmaster__synth) ==
                   sizeof(int64_t[2][COGMASTER__SYNTH_RING]) + 2u * sizeof(int64_t[2]) +
                       (1u + 4u + 1u + COGMASTER__SYNTH_SOURCES + 2u * COGMASTER__SYNTH_SOURCES +
                        5u) *
                           sizeof(uint32_t) +
                       sizeof(int16_t[COGMASTER__AUDIO_MAX_FRAMES * 2u]),
               "synth changed: update synth_io");

/* The PSG's size is pinned the same way: a new field either joins psg_io or
   changes this. */
_Static_assert(sizeof(struct cogmaster__psg) == 40u, "psg changed: update psg_io");

/* The YM2413's size is pinned too. slot_evals is a counter the cost tests read, not state;
   every other field, and the user instrument of the patches, joins opll_io. The other 36
   instruments are the chip's ROM and load at every reset. */
_Static_assert(sizeof(struct cogmaster__opll) == 1288u, "opll changed: update opll_io");

/* A beam is at most one line short of the frame's lines down and 683 ticks
   into a line, and one Z80 step is at most 69 ticks, so the beam is at most
   that far behind ticks (bus.c). */
#define STATE_T_MAX 683u
#define STATE_STEP_TICKS_MAX 69u

/* The frame and ticks read from the header, for the body's cross checks. */
struct state_time {
    uint64_t frame, ticks;
};

/* One header field whose only valid value is v. addr is the instance member it
   mirrors, or NULL for a header-only byte with no instance field. */
static void fixed(struct cogmaster__sio *io, const char *name, uint64_t v, uint32_t width,
                  const void *addr)
{
    (void)cogmaster__sio_field(io, name, v, width, v, v, addr);
}

static struct state_time header_io(struct cogmaster__sio *io, cogmaster *m, uint32_t total)
{
    for (uint32_t i = 0; i < sizeof state_magic; i++) {
        fixed(io, "magic", state_magic[i], 1u, NULL);
    }
    fixed(io, "format_version", COGMASTER_STATE_FORMAT_VERSION, 2u, NULL);
    fixed(io, "header_size", STATE_HEADER_SIZE, 2u, NULL);
    fixed(io, "total_size", total, 4u, NULL);
    /* SIZE, WRITE and RECORD see the current revision alone; only the older load's reading
       passes start the range lower. */
    (void)cogmaster__sio_field(io, "behaviour_revision", COGMASTER_BEHAVIOUR_REVISION, 4u,
                               io->older ? COGMASTER_STATE_OLDEST_BEHAVIOUR
                                         : COGMASTER_BEHAVIOUR_REVISION,
                               COGMASTER_BEHAVIOUR_REVISION, NULL);
    /* Informational: any API version a host saved loads, so an API bump never
       orphans a state. Only an impossible zero is refused; format and
       behaviour remain the version keys. */
    (void)cogmaster__sio_field(io, "api_version", COGMASTER_API_VERSION, 4u, 1u, UINT32_MAX, NULL);
    /* The resolved profile, then a zero byte. A state
       loads only into an instance of the same profile, so the frame length
       below is the instance's. */
    fixed(io, "machine", m->machine, 1u, &m->machine);
    fixed(io, "region", m->region, 1u, &m->region);
    fixed(io, "tv", m->tv, 1u, &m->tv);
    fixed(io, "video_mode", m->video_mode, 1u, &m->video_mode);
    /* The CRC-32 of the image after any copier header: 0 for the test
       card. The cartridge's own fields are reviewed, not visited, because the
       image is the media rather than state. */
    fixed(io, "rom_crc32", m->cart.crc32, 4u, NULL);
    /* Checked against the body before VALIDATE runs; any value passes here. */
    (void)cogmaster__sio_field(io, "body_crc32", 0u, 4u, 0u, UINT32_MAX, NULL);
    struct state_time time;
    time.frame = cogmaster__sio_u64(io, "frame", &m->frame, 0u, STATE_FRAME_MAX);
    time.ticks = cogmaster__sio_u64(io, "ticks", &m->ticks, 0u, STATE_TICKS_MAX);
    /* Every test-card frame is exactly one frame of ticks; a frame of a
       cartridge or a BIOS-only boot starts at most one step late, its
       overshoot. */
    uint64_t start = time.frame * cogmaster__frame_ticks(m);
    if (m->cart.rom == NULL && m->bios.size == 0u) {
        cogmaster__sio_check(io, time.ticks == start);
    } else {
        cogmaster__sio_check(io, time.ticks >= start);
    }
    /* Attached at load and never changed, so a state loads only into an
       instance with the same FM unit. */
    fixed(io, "fm_unit", m->fm_unit, 1u, &m->fm_unit);
    /* The boot mode and the CRC-32 of the BIOS (0 under fast boot) tie a state to the firmware it
       ran under, as the ROM CRC-32 ties it to the cartridge. The BIOS bytes are never visited by
       a state pass. */
    fixed(io, "boot", m->bios.size != 0u ? 1u : 0u, 1u, NULL);
    fixed(io, "bios_crc32", m->bios.size != 0u ? m->bios.crc32 : 0u, 4u, NULL);
    for (uint32_t i = 0; i < H_RESERVED_SIZE; i++) {
        fixed(io, "reserved", 0u, 1u, NULL);
    }
    return time;
}

static void counters_io(struct cogmaster__sio *io, struct cogmaster__counters *c)
{
    cogmaster__sio_u32(io, "lag_frames", &c->lag_frames, 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "open_bus_reads", &c->open_bus_reads, 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "audio_dropped", &c->audio_dropped, 0u, UINT32_MAX);
}

/* A line is at most 313 long (PAL) and 342 dots wide (ARCHITECTURE
   section 2). */
#define FAULT_LINE_MAX 312u
#define FAULT_DOT_MAX 341u

/* The (device, kind) pairs a running core can record: the call sites of
   cogmaster__bus_fault and cogmaster__bus_ed_undefined. ROM_WRITE has no call
   site and is not here. A re-sealed hostile state cannot name another pair,
   however valid its checksum. */
static const struct state_fault_pair {
    uint8_t device, kind;
} state_fault_pairs[] = {
    {COGMASTER__DEVICE_CPU, COGMASTER__FAULT_ED_UNDEFINED},
    {COGMASTER__DEVICE_CART, COGMASTER__FAULT_UNMAPPED_WRITE},
    {COGMASTER__DEVICE_RAM, COGMASTER__FAULT_UNMAPPED_WRITE},
    {COGMASTER__DEVICE_RAM, COGMASTER__FAULT_UNMAPPED_READ},
    {COGMASTER__DEVICE_CART, COGMASTER__FAULT_UNMAPPED_READ},
    {COGMASTER__DEVICE_MAPPER, COGMASTER__FAULT_MAPPER_RANGE},
    {COGMASTER_FAULT_DEVICE_VDP, COGMASTER_FAULT_KIND_UNSUPPORTED_VIDEO_MODE},
};

static void fault_io(struct cogmaster__sio *io, cogmaster *m, struct state_time time)
{
    struct cogmaster__fault *f = &m->fault;
    uint32_t present = cogmaster__sio_u32(io, "fault_present", &m->fault_present, 0u, 1u);
    uint64_t frame = cogmaster__sio_u64(io, "fault_frame", &f->frame, 0u, STATE_FRAME_MAX);
    uint32_t line = cogmaster__sio_u32(io, "fault_line", &f->line, 0u, FAULT_LINE_MAX);
    uint32_t dot = cogmaster__sio_u32(io, "fault_dot", &f->dot, 0u, FAULT_DOT_MAX);
    uint16_t pc = cogmaster__sio_u16(io, "fault_pc", &f->pc, 0u, UINT16_MAX);
    uint16_t addr = cogmaster__sio_u16(io, "fault_addr", &f->addr, 0u, UINT16_MAX);
    uint8_t opcode = cogmaster__sio_u8(io, "fault_opcode", &f->opcode, 0u, UINT8_MAX);
    uint8_t width = cogmaster__sio_u8(io, "fault_width", &f->width, 0u, UINT8_MAX);
    uint8_t device = cogmaster__sio_u8(io, "fault_device", &f->device, 0u, UINT8_MAX);
    uint8_t kind = cogmaster__sio_u8(io, "fault_kind", &f->kind, 0u, UINT8_MAX);
    /* With no fault recorded every field is zero. A recorded fault is one the
       core can produce: a table pair, a byte-wide access and a frame at or
       before the saved one. */
    cogmaster__sio_check(io, present != 0u || (frame | line | dot | pc | addr | opcode | width |
                                               device | kind) == 0u);
    if (present != 0u) {
        int known = 0;
        for (uint32_t i = 0u; i < sizeof state_fault_pairs / sizeof state_fault_pairs[0]; i++) {
            if (state_fault_pairs[i].device == device && state_fault_pairs[i].kind == kind) {
                known = 1;
            }
        }
        cogmaster__sio_check(io, width == 8u);
        cogmaster__sio_check(io, frame <= time.frame);
        cogmaster__sio_check(io, known);
    }
}

/* Returns /INT as saved, for the VDP's cross check. */
static uint8_t z80_io(struct cogmaster__sio *io, struct cogmaster__z80 *z)
{
    for (uint32_t i = 0; i < COGMASTER__Z80_REGS; i++) {
        cogmaster__sio_u8(io, "z80_reg", &z->reg[i], 0u, UINT8_MAX);
    }
    cogmaster__sio_u16(io, "z80_pc", &z->pc, 0u, UINT16_MAX);
    cogmaster__sio_u16(io, "z80_sp", &z->sp, 0u, UINT16_MAX);
    cogmaster__sio_u16(io, "z80_wz", &z->wz, 0u, UINT16_MAX);
    cogmaster__sio_u8(io, "z80_i", &z->i, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "z80_r", &z->r, 0u, UINT8_MAX);
    uint8_t iff1 = cogmaster__sio_u8(io, "z80_iff1", &z->iff1, 0u, 1u);
    cogmaster__sio_u8(io, "z80_iff2", &z->iff2, 0u, 1u);
    cogmaster__sio_u8(io, "z80_im", &z->im, 0u, 2u);
    cogmaster__sio_u8(io, "z80_q", &z->q, 0u, UINT8_MAX);
    uint8_t p = cogmaster__sio_u8(io, "z80_p", &z->p, 0u, 1u);
    uint8_t ei = cogmaster__sio_u8(io, "z80_ei", &z->ei, 0u, 1u);
    uint8_t idx = cogmaster__sio_u8(io, "z80_idx", &z->idx, 0u, COGMASTER__Z80_IDX_IY);
    uint8_t halted = cogmaster__sio_u8(io, "z80_halted", &z->halted, 0u, 1u);
    uint8_t int_line = cogmaster__sio_u8(io, "z80_int_line", &z->int_line, 0u, 1u);
    cogmaster__sio_u8(io, "z80_nmi_pending", &z->nmi_pending, 0u, 1u);
    /* A prefix is a step of its own that clears the EI and LD A,I/R marks,
       and the step that consumes it clears it again, so HALT, EI or LD A,I/R
       never leaves one pending; EI sets IFF1 in the same step that sets its
       mark (z80.c). A halted CPU with a prefix pending would never accept
       /INT or NMI again. */
    cogmaster__sio_check(io, idx == COGMASTER__Z80_IDX_NONE || (halted | ei | p) == 0u);
    cogmaster__sio_check(io, ei == 0u || iff1 != 0u);
    return int_line;
}

/* The deadline is the end of the frame the header's frame count is in, the
   ticks have not passed it, the beam's stamp is at most one step behind
   them, and the beam is where that stamp puts it. */
static void bus_io(struct cogmaster__sio *io, cogmaster *m, struct state_time time)
{
    struct cogmaster__bus *b = &m->bus;
    uint64_t frame_ticks = cogmaster__frame_ticks(m);
    uint64_t deadline = cogmaster__sio_u64(io, "bus_deadline", &b->deadline, frame_ticks,
                                           STATE_TICKS_MAX + frame_ticks);
    uint64_t at = cogmaster__sio_u64(io, "bus_at", &b->at, 0u, STATE_TICKS_MAX);
    uint32_t line =
        cogmaster__sio_u32(io, "bus_line", &b->line, 0u, cogmaster__frame_lines(m) - 1u);
    uint32_t t = cogmaster__sio_u32(io, "bus_t", &b->t, 0u, STATE_T_MAX);
    cogmaster__sio_u16(io, "bus_op_pc", &b->op_pc, 0u, UINT16_MAX);
    cogmaster__sio_u8(io, "bus_op", &b->op, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "bus_data", &b->data, 0u, UINT8_MAX);
    cogmaster__sio_check(io, deadline == (time.frame + 1u) * frame_ticks);
    cogmaster__sio_check(io, time.ticks < deadline);
    cogmaster__sio_check(io, at <= time.ticks && time.ticks - at <= STATE_STEP_TICKS_MAX);
    /* The beam is where at puts it, so the frame interrupt stays on the
       frame deadline and the counters agree with ticks. Any at that passes
       the checks above lies within one frame of the frame's start. */
    cogmaster__sio_check(io, line * (STATE_T_MAX + 1u) + t ==
                                 cogmaster__bus_beam_at(m, time.frame, at));
}

/* Status flags are bits 7-5; the 14-bit address; codes 0 to 3 (SMS-VDP
   section 2). Each independent pending source is gated by its enable. */
#define STATE_VDP_FLAGS 0xE0u
#define STATE_VDP_ADDR_MAX 0x3FFFu
#define STATE_VDP_CODE_MAX 3u

static uint8_t vdp_io(struct cogmaster__sio *io, struct cogmaster__vdp *v, uint8_t int_line,
                      int native, int tms)
{
    uint8_t height = cogmaster__sio_u8(io, "vdp_height", &v->height, 192u, 240u);
    cogmaster__sio_check(io, height == 192u || height == 224u || height == 240u);
    /* The TMS9918A is a 192-line part: it cannot name another geometry. */
    cogmaster__sio_check(io, !tms || height == 192u);
    uint8_t r0 = 0u, r1 = 0u;
    /* The masks a TMS9918A register write keeps (vdp.c; MAME tms9928a.cpp): R8-R10 do not exist. */
    static const uint8_t tms_keeps[8] = {0x03u, 0xFBu, 0x0Fu, 0xFFu, 0x07u, 0x7Fu, 0x07u, 0xFFu};
    for (uint32_t i = 0; i < COGMASTER__VDP_REGS; i++) {
        uint8_t r = cogmaster__sio_u8(io, "vdp_reg", &v->reg[i], 0u, UINT8_MAX);
        r1 = i == 1u ? r : r1;
        r0 = i == 0u ? r : r0;
        uint8_t keep = i < 8u ? tms_keeps[i] : 0u;
        cogmaster__sio_check(io, !tms || (r & (uint8_t)~keep) == 0u);
    }
    uint8_t status = cogmaster__sio_u8(io, "vdp_status", &v->status, 0u, STATE_VDP_FLAGS);
    cogmaster__sio_u8(io, "vdp_latch", &v->latch, 0u, 1u);
    cogmaster__sio_u8(io, "vdp_first", &v->first, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "vdp_code", &v->code, 0u, STATE_VDP_CODE_MAX);
    cogmaster__sio_u16(io, "vdp_addr", &v->addr, 0u, STATE_VDP_ADDR_MAX);
    cogmaster__sio_u16(io, "vdp_vline", &v->vline, 0u, 262u);
    cogmaster__sio_u8(io, "vdp_buffer", &v->buffer, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "vdp_pause", &v->pause, 0u, 1u);
    cogmaster__sio_u8(io, "vdp_line_counter", &v->line_counter, 0u, UINT8_MAX);
    uint8_t pending = cogmaster__sio_u8(io, "vdp_line_pending", &v->line_pending, 0u, 1u);
    uint8_t h = cogmaster__sio_u8(io, "vdp_hcounter", &v->hcounter, 0u, UINT8_MAX);
    uint8_t held = cogmaster__sio_u8(io, "vdp_hheld", &v->hheld, 0u, 1u);
    cogmaster__sio_check(io, (!held && h == 0u) || (held && (h <= 0x93u || h >= 0xE9u)));
    cogmaster__sio_u8(io, "vdp_hscroll", &v->hscroll, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "vdp_vscroll", &v->vscroll, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "vdp_display", &v->display, 0u, 1u);
    cogmaster__sio_u8(io, "sprite_line", &v->sprite_line, 0u, COGMASTER__FIELD_MAX_H);
    uint8_t count = cogmaster__sio_u8(io, "sprite_count", &v->sprite_count, 0u, 8u);
    uint8_t scanned = cogmaster__sio_u8(io, "sprite_scanned", &v->sprite_scanned, 0u, 64u);
    cogmaster__sio_check(io, count <= scanned);
    cogmaster__sio_u8(io, "sprite_zoom", &v->sprite_zoom, 0u, 1u);
    cogmaster__sio_u8(io, "sprite_shift", &v->sprite_shift, 0u, 1u);
    /* Two meanings: in mode 4 a 0 or 1 flag, in Graphics I and II 0 or the fifth match's SAT index
       plus 1 (1 to 32). The field takes the wider range; the class check below narrows it. */
    uint8_t overflow = cogmaster__sio_u8(io, "sprite_overflow", &v->sprite_overflow, 0u, 32u);
    /* Rows and colour bytes are bounded for the selected slots only: a slot past the count keeps
       what an earlier scan of the other class left, and nothing reads it. */
    uint8_t row_max = 0u, attr_or = 0u;
    for (uint32_t i = 0u; i < 8u; i++) {
        cogmaster__sio_u8(io, "sprite_x", &v->sprite[i].x, 0u, UINT8_MAX);
        cogmaster__sio_u8(io, "sprite_tile", &v->sprite[i].tile, 0u, UINT8_MAX);
        uint8_t row = cogmaster__sio_u8(io, "sprite_row", &v->sprite[i].row, 0u, 15u);
        uint8_t attr = cogmaster__sio_u8(io, "sprite_attr", &v->sprite[i].attr, 0u, 0x8Fu);
        if (i < count) {
            row_max = row > row_max ? row : row_max;
            attr_or |= attr;
        }
    }
    cogmaster__sio_u8(io, "cram_latch", &v->cram_latch, 0u, UINT8_MAX);
    for (uint32_t i = 0; i < COGMASTER__CRAM_SIZE; i++) {
        cogmaster__sio_u8(io, "vdp_cram", &v->cram[i], 0u, native && (i & 1u) ? 15u : UINT8_MAX);
    }
    for (uint32_t i = 0; i < COGMASTER__VRAM_SIZE; i++) {
        cogmaster__sio_u8(io, "vdp_vram", &v->vram[i], 0u, UINT8_MAX);
    }
    uint8_t legacy = cogmaster__sio_u8(io, "sprite_legacy", &v->sprite_legacy, 0u, 1u);
    uint8_t size = cogmaster__sio_u8(io, "sprite_size", &v->sprite_size, 0u, 1u);
    uint8_t fifth = cogmaster__sio_u8(io, "vdp_fifth_index", &v->fifth_index, 0u, 31u);
    /* A legacy fifth match is only recorded by the read that found it, and the scan stops there, so
       overflow (SAT index plus 1) equals scanned; mode 4 still needs the slots full and one read
       beyond them. With bit 6 clear nothing is latched (SMS-VDP section 7). */
    cogmaster__sio_check(io, count <= (legacy ? 4u : 8u));
    cogmaster__sio_check(io, scanned <= (legacy ? 32u : 64u));
    cogmaster__sio_check(io, row_max <= (legacy && size ? 15u : 7u));
    cogmaster__sio_check(io, legacy ? (attr_or & 0x70u) == 0u : attr_or == 0u);
    cogmaster__sio_check(io, overflow <= (legacy ? 32u : 1u));
    cogmaster__sio_check(io, !overflow || (legacy ? count == 4u && overflow == scanned
                                                  : count == 8u && scanned >= 9u));
    cogmaster__sio_check(io, (status & 0x40u) != 0u || fifth == 31u);
    cogmaster__sio_check(io, (status & ~STATE_VDP_FLAGS) == 0u);
    cogmaster__sio_check(io, int_line ==
                                 (((status >> 7) & (r1 >> 5) & 1u) | (pending & (r0 >> 4) & 1u)));
    return height;
}

static void ram_io(struct cogmaster__sio *io, cogmaster *m)
{
    /* The length is fixed by the machine at load and saved in the body; the
       visitor compares the saved value against the instance's and the loop uses
       the instance's. VALIDATE refuses a body whose ram_length is not the target
       profile's before APPLY copies any RAM. */
    fixed(io, "ram_length", m->ram_length, 2u, NULL);
    for (uint32_t i = 0; i < m->ram_length; i++) {
        uint8_t v = cogmaster__sio_u8(io, "ram", &m->ram[i], 0u, UINT8_MAX);
        /* A Survivors board's 32 KiB answers $C000-$FFFF, so the console's RAM stays as power-on
           left it. The first release with the Megacart had no such window and kept a game's RAM
           here, where nothing would read it now (docs/states.md). */
        cogmaster__sio_check(io, !cogmaster__survivors(m) || v == 0u);
    }
}

/* The 93C46 of the Sega EEPROM board: phase 0 to 4 (idle, command, data in, read,
   command complete), the bit count within the phase, the flags b0 to b4. Chip
   select low (flag b2) means idle with count 0, and the bits taken never pass the
   phase's width: 7 after the start bit in a command (the 8th completes it), 15 in
   data in and in a read (the 16th wraps the count), none in the other phases. Data
   Out low (b0) only in a read, which holds a READ opcode; data in holds WRITE or
   WRAL; a program waits (b4) only after a complete WRITE, ERASE, WRAL or ERAL with
   writes enabled (b1). */
static void eeprom_io(struct cogmaster__sio *io, struct cogmaster__eeprom *e)
{
    cogmaster__sio_u8(io, "eeprom_last", &e->last, 0u, UINT8_MAX);
    uint8_t phase = cogmaster__sio_u8(io, "eeprom_phase", &e->phase, 0u, 4u);
    uint8_t count = cogmaster__sio_u8(io, "eeprom_count", &e->count, 0u, 15u);
    uint8_t cmd = cogmaster__sio_u8(io, "eeprom_cmd", &e->cmd, 0u, UINT8_MAX);
    cogmaster__sio_u16(io, "eeprom_data", &e->data, 0u, UINT16_MAX);
    uint8_t flags = cogmaster__sio_u8(io, "eeprom_flags", &e->flags, 0u, 0x1Fu);
    uint8_t op = (uint8_t)(cmd >> 6), ext = (uint8_t)(cmd >> 4);
    cogmaster__sio_check(io, phase == 1u || phase == 2u || phase == 3u || count == 0u);
    cogmaster__sio_check(io, phase != 1u || count <= 7u);
    cogmaster__sio_check(io, (flags & 4u) != 0u || (phase == 0u && count == 0u));
    cogmaster__sio_check(io, (flags & 1u) == 0u || phase == 3u);
    cogmaster__sio_check(io, phase != 3u || op == 2u);
    cogmaster__sio_check(io, phase != 2u || op == 1u || ext == 1u);
    cogmaster__sio_check(io, (flags & 0x10u) == 0u || (phase == 4u && (flags & 2u) != 0u &&
                                                       op != 2u && ext != 0u && ext != 3u));
}

/* Which boards keep the six 8 KiB bank registers and the two raw bytes the state visitor saves.
   The table is indexed by board and sized by the board count, so a board appended after 188-in-1
   fails the assertion below until it is classified here: an omission cannot be silent. */
static const uint8_t mapper_bank8_boards[] = {
    [COGMASTER__BOARD_KOREAN] = 1u,       [COGMASTER__BOARD_KOREAN_NB] = 1u,
    [COGMASTER__BOARD_HICOM] = 1u,        [COGMASTER__BOARD_ZEMINA] = 1u,
    [COGMASTER__BOARD_NEMESIS] = 1u,      [COGMASTER__BOARD_4PAK] = 1u,
    [COGMASTER__BOARD_JANGGUN] = 1u,      [COGMASTER__BOARD_SEOJIN] = 1u,
    [COGMASTER__BOARD_KOREAN_188] = 1u,   [COGMASTER__BOARD_MULTICART] = 0u,
    [COGMASTER__BOARD_CARDCATCHER] = 0u,  [COGMASTER__BOARD_BASIC_L3] = 0u,
    [COGMASTER__BOARD_MUSIC_EDITOR] = 0u, [COGMASTER__BOARD_TEREBI] = 0u,
};
_Static_assert(sizeof mapper_bank8_boards / sizeof mapper_bank8_boards[0] == COGMASTER__BOARD_COUNT,
               "a board appended after 188-in-1 must be classified in mapper_bank8_boards");

/* The board is the image's, so only its own value loads. Each bank is below
   the page count, and the Codemasters board keeps only its RAM bit; the Sega
   EEPROM board keeps the window bit and the reset bit, and the Megacart its
   whole block latch. */
static void mapper_io(struct cogmaster__sio *io, cogmaster *m)
{
    struct cogmaster__mapper *p = &m->mapper;
    uint32_t board = m->cart.board;
    fixed(io, "mapper_board", board, 1u, &m->cart.board);
    uint8_t ctrl_max = board == COGMASTER__BOARD_SEGA          ? UINT8_MAX
                       : board == COGMASTER__BOARD_CODEMASTERS ? 0x80u
                       : board == COGMASTER__BOARD_SEGA_EEPROM ? 0x88u
                       : board == COGMASTER__BOARD_MEGACART    ? UINT8_MAX
                       : board == COGMASTER__BOARD_MULTICART   ? UINT8_MAX
                       : board == COGMASTER__BOARD_TEREBI      ? UINT8_MAX
                                                               : 0u;
    uint8_t ctrl = cogmaster__sio_u8(io, "mapper_ctrl", &p->ctrl, 0u, ctrl_max);
    uint8_t bank_max = (uint8_t)(m->cart.pages != 0u ? m->cart.pages - 1u : 0u);
    for (uint32_t i = 0; i < 3u; i++) {
        cogmaster__sio_u8(io, "mapper_bank", &p->bank[i], 0u, bank_max);
    }
    /* Janggun's bank8 holds the raw register byte, so its bound is UINT8_MAX and the reverse bit
       (bit 7) survives VALIDATE; every other board keeps twice the page count minus one. Seo Jin's
       game select is raw[0], saved by the same loop, and its three 16 KiB banks are the bank[]
       array every board saves. 188-in-1's base register is raw[0] and its six banks are bank8[6],
       both already saved and bounded. */
    int korean_banks = board < COGMASTER__BOARD_COUNT && mapper_bank8_boards[board] != 0u;
    if (korean_banks) {
        uint8_t bank8_max = board == COGMASTER__BOARD_JANGGUN
                                ? UINT8_MAX
                                : (uint8_t)(m->cart.pages != 0u ? 2u * m->cart.pages - 1u : 0u);
        for (uint32_t i = 0; i < 6u; i++) {
            cogmaster__sio_u8(io, "mapper_bank8", &p->bank8[i], 0u, bank8_max);
        }
        for (uint32_t i = 0; i < 2u; i++) {
            cogmaster__sio_u8(io, "mapper_raw", &p->raw[i], 0u, UINT8_MAX);
        }
    }
    if (board == COGMASTER__BOARD_SEGA_EEPROM) {
        eeprom_io(io, &m->eeprom);
    }
    /* The generation is a host-visible counter, not state: a load restores the
       old persistent bytes and advances it once only when those bytes differ
       from the ones they replace. An identical rewind leaves it alone, so a
       host flush does not rewrite the save file every frame. */
    uint32_t span = cogmaster__battery_length(m);
    int changed = 0;
    for (uint32_t i = 0; i < m->cart.ram_size; i++) {
        uint8_t old = m->cart.ram[i];
        /* The cartridge RAM is state, but it lives in the allocator buffer the
           cartridge points at, not in the instance, so RECORD gives it no
           instance address. */
        uint8_t x = (uint8_t)cogmaster__sio_field(io, "cart_ram", old, 1u, 0u, UINT8_MAX, NULL);
        if (io->mode == COGMASTER__SIO_APPLY) {
            m->cart.ram[i] = x;
        }
        if (io->mode == COGMASTER__SIO_APPLY && i < span && m->cart.ram[i] != old) {
            changed = 1;
        }
    }
    if (io->mode == COGMASTER__SIO_APPLY && span != 0u && changed) {
        m->cart.generation++;
    }
    cogmaster__sio_check(io, board != COGMASTER__BOARD_CODEMASTERS || (ctrl & 0x7Fu) == 0u);
    cogmaster__sio_check(io, board != COGMASTER__BOARD_SEGA_EEPROM || (ctrl & 0x77u) == 0u);
}

/* The memory-control latch, which every value a $3E write can reach: the Game
   Gear in native mode decodes $3E too, because the BIOS writes it to disable
   itself, so its value is not fixed by the hand-off. Its $05 keeps no status
   flag. The SG-1000 family decodes neither $3E nor $3F and has no glasses
   latch, so its memory control, I/O control and glasses stay at the values the
   hand-off and reset leave (MAME sg1000.cpp). */
static uint8_t io_io(struct cogmaster__sio *io, cogmaster *m)
{
    struct cogmaster__io *p = &m->io;
    int sg = cogmaster__tms(m);
    uint8_t mem_ctrl = cogmaster__sio_u8(io, "io_mem_ctrl", &p->mem_ctrl, 0u, UINT8_MAX);
    uint8_t io_ctrl = cogmaster__sio_u8(io, "io_ctrl", &p->io_ctrl, 0u, UINT8_MAX);
    for (uint32_t i = 0; i < 6u; i++) {
        uint8_t v = cogmaster__sio_u8(io, "io_gg", &p->gg[i], 0u, UINT8_MAX);
        cogmaster__sio_check(io, i != 4u || (v & 0x07u) == 0u);
    }
    /* The audio control, which only the FM unit's $F2 writes, within the bits the unit keeps. */
    uint8_t audio_ctrl =
        cogmaster__sio_u8(io, "io_audio_ctrl", &p->audio_ctrl, 0u, (uint8_t)m->fm_mask);
    /* The glasses eye is only ever set by a write, together with the eye the frame reports, and a
       Game Gear never records one. */
    uint8_t eye = cogmaster__sio_u8(io, "io_glasses", &p->glasses, 0u, 2u);
    uint8_t eye_frame = cogmaster__sio_u8(io, "io_glasses_frame", &p->glasses_frame, 0u, 2u);
    /* The SC-3000's PPI: the control word and the three latches, saved on every machine because
       io_io runs for every machine; a non-TMS profile only ever holds the reset values. */
    cogmaster__sio_u8(io, "io_ppi_control", &p->ppi.control, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "io_ppi_a", &p->ppi.a, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "io_ppi_b", &p->ppi.b, 0u, UINT8_MAX);
    cogmaster__sio_u8(io, "io_ppi_c", &p->ppi.c, 0u, UINT8_MAX);
    cogmaster__sio_check(io, eye_frame == 0u || eye != 0u);
    cogmaster__sio_check(io, (m->machine != COGMASTER_MACHINE_GG && !sg) ||
                                 (eye == 0u && eye_frame == 0u));
    /* The SG-1000 family's undecoded $3E/$3F leave the hand-off's $AB and reset's $FF in place. */
    cogmaster__sio_check(io, !sg || mem_ctrl == 0xABu);
    cogmaster__sio_check(io, !sg || io_ctrl == 0xFFu);
    return audio_ctrl;
}

/* The cadence phase is a fraction of a sample, below the modulus of the
   instance's TV (synth.c). The synthesis is saved with it: the ring slots at
   and after the head (an event lands at most a sample past the frame's end, so
   32 hold every pending tap), the integrator, the DC estimate, the head and
   each source's level and gained level. State is saved between frames, so the
   other ring slots are empty and are zeroed on load. The bounds come from the
   kernel table and the mixer gains (synth.c): a slot and the integrator stay
   inside 2^56, the DC estimate inside its share of it, a gained level inside
   the largest the profile's gain allows; a Master System has one output, so
   the second channel is zero. The undrained PCM and the trace log are the
   host's queue, not state: loading a state discards the PCM so the next frame
   does not count it as dropped. */
static void synth_io(struct cogmaster__sio *io, cogmaster *m, uint32_t fm_levels[2])
{
    struct cogmaster__synth *s = &m->synth;
    uint32_t mod = (m->tv == COGMASTER_TV_PAL && !cogmaster__tms(m)) ? COGMASTER__AUDIO_MOD_PAL
                                                                     : COGMASTER__AUDIO_MOD_NTSC;
    cogmaster__sio_u32(io, "synth_phase", &s->phase, 0u, mod - 1u);
    if (io->mode == COGMASTER__SIO_APPLY) {
        memset(s->ring, 0, sizeof s->ring);
    }
    uint32_t head = cogmaster__sio_u32(io, "synth_head", &s->head, 0u, COGMASTER__SYNTH_RING - 1u);
    uint32_t channels = m->machine == COGMASTER_MACHINE_GG ? 2u : 1u;
    for (uint32_t ch = 0u; ch < 2u; ch++) {
        int ok = ch < channels;
        int64_t slot_max = ok ? COGMASTER__SYNTH_SLOT_MAX : 0;
        int64_t integ_max = ok ? COGMASTER__SYNTH_INTEG_MAX : 0;
        int64_t dc_max = ok ? COGMASTER__SYNTH_DC_MAX : 0;
        cogmaster__sio_i64(io, "synth_integ", &s->integ[ch], -integ_max, integ_max);
        cogmaster__sio_i64(io, "synth_dc", &s->dc[ch], -dc_max, dc_max);
        for (uint32_t i = 0u; i < COGMASTER__SYNTH_SAVED; i++) {
            int64_t *slot = &s->ring[ch][(head + i) & (COGMASTER__SYNTH_RING - 1u)];
            cogmaster__sio_i64(io, "synth_ring", slot, -slot_max, slot_max);
        }
    }
    /* Sources 5 and 6 are the FM unit's: its sum as 16 bits and the control it leaves. */
    const uint32_t level_max[COGMASTER__SYNTH_SOURCES] = {
        0x1Fu, 0x1Fu, 0x1Fu, 0x1Fu, 0xFFu, m->fm_unit ? 0xFFFFu : 0u, m->fm_mask};
    for (uint32_t src = 0u; src < COGMASTER__SYNTH_SOURCES; src++) {
        uint32_t level = cogmaster__sio_u32(io, "synth_level", &s->level[src], 0u, level_max[src]);
        if (src >= 5u) {
            fm_levels[src - 5u] = level;
        }
        uint32_t gmax = cogmaster__synth_gained_max(m, src);
        for (uint32_t ch = 0u; ch < 2u; ch++) {
            cogmaster__sio_u32(io, "synth_gained", &s->gained[src][ch], 0u,
                               ch < channels ? gmax : 0u);
        }
    }
    if (io->mode == COGMASTER__SIO_APPLY) {
        s->pcm_frames = 0u;
        s->pcm_read = 0u;
        /* A load discards the timeline the trace log describes, as it discards
           the PCM: nothing from before the load may reach a draining host. */
        s->trace_pending = 0u;
        s->trace_dropped = 0u;
    }
}

/* The PSG. The step origin is a step tick, so a multiple of 48 and at most
   the tick count; the chip runs lazily from it, so a loaded origin more than a
   frame (plus the longest instruction and a step) behind the tick count would
   make the next catch-up run far past one frame's steps and is refused. A tone
   period is at most its register's 10 bits (0 to 1023); the tone counter is at
   most 1023 on the integrated SMS/GG chip and at most $400 on the SG-1000's
   discrete SN76489AN, whose period-0 reload is $400; the noise rate counter is
   at most 64 on the integrated chip and $400 on the discrete one, whose mode-3
   reload is tone 2's period (0 -> $400); and the shift
   register is at most UINT16_MAX on the integrated chip and 0x7FFF on the
   discrete one's 15-bit register (SMS-AUDIO section 2.1; MAME sn76496.cpp). The
   shift register is never 0: it resets to $8000 ($4000 on SG) and feeds back
   from bit 0, so a zero register would stay silent for ever. The latch names
   one of 8 registers. */
#define STATE_PSG_STEP 48u
static void psg_io(struct cogmaster__sio *io, cogmaster *m, struct state_time time)
{
    struct cogmaster__psg *p = &m->psg;
    int tms = cogmaster__tms(m);
    uint64_t at = cogmaster__sio_u64(io, "psg_at", &p->at, 0u, STATE_TICKS_MAX);
    for (uint32_t i = 0u; i < 3u; i++) {
        cogmaster__sio_u16(io, "psg_period", &p->period[i], 0u, 1023u);
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        uint16_t max = i < 3u ? (tms ? 0x400u : 1023u) : (tms ? 0x400u : 64u);
        cogmaster__sio_u16(io, "psg_counter", &p->counter[i], 0u, max);
    }
    uint16_t lfsr = cogmaster__sio_u16(io, "psg_lfsr", &p->lfsr, 0u, tms ? 0x7FFFu : UINT16_MAX);
    for (uint32_t i = 0u; i < 4u; i++) {
        cogmaster__sio_u8(io, "psg_out", &p->out[i], 0u, 1u);
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        cogmaster__sio_u8(io, "psg_att", &p->att[i], 0u, 15u);
    }
    cogmaster__sio_u8(io, "psg_noise", &p->noise, 0u, 7u);
    cogmaster__sio_u8(io, "psg_noise_div", &p->noise_div, 0u, 1u);
    cogmaster__sio_u8(io, "psg_latch", &p->latch, 0u, 7u);
    cogmaster__sio_check(io, lfsr != 0u);
    cogmaster__sio_check(io, at % STATE_PSG_STEP == 0u && at <= time.ticks);
    cogmaster__sio_check(io, time.ticks - at <= (uint64_t)cogmaster__frame_ticks(m) +
                                                    STATE_STEP_TICKS_MAX + STATE_PSG_STEP);
}

/* A signed field of width bytes inside [min, max]. It rides the unsigned machinery with half
   the width's range added, so the stored value and its bounds compare as unsigned and no
   signed shift or overflow is involved. */
static int32_t signed_field(struct cogmaster__sio *io, const char *name, int32_t v, uint32_t width,
                            int32_t min, int32_t max, const void *addr)
{
    int64_t bias = INT64_C(1) << (8u * width - 1u);
    uint64_t u = cogmaster__sio_field(io, name, (uint64_t)(v + bias), width, (uint64_t)(min + bias),
                                      (uint64_t)(max + bias), addr);
    return (int32_t)((int64_t)u - bias);
}

static int32_t i16_io(struct cogmaster__sio *io, const char *name, int16_t *v, int32_t min,
                      int32_t max)
{
    int32_t x = signed_field(io, name, *v, 2u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = (int16_t)x;
    }
    return x;
}

/* The user instrument, patches 0 (modulator) and 1 (carrier); the carrier's total level and
   feedback are never written, so they stay 0. Every field indexes a table or a shift, so each
   is held to the bits a register write can give it. */
static void opll_patch_io(struct cogmaster__sio *io, struct cogmaster__opll_patch *p, int carrier)
{
    cogmaster__sio_u8(io, "opll_patch_tl", &p->tl, 0u, carrier ? 0u : 63u);
    cogmaster__sio_u8(io, "opll_patch_fb", &p->fb, 0u, carrier ? 0u : 7u);
    cogmaster__sio_u8(io, "opll_patch_eg", &p->eg, 0u, 1u);
    cogmaster__sio_u8(io, "opll_patch_ml", &p->ml, 0u, 15u);
    cogmaster__sio_u8(io, "opll_patch_ar", &p->ar, 0u, 15u);
    cogmaster__sio_u8(io, "opll_patch_dr", &p->dr, 0u, 15u);
    cogmaster__sio_u8(io, "opll_patch_sl", &p->sl, 0u, 15u);
    cogmaster__sio_u8(io, "opll_patch_rr", &p->rr, 0u, 15u);
    cogmaster__sio_u8(io, "opll_patch_kr", &p->kr, 0u, 1u);
    cogmaster__sio_u8(io, "opll_patch_kl", &p->kl, 0u, 3u);
    cogmaster__sio_u8(io, "opll_patch_am", &p->am, 0u, 1u);
    cogmaster__sio_u8(io, "opll_patch_pm", &p->pm, 0u, 1u);
    cogmaster__sio_u8(io, "opll_patch_ws", &p->ws, 0u, 1u);
}

/* One operator slot: the registers' effect and the values derived from them, which a load
   must not recompute (the first sample would change). It returns the instrument index as read,
   for the cross check against the voice's number. Bounds follow the tables the values
   index: the key scale table has 128 rows, the rate tables 4 and the shifts at most 13. The
   largest total level is the table's 112 plus twice the largest level, 63. */
#define STATE_OPLL_TLL_MAX 238u
#define STATE_OPLL_VOLUME_MAX 60u
static uint8_t opll_slot_io(struct cogmaster__sio *io, struct cogmaster__opll_slot *s)
{
    cogmaster__sio_u8(io, "opll_slot_type", &s->type, 0u, 3u);
    uint8_t patch =
        cogmaster__sio_u8(io, "opll_slot_patch", &s->patch, 0u, COGMASTER__OPLL_PATCHES - 1u);
    cogmaster__sio_u8(io, "opll_slot_ws", &s->ws, 0u, 1u);
    for (uint32_t i = 0u; i < 2u; i++) {
        i16_io(io, "opll_slot_output", &s->output[i], -(int32_t)COGMASTER__OPLL_DRUM_PEAK,
               (int32_t)COGMASTER__OPLL_DRUM_PEAK);
    }
    cogmaster__sio_u32(io, "opll_slot_pg_phase", &s->pg_phase, 0u, (1u << 19) - 1u);
    cogmaster__sio_u16(io, "opll_slot_pg_out", &s->pg_out, 0u, 1023u);
    cogmaster__sio_u8(io, "opll_slot_pg_keep", &s->pg_keep, 0u, 1u);
    uint16_t blk_fnum = cogmaster__sio_u16(io, "opll_slot_blk_fnum", &s->blk_fnum, 0u, 0xFFFu);
    uint16_t fnum = cogmaster__sio_u16(io, "opll_slot_fnum", &s->fnum, 0u, 0x1FFu);
    uint8_t blk = cogmaster__sio_u8(io, "opll_slot_blk", &s->blk, 0u, 7u);
    cogmaster__sio_u8(io, "opll_slot_eg_state", &s->eg_state, 0u, OPLL_DAMP);
    cogmaster__sio_u8(io, "opll_slot_volume", &s->volume, 0u, STATE_OPLL_VOLUME_MAX);
    cogmaster__sio_u8(io, "opll_slot_key_flag", &s->key_flag, 0u, 1u);
    cogmaster__sio_u8(io, "opll_slot_sus_flag", &s->sus_flag, 0u, 1u);
    cogmaster__sio_u16(io, "opll_slot_tll", &s->tll, 0u, STATE_OPLL_TLL_MAX);
    cogmaster__sio_u8(io, "opll_slot_rks", &s->rks, 0u, 15u);
    cogmaster__sio_u8(io, "opll_slot_eg_rate_h", &s->eg_rate_h, 0u, 15u);
    cogmaster__sio_u8(io, "opll_slot_eg_rate_l", &s->eg_rate_l, 0u, 3u);
    cogmaster__sio_u8(io, "opll_slot_eg_shift", &s->eg_shift, 0u, 13u);
    cogmaster__sio_u8(io, "opll_slot_eg_out", &s->eg_out, 0u, OPLL_EG_MUTE);
    cogmaster__sio_u8(io, "opll_slot_update", &s->update_requests, 0u, OPLL_UPDATE_ALL);
    /* The block and f-number are set together, so the pair of them is what the slot holds. */
    cogmaster__sio_check(io, (uint32_t)blk_fnum == ((uint32_t)blk << 9 | (uint32_t)fnum));
    return patch;
}

/* The YM2413 unit, present only with fm_unit. Every field of the chip but its slot-evaluation
   counter, and the nine voices' instrument numbers, are saved, the pointers of the original
   being indices here already. The chip's last sum and the synthesiser's last FM level are one
   value, and the control the synthesiser holds is the one the I/O ports hold. The next
   sample's tick is a multiple of 216 past the last frame's deadline and at most one sample
   past the tick count, which keeps the next catch-up to a frame's worth of samples. */
#define STATE_OPLL_SAMPLE_TICKS 216u
static void opll_io(struct cogmaster__sio *io, cogmaster *m, struct state_time time,
                    const uint32_t levels[2], uint8_t ctrl)
{
    struct cogmaster__opll *o = &m->opll;
    uint8_t reg14 = 0u;
    uint8_t reg15 = 0u;
    for (uint32_t i = 0u; i < 0x40u; i++) {
        uint8_t r = cogmaster__sio_u8(io, "opll_reg", &o->reg[i], 0u, UINT8_MAX);
        reg14 = i == 0x0Eu ? r : reg14;
        reg15 = i == 0x0Fu ? r : reg15;
    }
    uint8_t test = cogmaster__sio_u8(io, "opll_test_flag", &o->test_flag, 0u, UINT8_MAX);
    uint8_t rhythm = cogmaster__sio_u8(io, "opll_rhythm_mode", &o->rhythm_mode, 0u, 1u);
    cogmaster__sio_u8(io, "opll_lfo_am", &o->lfo_am, 0u, 13u);
    cogmaster__sio_u8(io, "opll_short_noise", &o->short_noise, 0u, 1u);
    cogmaster__sio_u8(io, "opll_latch", &o->latch, 0u, UINT8_MAX);
    cogmaster__sio_u32(io, "opll_key_status", &o->slot_key_status, 0u, (1u << 18) - 1u);
    cogmaster__sio_u32(io, "opll_eg_counter", &o->eg_counter, 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "opll_pm_phase", &o->pm_phase, 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "opll_am_phase", &o->am_phase, 0u, 210u * 64u - 1u);
    cogmaster__sio_u32(io, "opll_noise", &o->noise, 1u, (1u << 23) - 1u);
    int32_t sum = 0;
    int32_t held = signed_field(io, "opll_sum", o->sum, 4u, -(int32_t)COGMASTER__OPLL_SUM_ALL,
                                (int32_t)COGMASTER__OPLL_SUM_ALL, &o->sum);
    if (io->mode == COGMASTER__SIO_APPLY) {
        o->sum = held;
    }
    uint8_t numbers[9];
    for (uint32_t i = 0u; i < 9u; i++) {
        numbers[i] = cogmaster__sio_u8(io, "opll_patch_number", &o->patch_number[i], 0u, 18u);
    }
    for (uint32_t i = 0u; i < COGMASTER__OPLL_CHANNELS; i++) {
        int32_t peak = (int32_t)(i < 9u ? COGMASTER__OPLL_TONE_PEAK : COGMASTER__OPLL_DRUM_PEAK);
        sum += i16_io(io, "opll_ch_out", &o->ch_out[i], -peak, peak);
    }
    uint8_t patch[COGMASTER__OPLL_SLOTS];
    for (uint32_t i = 0u; i < COGMASTER__OPLL_SLOTS; i++) {
        patch[i] = opll_slot_io(io, &o->slot[i]);
    }
    for (uint32_t i = 0u; i < 2u; i++) {
        opll_patch_io(io, &o->patch[i], (int)i);
    }
    uint64_t next = cogmaster__sio_u64(io, "fm_next", &m->fm_next, STATE_OPLL_SAMPLE_TICKS,
                                       STATE_TICKS_MAX + STATE_OPLL_SAMPLE_TICKS);
    cogmaster__sio_check(io, test == reg15 && (uint32_t)rhythm == (((uint32_t)reg14 >> 5) & 1u));
    cogmaster__sio_check(io, held == sum);
    cogmaster__sio_check(io, levels[0] == (uint32_t)(uint16_t)held && levels[1] == (uint32_t)ctrl);
    /* A voice's two slots play the two halves of its instrument. */
    for (uint32_t i = 0u; i < 9u; i++) {
        cogmaster__sio_check(io,
                             (uint32_t)patch[2u * i] == 2u * (uint32_t)numbers[i] &&
                                 (uint32_t)patch[2u * i + 1u] == 2u * (uint32_t)numbers[i] + 1u);
    }
    cogmaster__sio_check(io, next % STATE_OPLL_SAMPLE_TICKS == 0u);
    cogmaster__sio_check(io, next > time.frame * cogmaster__frame_ticks(m));
    cogmaster__sio_check(io, next <= time.ticks + STATE_OPLL_SAMPLE_TICKS);
}

/* The motion waiting for the next frame, and the two ports' device blocks, which follow the input
   records because the cross-checks read the devices there. A Sports Pad or Paddle's pending axes
   are motion within the call's range; a frame takes them and zeroes both records, so those the
   input record holds are 0. A Light Phaser's axes are a position instead: the pending pair of a
   port whose next device is the phaser and the active pair of a port whose held device is the
   phaser are each a canonical aim (0..256 by 0..240, both zero or both non-zero), and every other
   port holds 0 0 in the active record and the existing rule in the pending one. A port's block
   belongs to the device in force: a pad and nothing hold none; a Sports Pad holds no position; a
   Paddle only its position; a phaser only its six gun fields, which are all zero while the device
   is another one. A block's edge is a past tick and is otherwise free, because after a reset the
   first fall leaves edge 0 with step 1 and a rise at tick 0 gives step 2 with edge 0. A val of 0
   is the one a step 0 holds, acc is free there: it gathers at frame start. The gun's cursor is a
   row below the picture height while a scan runs, with an aim snapshot, and is zero with the lit
   bit clear while none runs; the seen bit is free, because a scan can end and the bit stay set
   until the wrap. No rule ties the snapshot to the active pair: it is the previous picture's. */
#define STATE_AXIS_MAX 32767
#define STATE_ACC_MAX 1023
#define STATE_AIM_X 256
#define STATE_AIM_Y 240
static int aim_ok(int32_t x, int32_t y)
{
    return (x == 0) == (y == 0) && x >= 0 && x <= STATE_AIM_X && y >= 0 && y <= STATE_AIM_Y;
}

static void ports_io(struct cogmaster__sio *io, cogmaster *m, struct state_time time,
                     uint32_t device[2][2], uint8_t height)
{
    cogmaster_input *pi = &m->pending_input;
    cogmaster_input *ai = &m->input;
    int32_t pending[2][2];
    int32_t active[2][2];
    pending[0][0] = cogmaster__sio_i32(io, "pending_x1", &pi->x1, -STATE_AXIS_MAX, STATE_AXIS_MAX);
    pending[0][1] = cogmaster__sio_i32(io, "pending_y1", &pi->y1, -STATE_AXIS_MAX, STATE_AXIS_MAX);
    pending[1][0] = cogmaster__sio_i32(io, "pending_x2", &pi->x2, -STATE_AXIS_MAX, STATE_AXIS_MAX);
    pending[1][1] = cogmaster__sio_i32(io, "pending_y2", &pi->y2, -STATE_AXIS_MAX, STATE_AXIS_MAX);
    active[0][0] = cogmaster__sio_i32(io, "active_x1", &ai->x1, 0, STATE_AIM_X);
    active[0][1] = cogmaster__sio_i32(io, "active_y1", &ai->y1, 0, STATE_AIM_Y);
    active[1][0] = cogmaster__sio_i32(io, "active_x2", &ai->x2, 0, STATE_AIM_X);
    active[1][1] = cogmaster__sio_i32(io, "active_y2", &ai->y2, 0, STATE_AIM_Y);
    for (uint32_t port = 0u; port < 2u; port++) {
        struct cogmaster__port *b = &m->ports[port];
        uint64_t edge = cogmaster__sio_u64(io, "port_edge", &b->edge, 0u, time.ticks);
        int16_t acc0 =
            cogmaster__sio_i16(io, "port_acc", &b->acc[0], -STATE_ACC_MAX, STATE_ACC_MAX);
        int16_t acc1 =
            cogmaster__sio_i16(io, "port_acc", &b->acc[1], -STATE_ACC_MAX, STATE_ACC_MAX);
        int8_t val0 = cogmaster__sio_i8(io, "port_val", &b->val[0], -127, 127);
        int8_t val1 = cogmaster__sio_i8(io, "port_val", &b->val[1], -127, 127);
        uint8_t step = cogmaster__sio_u8(io, "port_step", &b->step, 0u, 4u);
        uint8_t pos = cogmaster__sio_u8(io, "port_pos", &b->pos, 0u, UINT8_MAX);
        uint16_t gun_ax = cogmaster__sio_u16(io, "port_gun_ax", &b->g_ax, 0u, STATE_AIM_X);
        uint16_t gun_dot = cogmaster__sio_u16(io, "port_gun_dot", &b->g_dot, 0u, STATE_AIM_X);
        uint8_t gun_ay = cogmaster__sio_u8(io, "port_gun_ay", &b->g_ay, 0u, STATE_AIM_Y);
        uint8_t gun_line = cogmaster__sio_u8(io, "port_gun_line", &b->g_line, 0u, STATE_AIM_Y - 1u);
        uint8_t gun_sense = cogmaster__sio_u8(io, "port_gun_sense", &b->g_sense, 0u, 3u);
        uint8_t gun_scan = cogmaster__sio_u8(io, "port_gun_scan", &b->g_scan, 0u, 1u);
        uint32_t held = device[1][port];
        uint32_t next = device[0][port];
        int none = held == COGMASTER_DEVICE_PAD || held == COGMASTER_DEVICE_NONE;
        int gun = held == COGMASTER_DEVICE_LIGHT_PHASER;
        int gun_zero = (gun_ax | gun_dot | gun_ay | gun_line | gun_sense | gun_scan) == 0u;
        cogmaster__sio_check(
            io, !none || (edge | (uint64_t)(acc0 | acc1 | val0 | val1) | step | pos) == 0u);
        cogmaster__sio_check(io, held != COGMASTER_DEVICE_SPORTS_PAD || pos == 0u);
        cogmaster__sio_check(io, held != COGMASTER_DEVICE_PADDLE ||
                                     (edge | (uint64_t)(acc0 | acc1 | val0 | val1) | step) == 0u);
        cogmaster__sio_check(
            io, !gun || (edge | (uint64_t)(acc0 | acc1 | val0 | val1) | step | pos) == 0u);
        cogmaster__sio_check(io, step != 0u || (val0 == 0 && val1 == 0));
        cogmaster__sio_check(io, cogmaster__device_ok(m, held) && cogmaster__device_ok(m, next));
        int takes_x = next == COGMASTER_DEVICE_SPORTS_PAD || next == COGMASTER_DEVICE_PADDLE;
        cogmaster__sio_check(io, takes_x || next == COGMASTER_DEVICE_LIGHT_PHASER ||
                                     pending[port][0] == 0);
        cogmaster__sio_check(io, next == COGMASTER_DEVICE_SPORTS_PAD ||
                                     next == COGMASTER_DEVICE_LIGHT_PHASER ||
                                     pending[port][1] == 0);
        cogmaster__sio_check(io, next != COGMASTER_DEVICE_LIGHT_PHASER ||
                                     aim_ok(pending[port][0], pending[port][1]));
        cogmaster__sio_check(io, gun ? aim_ok(active[port][0], active[port][1])
                                     : (active[port][0] | active[port][1]) == 0);
        cogmaster__sio_check(io, gun || gun_zero);
        cogmaster__sio_check(io, (gun_ax == 0u) == (gun_ay == 0u));
        cogmaster__sio_check(io, gun_scan != 0u || (gun_line | gun_dot | (gun_sense & 1u)) == 0u);
        cogmaster__sio_check(io, gun_scan == 0u || (gun_ax != 0u && gun_line < height));
    }
}

/* A saved page register must name a bank the instance's firmware has: zero
   with no BIOS and with every image that never pages (the 8 KiB Master System
   boot ROM and the 1 KiB Game Gear BIOS), and below the image's 16 KiB page
   count otherwise. The three values are the visitor's decoded bytes, not the
   instance's, because VALIDATE runs before APPLY. A state naming a bank its
   firmware lacks would restore a window the saved instance could not have
   shown. */
static int bios_pages_valid(const cogmaster *m, uint8_t p0, uint8_t p1, uint8_t p2)
{
    if (m->bios.size <= COGMASTER__BIOS_SIZE) {
        return p0 == 0u && p1 == 0u && p2 == 0u;
    }
    uint32_t pages = m->bios.size / 0x4000u;
    return p0 < pages && p1 < pages && p2 < pages;
}

/* The whole state, in the order the format fixes. */
static void state_io(struct cogmaster__sio *io, cogmaster *m, uint32_t total)
{
    struct state_time time = header_io(io, m, total);
    counters_io(io, &m->counters);
    fault_io(io, m, time);
    uint8_t int_line = z80_io(io, &m->z80);
    bus_io(io, m, time);
    uint8_t height = vdp_io(io, &m->vdp, int_line, cogmaster__native_gg(m), cogmaster__tms(m));
    cogmaster__sio_check(io, m->machine != COGMASTER_MACHINE_SMS1 || height == 192u);
    ram_io(io, m);
    mapper_io(io, m);
    uint8_t audio_ctrl = io_io(io, m);
    uint32_t fm_levels[2];
    synth_io(io, m, fm_levels);
    psg_io(io, m, time);
    if (m->fm_unit) {
        opll_io(io, m, time, fm_levels, audio_ctrl);
    }
    uint32_t device[2][2];
    cogmaster_input *inputs[2] = {&m->pending_input, &m->input};
    for (uint32_t i = 0u; i < 2u; i++) {
        cogmaster_input *p = inputs[i];
        cogmaster__sio_u32(io, "input_p1", &p->p1, 0u, 63u);
        cogmaster__sio_u32(io, "input_p2", &p->p2, 0u, 63u);
        cogmaster__sio_u32(io, "input_pause", &p->pause, 0u, 1u);
        cogmaster__sio_u32(io, "input_reset", &p->reset, 0u, 1u);
        cogmaster__sio_u32(io, "input_start", &p->start, 0u, 1u);
        device[i][0] = cogmaster__sio_u32(io, "input_port1", &p->port1, 0u, COGMASTER__DEVICE_LAST);
        device[i][1] = cogmaster__sio_u32(io, "input_port2", &p->port2, 0u, COGMASTER__DEVICE_LAST);
    }
    /* The keyboard matrix: three words per input record, 84 bits used and the
       top 12 of word 2 reserved (refused by cogmaster_set_input). */
    cogmaster__sio_u32(io, "pending_keys_0", &m->pending_input.keys[0], 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "pending_keys_1", &m->pending_input.keys[1], 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "pending_keys_2", &m->pending_input.keys[2], 0u, 0x000FFFFFu);
    cogmaster__sio_u32(io, "input_keys_0", &m->input.keys[0], 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "input_keys_1", &m->input.keys[1], 0u, UINT32_MAX);
    cogmaster__sio_u32(io, "input_keys_2", &m->input.keys[2], 0u, 0x000FFFFFu);
    ports_io(io, m, time, device, height);
    cogmaster__sio_u8(io, "input_read", &m->input_read, 0u, 1u);
    uint32_t line =
        cogmaster__sio_u32(io, "render_line", &m->render_line, 0u, COGMASTER__FIELD_MAX_H);
    uint32_t dot = cogmaster__sio_u32(io, "render_x", &m->render_x, 0u, COGMASTER__FIELD_W - 1u);
    cogmaster__sio_check(io, line <= height && (line < height || dot == 0u));
    uint32_t completed =
        cogmaster__sio_u32(io, "completed_height", &m->completed.height, 192u, 240u);
    cogmaster__sio_check(io, completed == 192u || completed == 224u || completed == 240u);
    cogmaster__sio_check(io, m->machine != COGMASTER_MACHINE_SMS1 || completed == 192u);
    /* The TMS9918A completes 192-line fields only. */
    cogmaster__sio_check(io, !cogmaster__tms(m) || completed == 192u);
    cogmaster__sio_u32(io, "completed_backdrop", &m->completed.backdrop, 0u, 0xFFFu);
    if (io->mode == COGMASTER__SIO_APPLY) {
        m->completed.crop = cogmaster__crop(
            cogmaster__native_gg(m) ? COGMASTER_MACHINE_GG : COGMASTER_MACHINE_SMS2, completed);
    }
    uint32_t lcd_h = cogmaster__sio_u32(io, "lcd_height", &m->lcd.height, 0u, 224u);
    cogmaster__sio_check(io, lcd_h == 192u || (cogmaster__native_gg(m) && lcd_h == 224u));
    uint32_t lcd_y = cogmaster__sio_u32(io, "lcd_y", &m->lcd.y, 0u, 40u);
    cogmaster__sio_check(io, lcd_y == (lcd_h == 224u ? 40u : 24u));
    cogmaster__sio_u32(io, "lcd_backdrop", &m->lcd.backdrop, 0u, 0xFFFu);
    cogmaster__sio_u8(io, "lcd_frozen", &m->lcd.frozen, 0u, cogmaster__native_gg(m) ? 1u : 0u);
    cogmaster__sio_u16_block(io, "lcd_pixel", &m->lcd.pixels[0][0], 144u * 160u, 0u, 0xFFFu);
    /* Field rows 0 to 192 are meaningful at a save (a public save is at a
       frame boundary), and the renderer rewrites rows above 192 before the
       next finish_field, so only those rows are saved. The completed picture
       and the native LCD picture are saved whole. Each picture is one RECORD
       entry with its existing name, written element by element, so every
       name-based consumer still classifies it. */
    cogmaster__sio_u16_block(io, "field_pixel", &m->field[0][0],
                             (COGMASTER__FIELD_H + 1u) * COGMASTER__FIELD_W, 0u, 0xFFFu);
    cogmaster__sio_u16_block(io, "completed_pixel", &m->completed.pixels[0][0],
                             COGMASTER__FIELD_MAX_H * COGMASTER__FIELD_W, 0u, 0xFFFu);
    /* The 64-byte reserved tail ends the body so no later appended field moves
       an existing offset. It now carries the three BIOS page registers, one
       byte each, so a saved built-in-game boot restores the exact window it
       saved without a format bump: format 20 and the 293,604-byte size stay,
       and the whole-state CRC authenticates every tail byte. The cross-field
       rule runs on the visitor's decoded bytes, since VALIDATE precedes APPLY;
       the 61 zero bytes keep the tail at 64. */
    uint8_t p0 = cogmaster__sio_u8(io, "bios_page_0", &m->bios.page[0], 0u, 15u);
    uint8_t p1 = cogmaster__sio_u8(io, "bios_page_1", &m->bios.page[1], 0u, 15u);
    uint8_t p2 = cogmaster__sio_u8(io, "bios_page_2", &m->bios.page[2], 0u, 15u);
    cogmaster__sio_check(io, bios_pages_valid(m, p0, p1, p2));
    cogmaster__sio_u8_block(io, "reserved_device", NULL, 61u, 0u, 0u);
}

/* SIZE, WRITE and RECORD only read through the field pointers, and an
   instance is never a const object, so walking a const instance is defined.
   The pointer is copied, not cast, to say so once. */
static cogmaster *walkable(const cogmaster *m)
{
    cogmaster *w;
    memcpy(&w, &m, sizeof w);
    return w;
}

/* One checksum over the whole state: header bytes 0 to 31, four zero bytes
   for the checksum field itself (32 to 35), then the body from 36 to the
   end. It reads only, so the load buffer stays const. */
static uint32_t state_crc(const uint8_t *b, size_t size)
{
    static const uint8_t zeros[4] = {0u, 0u, 0u, 0u};
    uint32_t crc = cogmaster__crc32(0u, b, H_BODY_CRC);
    crc = cogmaster__crc32(crc, zeros, sizeof zeros);
    return cogmaster__crc32(crc, b + H_BODY_CRC + 4u, size - H_BODY_CRC - 4u);
}

size_t cogmaster__state_size(const cogmaster *m)
{
    if (m == NULL || !m->loaded) {
        return 0u;
    }
    struct cogmaster__sio io;
    memset(&io, 0, sizeof io);
    io.mode = COGMASTER__SIO_SIZE;
    state_io(&io, walkable(m), 0u);
    return io.n;
}

size_t cogmaster__state_record(const cogmaster *m, struct cogmaster__state_field *out, size_t cap)
{
    size_t size = cogmaster__state_size(m);
    if (size == 0u) {
        return 0u;
    }
    struct cogmaster__sio io;
    memset(&io, 0, sizeof io);
    io.mode = COGMASTER__SIO_RECORD;
    io.base = (const uint8_t *)m;
    io.rec = out;
    io.rec_cap = cap;
    state_io(&io, walkable(m), (uint32_t)size);
    return io.rec_n;
}

void cogmaster__state_seal(void *buf, size_t size)
{
    uint8_t *b = (uint8_t *)buf;
    if (b == NULL || size < STATE_HEADER_SIZE) {
        return;
    }
    uint32_t crc = state_crc(b, size);
    for (uint32_t i = 0; i < 4u; i++) {
        b[H_BODY_CRC + i] = (uint8_t)(crc >> (8u * i));
    }
}

cogmaster_status cogmaster__state_save(const cogmaster *m, void *buf, size_t capacity)
{
    if (m == NULL || buf == NULL) {
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
    if (!m->loaded) {
        return COGMASTER_STATUS_ERR_NO_CONTENT;
    }
    size_t size = cogmaster__state_size(m);
    if (capacity < size) {
        return COGMASTER_STATUS_ERR_BUFFER_TOO_SMALL;
    }
    struct cogmaster__sio io;
    memset(&io, 0, sizeof io);
    io.mode = COGMASTER__SIO_WRITE;
    io.w = (uint8_t *)buf;
    state_io(&io, walkable(m), (uint32_t)size);
    cogmaster__state_seal(buf, size);
    return COGMASTER_STATUS_OK;
}

/* A little-endian field of the fixed header, read straight from the bytes. */
static uint32_t header_u32(const uint8_t *b, uint32_t at, uint32_t width)
{
    uint32_t v = 0u;
    for (uint32_t i = 0u; i < width; i++) {
        v |= (uint32_t)b[at + i] << (8u * i);
    }
    return v;
}

uint32_t cogmaster__state_behaviour(const void *buf, size_t size)
{
    const uint8_t *b = (const uint8_t *)buf;
    if (b == NULL || size < STATE_HEADER_SIZE || memcmp(b, state_magic, sizeof state_magic) != 0) {
        return 0u;
    }
    return header_u32(b, 16u, 4u);
}

/* The header-only refusal pass, run before the checksum so a blob of the wrong
   format reports a version error rather than corruption. The format and
   behaviour pair is checked before the length and the machine, so a real
   format-18 blob of a different length is refused as a version error while a
   same-format state of another machine or length is refused as a size error.
   The frame and ticks bytes are not refusal keys here: the chained checksum
   and the body's cross-checks own them. api_version at offset 20 is
   informational and is not read. */
static cogmaster_status header_check(const cogmaster *m, const uint8_t *b, size_t size, int older)
{
    if (size < STATE_HEADER_SIZE) {
        return COGMASTER_STATUS_ERR_STATE_SIZE;
    }
    if (memcmp(b, state_magic, sizeof state_magic) != 0) {
        return COGMASTER_STATUS_ERR_STATE_CORRUPT;
    }
    uint32_t format = header_u32(b, 8u, 2u);
    uint32_t header_size = header_u32(b, 10u, 2u);
    uint32_t behaviour = header_u32(b, 16u, 4u);
    uint32_t oldest = older ? COGMASTER_STATE_OLDEST_BEHAVIOUR : COGMASTER_BEHAVIOUR_REVISION;
    if (header_size != STATE_HEADER_SIZE || format != COGMASTER_STATE_FORMAT_VERSION ||
        behaviour < oldest || behaviour > COGMASTER_BEHAVIOUR_REVISION) {
        return COGMASTER_STATUS_ERR_STATE_VERSION;
    }
    uint32_t machine = header_u32(b, 24u, 1u);
    if (machine != m->machine || size != cogmaster__state_size(m)) {
        return COGMASTER_STATUS_ERR_STATE_SIZE;
    }
    uint32_t total = header_u32(b, 12u, 4u);
    uint32_t region = header_u32(b, 25u, 1u);
    uint32_t tv = header_u32(b, 26u, 1u);
    uint32_t video_mode = header_u32(b, 27u, 1u);
    uint32_t rom_crc = header_u32(b, 28u, 4u);
    uint32_t fm_unit = header_u32(b, 52u, 1u);
    uint32_t boot = header_u32(b, 53u, 1u);
    uint32_t bios_crc = header_u32(b, 54u, 4u);
    if (total != (uint32_t)size || region != m->region || tv != m->tv ||
        video_mode != m->video_mode || rom_crc != m->cart.crc32 || fm_unit != m->fm_unit ||
        boot != (m->bios.size != 0u ? 1u : 0u) ||
        bios_crc != (m->bios.size != 0u ? m->bios.crc32 : 0u)) {
        return COGMASTER_STATUS_ERR_STATE_VERSION;
    }
    return COGMASTER_STATUS_OK;
}

cogmaster_status cogmaster__state_restore(cogmaster *m, const void *buf, size_t size, int older,
                                          int apply)
{
    const uint8_t *b = (const uint8_t *)buf;
    if (m == NULL || b == NULL) {
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
    if (!m->loaded) {
        return COGMASTER_STATUS_ERR_NO_CONTENT;
    }
    cogmaster_status header = header_check(m, b, size, older);
    if (header != COGMASTER_STATUS_OK) {
        return header;
    }
    uint32_t crc = 0u;
    for (uint32_t i = 0; i < 4u; i++) {
        crc |= (uint32_t)b[H_BODY_CRC + i] << (8u * i);
    }
    if (crc != state_crc(b, size)) {
        return COGMASTER_STATUS_ERR_STATE_CORRUPT;
    }
    /* VALIDATE walks the same fields over the same bytes that APPLY reads
       and writes nothing, so a refused state has changed nothing. */
    struct cogmaster__sio io;
    memset(&io, 0, sizeof io);
    io.mode = COGMASTER__SIO_VALIDATE;
    io.older = older;
    io.r = b;
    state_io(&io, m, (uint32_t)size);
    if (io.bad) {
        return COGMASTER_STATUS_ERR_STATE_CORRUPT;
    }
    if (!apply) {
        return COGMASTER_STATUS_OK;
    }
    /* APPLY cannot fail. */
    io.mode = COGMASTER__SIO_APPLY;
    io.r = b;
    state_io(&io, m, (uint32_t)size);
    /* The derived bus flag is not saved: recompute it from the restored port $3E. */
    cogmaster__bus_decode(m);
    /* The ghost cache is derived and not saved either: rebuild it from the restored keys, so a read
       on the frame a state lands never sees a stale mask. */
    cogmaster__ppi_frame(m);
    /* The cheat table is host input and is never serialized, but both write
       kinds own work-RAM bytes: re-apply every active entry now, after the
       restored $3E decides whether work RAM is selected, so a load, a rewind or
       a run-ahead instance shows the patch immediately instead of one frame
       late. The X-Terminator re-apply is unconditional — not gated by IFF1,
       the VDP frame-interrupt enable or the interrupt mode — because it is a
       host load, not the device's interrupt; the shared seam still answers
       $3E bit 4 and the SG window. This runs last, after the header check,
       body CRC, VALIDATE and APPLY, so a refused state returns before any
       write. */
    cogmaster__cheat_write_ram(m);
    cogmaster__cheat_write_ram_interrupt(m);
    return COGMASTER_STATUS_OK;
}

cogmaster_status cogmaster__state_load(cogmaster *m, const void *buf, size_t size)
{
    return cogmaster__state_restore(m, buf, size, 0, 1);
}
