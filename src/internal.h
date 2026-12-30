/* Declarations shared by the core's source files. Not installed. */
#ifndef COGMASTER_INTERNAL_H
#define COGMASTER_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include "cogmaster.h"
#include "cheat.h"
#include "opll.h"
#include "z80.h"

/* The field buffer is 256 dots wide and up to 240 lines tall; the test card
   and the 192-line mode use the first 192 lines (ARCHITECTURE section 5). */
#define COGMASTER__FIELD_W 256u
#define COGMASTER__FIELD_MAX_H 240u
#define COGMASTER__FIELD_H 192u

/* The rectangle of the field a machine shows at picture height height: the
   SMS shows all 256 dots by the picture height, the Game Gear a 160x144
   window at (48, 24), or at (48, 40) when the picture is 224 lines tall
   (ARCHITECTURE section 5). */
typedef struct cogmaster__rect {
    uint32_t x, y, w, h;
} cogmaster__rect;
cogmaster__rect cogmaster__crop(uint32_t machine, uint32_t height);

/* A frame is 262 lines of 684 ticks on NTSC and 313 on PAL (ARCHITECTURE
   section 2, SMS-SYSTEM section 1). */
#define COGMASTER__LINES_NTSC 262u
#define COGMASTER__LINES_PAL 313u
#define COGMASTER__TICKS_PER_FRAME_NTSC 179208u
#define COGMASTER__TICKS_PER_FRAME_PAL 214092u

/* The largest pitch get_frame accepts, so a row offset stays inside a 32-bit
   size_t. */
#define COGMASTER__PITCH_MAX 65536u

/* The counters every instance keeps (ARCHITECTURE section 8). The test card
   runs no CPU and therefore counts as a lag frame. */
struct cogmaster__counters {
    uint32_t lag_frames;
    uint32_t open_bus_reads;
    uint32_t audio_dropped;
};

/* The first fault since load or reset, as cogmaster_fault reports it. */
struct cogmaster__fault {
    uint64_t frame;
    uint32_t line, dot;
    uint16_t pc, addr;
    uint8_t opcode, width, device, kind;
};

/* Fault kinds and devices, as the fault record's kind and device bytes.
   Append-only; 0 is none (docs/embedding.md names them). */
enum {
    COGMASTER__FAULT_NONE = 0,
    COGMASTER__FAULT_UNMAPPED_READ = COGMASTER_FAULT_KIND_UNMAPPED_READ,
    COGMASTER__FAULT_UNMAPPED_WRITE = COGMASTER_FAULT_KIND_UNMAPPED_WRITE,
    COGMASTER__FAULT_ROM_WRITE = COGMASTER_FAULT_KIND_ROM_WRITE,
    COGMASTER__FAULT_MAPPER_RANGE = COGMASTER_FAULT_KIND_MAPPER_RANGE,
    COGMASTER__FAULT_ED_UNDEFINED = COGMASTER_FAULT_KIND_ED_UNDEFINED
};
enum {
    COGMASTER__DEVICE_NONE = COGMASTER_FAULT_DEVICE_NONE,
    COGMASTER__DEVICE_CPU = COGMASTER_FAULT_DEVICE_CPU,
    COGMASTER__DEVICE_CART = COGMASTER_FAULT_DEVICE_CART,
    COGMASTER__DEVICE_RAM = COGMASTER_FAULT_DEVICE_RAM,
    COGMASTER__DEVICE_MAPPER = COGMASTER_FAULT_DEVICE_MAPPER,
    COGMASTER__DEVICE_CTRL = COGMASTER_FAULT_DEVICE_CTRL
};

/* The beam and the frame deadline. line and t are the beam position at tick
   at; the bus brings them up to ticks before each access. */
struct cogmaster__bus {
    uint64_t deadline; /* the tick the current frame ends at */
    uint64_t at;       /* the tick line and t describe */
    uint32_t line;     /* 0 to 261 (NTSC) or 312 (PAL) */
    uint32_t t;        /* tick in the line, 0 to 683 */
    uint16_t op_pc;    /* the running instruction's address, its first prefix included */
    uint8_t op;        /* the running instruction's first byte after any DD or FD */
    uint8_t data;      /* last driven data-bus byte, SMS-SYSTEM C5 */
};

/* VDP registers, ports, status and the stores shared with the renderer. */
#define COGMASTER__VDP_REGS 11u
#define COGMASTER__VRAM_SIZE 16384u
#define COGMASTER__CRAM_SIZE 64u

struct cogmaster__vdp {
    uint8_t height;                     /* 192/224/240, final-physical-line tick-600 latch */
    uint16_t addr;                      /* the 14-bit VRAM or CRAM address */
    uint16_t vline;                     /* independent 0..262 rolling NTSC-240 counter */
    uint8_t reg[COGMASTER__VDP_REGS];   /* R0 to R10 */
    uint8_t status;                     /* the flags: bit 7 frame interrupt pending */
    uint8_t latch;                      /* 1 after the first control byte */
    uint8_t first;                      /* the first control byte */
    uint8_t code;                       /* the control code, 0 to 3 */
    uint8_t buffer;                     /* the data port's read-ahead byte */
    uint8_t pause;                      /* 1 while a Pause press waits for its NMI tick */
    uint8_t line_counter, line_pending; /* R10 reload counter and independent IE1 source */
    uint8_t hcounter, hheld;            /* captured TH count; live until first capture */
    uint8_t hscroll, vscroll, display;  /* line / frame / line latches, docs/hardware/video.md */
    /* Selected line slots; pattern bytes remain live until each dot emits. attr is the SAT colour
       byte of a legacy-mode sprite (bit 7 the early clock, bits 3-0 the colour) and 0 in
       mode 4. */
    struct {
        uint8_t x, tile, row, attr;
    } sprite[8];
    /* sprite_scanned is the number of attribute table entries the last scan visited, the $D0
       terminator and the fifth match included; a legacy status read with no fifth latched reports
       one less, the last entry the scan saw (SMS-VDP section 7). */
    uint8_t sprite_line, sprite_count, sprite_scanned;
    /* sprite_overflow is a 0 or 1 flag in mode 4 (an overflow is pending for the line). In a legacy
       mode it is 0 when the line has no fifth match and otherwise the SAT index of the fifth
       match plus 1 (1 to 32), which the line's first dot copies into fifth_index. */
    uint8_t sprite_zoom, sprite_shift, sprite_overflow;
    uint8_t cram[COGMASTER__CRAM_SIZE];
    uint8_t cram_latch;
    uint8_t vram[COGMASTER__VRAM_SIZE];
    /* Each selected sprite slot carries attr before cram: the colour byte of a legacy-mode
       sprite. When state format 17 added it, attr moved cram, vram and every later saved field, so
       the fields after vram are the appended tail rather than the only additions. sprite_legacy
       is the mode class at scan time (1 for any legacy mode) and sprite_size the legacy sprite
       size then (0 for 8x8, 1 for 16x16), so a save after a mid-line switch still
       loads. fifth_index is the SAT index of the first fifth sprite latched since the last status
       read, 31 when nothing is latched. */
    uint8_t sprite_legacy, sprite_size, fifth_index;
};

/* The VDP's ports after the bus has decoded an address. */
enum {
    COGMASTER__VDP_VCOUNT = 0, /* $7E read */
    COGMASTER__VDP_HCOUNT = 1, /* $7F read */
    COGMASTER__VDP_DATA = 2,   /* $BE */
    COGMASTER__VDP_CONTROL = 3 /* $BF: control on write, status on read */
};

/* The SG-1000 RAM-window boards as the scan names them: none, The Castle, Othello, Dahjee A,
   Dahjee B, and a tie of two or more documented signatures (SMS-CARTRIDGES-AND-PERIPHERALS
   section 2.2; the slot devices are MAME src/devices/bus/sega8/rom.cpp at the pinned commit). */
enum {
    COGMASTER__SG_WINDOW_NONE = 0,
    COGMASTER__SG_WINDOW_CASTLE,
    COGMASTER__SG_WINDOW_OTHELLO,
    COGMASTER__SG_WINDOW_DAHJEE_A,
    COGMASTER__SG_WINDOW_DAHJEE_B,
    COGMASTER__SG_WINDOW_TIE,
    /* The Music Editor's 8 KiB of read/write RAM at $8000-$9FFF, below the $A000 ROM window (MAME
       sega8_music_editor_device, src/devices/bus/sega8/rom.cpp at the pinned commit). */
    COGMASTER__SG_WINDOW_MUSIC
};

/* The cartridge image, in one allocator buffer padded with $FF to a 16 KiB
   multiple, with the board's cartridge RAM after it in the same buffer. rom
   is NULL when the test card is loaded. Not saved state: it is the media.
   The RAM is state and is saved with the mapper. */
struct cogmaster__cart {
    uint8_t *rom;
    uint8_t *ram;       /* the cartridge RAM, or NULL when the board maps none */
    uint32_t size;      /* bytes in rom, pages times 16 KiB */
    uint32_t pages;     /* 16 KiB pages in rom */
    uint32_t ram_size;  /* bytes in ram: 0, 2 KiB, 8 KiB or 32 KiB, a power of two */
    uint32_t crc32;     /* of the image after any copier header, before padding */
    uint32_t board;     /* COGMASTER__BOARD_*, 0 for the test card */
    uint32_t sg_window; /* COGMASTER__SG_WINDOW_*, 0 when no SG-1000 RAM window is mapped */
    uint32_t persistence, persistent_size, persistence_geometry;
    uint32_t assumed; /* the persistent span is a guess the host asked for */
    uint64_t generation;
};

/* Boards, as the probe guesses them. 0 is no supported board. */
enum {
    COGMASTER__BOARD_NONE = 0,
    COGMASTER__BOARD_ROM_ONLY = COGMASTER_BOARD_ROM_ONLY,
    COGMASTER__BOARD_SEGA = COGMASTER_BOARD_SEGA,
    COGMASTER__BOARD_CODEMASTERS = COGMASTER_BOARD_CODEMASTERS,
    COGMASTER__BOARD_KOREAN = COGMASTER_BOARD_KOREAN,
    COGMASTER__BOARD_KOREAN_NB = COGMASTER_BOARD_KOREAN_NB,
    COGMASTER__BOARD_HICOM = COGMASTER_BOARD_HICOM,
    COGMASTER__BOARD_ZEMINA = COGMASTER_BOARD_ZEMINA,
    COGMASTER__BOARD_NEMESIS = COGMASTER_BOARD_NEMESIS,
    COGMASTER__BOARD_4PAK = COGMASTER_BOARD_4PAK,
    COGMASTER__BOARD_SEGA_EEPROM = COGMASTER_BOARD_SEGA_EEPROM,
    /* The SC-3000's Megacart: a 4 MiB body whose 128 blocks of 32 KiB are selected by an I/O
       latch (MAME src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause). */
    COGMASTER__BOARD_MEGACART = COGMASTER_BOARD_MEGACART,
    /* The Korean Janggun board: six 8 KiB banks paged by four registers, with a bit-reversed
       read selected by bit 7 of the bank byte (MAME rom.cpp, sega8_janggun_device). */
    COGMASTER__BOARD_JANGGUN = COGMASTER_BOARD_JANGGUN,
    /* The Korean Seo Jin board: a $FFF0 game select folded into the bank number, the first
       1 KiB from the selected game and every read with bit 7 inverted (MAME rom.cpp,
       sega8_seojin_device). Single source: ares has no Seo Jin board. */
    COGMASTER__BOARD_SEOJIN = COGMASTER_BOARD_SEOJIN,
    /* The Korean 188-in-1 board: a write in $2000-$3FFF sets one 8 KiB base register, $0000-$3FFF
       stay static, and $4000-$BFFF show four consecutive banks of the base exclusive-or $1F reduced
       modulo twice the page count (MAME src/devices/bus/sega8/rom.cpp, sega8_korean_188_device, and
       ares ares/ms/cartridge/board/k188in1.cpp, ISC, at their pins). */
    COGMASTER__BOARD_KOREAN_188 = COGMASTER_BOARD_KOREAN_188,
    /* The SC-3000 Survivors MkII Multicart: a 2 MiB body of 64 32 KiB blocks whose latch is an
       I/O write to $E0-$FF and whose 32 KiB SRAM answers $8000-$FFFF (MAME
       src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause, corroborated by the
       board designer's manual's control-byte table). */
    COGMASTER__BOARD_MULTICART = COGMASTER_BOARD_MULTICART,
    /* The SG-1000 Card Catcher: a passthrough with $0000-$7FFF from the card and $8000-$BFFF
       reading $FF, and no register (MAME src/devices/bus/sega8/ccatch.cpp at pin
       1d7a454ed79e, BSD-3-Clause). */
    COGMASTER__BOARD_CARDCATCHER = COGMASTER_BOARD_CARDCATCHER,
    /* The SC-3000 BASIC Level 3 cartridge: ROM at $0000-$7FFF and 32 KiB of cartridge RAM at
       $8000-$FFFF, the upper 16 KiB replacing the console's 2 KiB (MAME sega8_basic_l3_device at
       pin 1d7a454ed79e, BSD-3-Clause; MAME's own comment carries the question mark). */
    COGMASTER__BOARD_BASIC_L3 = COGMASTER_BOARD_BASIC_L3,
    /* The SC-3000 Music Editor: 8 KiB of read/write RAM at $8000-$9FFF and a modulo ROM mirror
       above it, on that window only; the console's own 2 KiB keeps $C000-$FFFF (MAME
       sega8_music_editor_device at the pinned commit, BSD-3-Clause; MAME's own comment asks
       whether its $C000-$C3FF 2 KiB should simply go to the SC-3000's RAM). */
    COGMASTER__BOARD_MUSIC_EDITOR = COGMASTER_BOARD_MUSIC_EDITOR,
    /* The SG-1000 Terebi Oekaki drawing tablet: a $6000 axis-select latch, the $8000 pen port and
       the $A000 latched sample, with no BUSY bit and an unconditional sample (MAME
       sega8_terebi_device at pin 1d7a454ed79e, BSD-3-Clause; the address-table comment disagrees
       with the code and the code is copied). */
    COGMASTER__BOARD_TEREBI = COGMASTER_BOARD_TEREBI,
    /* One past the highest board. Tables indexed by board are sized by this value, so a board
       appended above fails their size assertion until the table is extended. */
    COGMASTER__BOARD_COUNT
};

/* The mapper's registers. The board is the cartridge's; these are what the
   CPU writes. */
struct cogmaster__mapper {
    uint8_t ctrl;    /* Sega: $FFFC. Codemasters: $80 while RAM is at $A000.
                        Survivors boards: the block latch an I/O write to $E0-$FF sets. */
    uint8_t bank[3]; /* the bank in each 16 KiB slot, each below the page count */
    /* boards 4 and up: the 8 KiB bank in each of the six slots of $0000-$BFFF,
       each below twice the page count */
    uint8_t bank8[6];
    /* boards 4 and up: register values a board needs to recompute a bank */
    uint8_t raw[2];
};

/* The 93C46 serial EEPROM a Game Gear cartridge can carry: 64 words of 16 bits,
   128 bytes in the cartridge RAM, little-endian. The device is a pure state
   machine over the byte a game writes to the cartridge window (b0 data in, b1
   clock, b2 chip select) and shows nothing of the board. Every field is
   bounded so a hostile clock stream costs O(1) per write.
   last: the byte last written to the window.
   phase: 0 idle, 1 command, 2 data in, 3 read, 4 command complete.
   count: bits taken in the phase; at most 8 in a command (after the start
   bit), 16 in WRITE or WRAL data, 15 in READ (the dummy bit shows when the
   command completes, so a read never counts more than the 17 bits it shows).
   cmd: the 2 opcode and 6 address bits, shifted in; in a read it follows the
   address.
   data: the word clocked in for WRITE or WRAL.
   flags: b0 data out is driven low, b1 writes enabled, b2 chip select, b3
   clock, b4 a write-type command is complete and waits for chip select to
   fall. Chip select low means phase 0 and count 0; the zeroed value is the
   powered-up chip. */
struct cogmaster__eeprom {
    uint8_t last;
    uint8_t phase;
    uint8_t count;
    uint8_t cmd;
    uint16_t data;
    uint8_t flags;
};

/* The SC-3000's 8255 PPI at $DC-$DF: the control word and the three port latches (ares
   component/io/i8255/i8255.cpp at pin 9408cb43d494). Reset is control $9B and every latch $FF, so
   row = c & 7 is 7 and the pads answer before any write. The control byte holds the four direction
   bits (4, 3, 1, 0) and the group modes (6, 5, 2), which are stored but treated as mode 0. */
struct cogmaster__ppi {
    uint8_t control;
    uint8_t a;
    uint8_t b;
    uint8_t c;
};

/* The I/O chip's ports as the CPU last wrote them (SMS-SYSTEM section 4). */
struct cogmaster__io {
    uint8_t mem_ctrl; /* $3E: active-low enables, b6 cartridge, b4 work RAM, b2 I/O chip */
    uint8_t io_ctrl;  /* $3F: b3-0 TR/TH directions (1 = input), b7-4 their output levels */
    uint8_t gg[6];    /* Game Gear $01-$06 */
    /* $F2 as written, below 4: 0 PSG, 1 FM, 2 neither, 3 both; 0 with no FM unit */
    uint8_t audio_ctrl;
    /* The 3-D glasses eye last written to $FFF8-$FFFB (COGMASTER_GLASSES_*, 0 for none), and the
       eye this frame reports: the eye in force at its start unless a write in the top half overrode
       it. */
    uint8_t glasses;
    uint8_t glasses_frame;
    struct cogmaster__ppi ppi; /* the SC-3000's 8255 PPI; reset on every machine, read only on 5 */
};

/* The 3-D glasses adapter snoops writes to $FFF8-$FFFB: bit 0 clear opens the right shutter, set
   the left (SMS Power, 3-D Glasses; MAME sms_m.cpp sscope_w, BSD-3). A frame's window starts at
   line 192 tick 607, so the top 96 active lines of the next picture end this many ticks into it,
   given the frame's length in lines. The cut at active line 96 is the core's own choice; MAME cuts
   at half the screen's total height, which is not claimed here. A write before the cut belongs to
   this window's picture, a later one to the next. */
#define COGMASTER__GLASSES_CUT_TICKS(frame_lines) (((frame_lines) - 96u) * 684u - 607u)

/* The highest device a port can hold; one constant for set_input and the saved-state bound. */
#define COGMASTER__DEVICE_LAST COGMASTER_DEVICE_LIGHT_PHASER

/* A Sports Pad abandons a read sequence when TH has been high for 512 Z80 cycles, which is 1,536
   ticks (MAME sms_ctrl/sports.cpp, BSD-3, timeout of the console clock over 3 over 512; the
   unmodelled alternative is the 60 microsecond TH-low resync of ares ms/controller/sports-pad). */
#define SPORTS_IDLE_TICKS 1536u

/* The Paddle's own clock, read as the frequency of the TR line it drives: SMS Power and ares give
   18 kHz (ares ms/controller/paddle), so a half period is a little over 298 ticks, and MAME
   sms_ctrl/paddle.cpp uses the console clock over 3 over 100, which is 300. The value 299 is within
   half a percent of both and is not a multiple of 3, so no polling loop of whole Z80 cycles shorter
   than 299 cycles locks exactly to it. */
#define PADDLE_HALF_TICKS 299u

/* The Light Phaser's sensor model. None of these is measured on hardware: each is the value MAME's
   sms_ctrl/lphaser.cpp (BSD-3, pin 1d7a454ed79e) uses or the nearest whole number to it, and a run
   against a real gun could change any of them. The sensor sees a dot GUN_DELAY_TICKS after the
   VDP emits it (MAME's default offset is 19 dots, the mode of its per-game values 9 to 22, and a
   dot is 2 ticks). It sees the dots within GUN_RADIUS of the aim, a disc of 113 dots that is
   narrower than MAME's, and a dot is lit when its weighted brightness reaches GUN_LUMA of 255
   (MAME thresholds its own luma at the same level; the weights are the usual 77, 150 and 29 over
   256). */
#define GUN_DELAY_TICKS 38u
#define GUN_RADIUS 6u
#define GUN_LUMA 127u
#define GUN_WEIGHT_R 77u
#define GUN_WEIGHT_G 150u
#define GUN_WEIGHT_B 29u
/* The tick of the last line at which the VDP wraps to the next picture, which is where a
   picture's sensor work is finished and the next one armed. */
#define COGMASTER__VDP_WRAP_TICK 600u

/* One port's device block, zero for no device and for a device just attached. A Sports Pad uses
   edge (tick of the last TH wire rise), acc (the motion not yet delivered, per axis), val (the
   negated byte latched for the sequence, per axis) and step (0 idle, 1 to 4 the nibble on offer);
   a Paddle uses pos, its position XOR $80 so that zero is the centre. A Light Phaser uses the last
   six members: the aim of the picture being scanned (g_ax, g_ay, 1-based field dots, 0 for none),
   the scan cursor (the row g_line and the next dot g_dot, 256 being the closing dot after the last
   one, while g_scan is 1), and g_sense, whose b0 is the sensor seeing light and b1 a light pulse
   seen since the last $DD read or the end of the picture. A zero block is parked. */
struct cogmaster__port {
    uint64_t edge;
    int16_t acc[2];
    int8_t val[2];
    uint8_t step;
    uint8_t pos;
    uint16_t g_ax;
    uint16_t g_dot;
    uint8_t g_ay;
    uint8_t g_line;
    uint8_t g_sense;
    uint8_t g_scan;
};
_Static_assert(sizeof(struct cogmaster__port) == 24u, "port block size");
_Static_assert(sizeof(uint64_t) + 2u * sizeof(int16_t) + 2u * sizeof(int8_t) +
                       2u * sizeof(uint8_t) + 2u * sizeof(uint16_t) + 4u * sizeof(uint8_t) ==
                   sizeof(struct cogmaster__port),
               "port block has no padding");

/* The Master System's work RAM, mirrored over $C000-$FFFF. */
#define COGMASTER__RAM_SIZE 8192u

/* The boot ROMs, one size per machine: the 8 KiB Master System boot ROM,
   answering at $0000-$1FFF; the 1 KiB Game Gear BIOS, answering $0000-$03FF;
   and the 128 KiB and 256 KiB built-in-game images, answering $0000-$BFFF and
   paging themselves through $FFFD-$FFFF (SMS-SYSTEM sections 3 and 6). */
#define COGMASTER__BIOS_SIZE 8192u
#define COGMASTER__BIOS_SIZE_GG 1024u
#define COGMASTER__BIOS_MAX 262144u

/* The four image sizes the load accepts, and no other. The predicate is
   machine-blind; which machine each size belongs to is the load's pairing. */
static inline int cogmaster__bios_size_ok(size_t n)
{
    return n == COGMASTER__BIOS_SIZE || n == COGMASTER__BIOS_SIZE_GG || n == 131072u ||
           n == COGMASTER__BIOS_MAX;
}

/* Audio leaves the core at 48 kHz. Per bus tick a frame's sample count grows
   by inc / mod of a sample: the per-Z80-cycle rates 176 / 13,125 (NTSC) and
   9,600 / 709,379 (PAL) with the modulus tripled for three ticks a cycle
   (SMS-AUDIO section 1). Exact, so every frame is 801 or 802 samples (965 or
   966 on PAL) and F frames total floor(F x 3,504,512 / 4,375) (PAL
   floor(F x 685,094,400 / 709,379)). The PAL pair is the Master System's; the
   SG-1000 family's PAL frame keeps the NTSC tick clock and so uses the NTSC
   pair (956 or 957 samples a frame, F frames total
   floor(F x 4,186,688 / 4,375)). */
#define COGMASTER__AUDIO_INC_NTSC 176u
#define COGMASTER__AUDIO_MOD_NTSC 39375u
#define COGMASTER__AUDIO_INC_PAL 9600u
#define COGMASTER__AUDIO_MOD_PAL 2128137u

/* The most sample frames one video frame produces: the PAL count. */
#define COGMASTER__AUDIO_MAX_FRAMES 966u

/* The most records a host may ask the trace log to hold: 16 MiB. */
#define COGMASTER__TRACE_MAX (1u << 20)

/* Band-limited step synthesis. A level change adds a kernel (16 taps) into an
   impulse ring of 1,024 slots per output channel; each sample integrates one
   slot. Ring slots at and after head are saved: an event lands at most a
   sample past the frame's end, so the 32 saved slots hold every pending tap. */
#define COGMASTER__SYNTH_RING 1024u
#define COGMASTER__SYNTH_TAPS 16u
#define COGMASTER__SYNTH_SAVED 32u
#define COGMASTER__SYNTH_SOURCES 7u

/* Bounds that keep every int64 sum inside range, from the kernel table and
   the mixer (synth.c states the derivation next to its static assertions). A
   slot and the integrator are held at or below 2^56 in magnitude; the DC
   estimate in Q16 sample units at or below the integrator over 2^15. */
#define COGMASTER__SYNTH_SLOT_MAX (INT64_C(1) << 56)
#define COGMASTER__SYNTH_INTEG_MAX (INT64_C(1) << 56)
#define COGMASTER__SYNTH_DC_MAX (COGMASTER__SYNTH_INTEG_MAX / 32768)

/* Counters the cost tests read; never state. */
struct cogmaster__synth_stats {
    uint32_t kernel_apps; /* taps added to a ring */
    uint32_t clamps;      /* samples that left the int16 range */
    uint32_t max_index;   /* the largest sample index plus taps an event reached */
    uint32_t psg_steps;   /* PSG steps taken */
    uint32_t psg_writes;  /* bytes written to the PSG */
};

/* The synthesiser's saved and transient state. The phase is the fraction of
   a sample carried between frames, in [0, mod); the PCM is the last frame's
   output waiting for the host, channels interleaved. level is each source's
   last raw level and gained[source][channel] the gained level last fed to
   the ring, so only the difference enters it. */
struct cogmaster__synth {
    int64_t ring[2][COGMASTER__SYNTH_RING];
    int64_t integ[2];
    int64_t dc[2];
    uint32_t phase;
    uint32_t pcm_frames;    /* sample frames the last frame produced */
    uint32_t pcm_read;      /* of those, the frames the host has taken */
    uint32_t trace_pending; /* records waiting in the instance's trace log */
    uint32_t trace_dropped; /* appends the full log refused since the last drain */
    uint32_t head;          /* ring index of the sample the next frame starts with */
    uint32_t level[COGMASTER__SYNTH_SOURCES];
    uint32_t gained[COGMASTER__SYNTH_SOURCES][2];
    struct cogmaster__synth_stats stats;
    int16_t pcm[COGMASTER__AUDIO_MAX_FRAMES * 2u];
};

/* The Sega PSG's registers and counters (psg.c). at is the tick of the last
   step taken, a multiple of 48. period holds the three 10-bit tone periods;
   counter the three tone down-counters and, in [3], the noise rate counter;
   out the tone flip-flops and, in [3], the noise output bit; noise_div the
   noise divider's flip-flop; latch the register index (channel x 2, plus 1
   for an attenuation) the next data byte writes. */
struct cogmaster__psg {
    uint64_t at;
    uint16_t period[3];
    uint16_t counter[4];
    uint16_t lfsr;
    uint8_t out[4];
    uint8_t att[4];
    uint8_t noise;
    uint8_t noise_div;
    uint8_t latch;
};

/* The sensor's cost counters; never state and never read by behaviour. A sync is a call, a
   sample one dot the sensor has looked at and an edge one change of the sensed state. */
struct cogmaster__gun_stats {
    uint32_t samples, syncs, edges;
};

/* The diagnostic write counter; never saved and never read by behaviour. It counts a write to an
   I/O port no device decoded, at the two arms of cogmaster__io_out that mean exactly that. A
   memory write no board maps is reported instead by fault=unmapped_write with the fault's own
   device and address, so this counter does not move for it. */
struct cogmaster__diag_stats {
    uint32_t unmapped_writes;
};

/* The instance's cheat table: Game Genie read substitutions and the two
   work-RAM writes, Pro Action Replay and X-Terminator; host input, never
   machine state and never saved. count code lines precede the fixed array so
   the table is one interval for the state coverage proof; par_count caches how
   many of those lines are Pro Action Replay entries, so a frame with none
   returns at one compare, and xt_count caches the X-Terminator entries, so an
   accepted interrupt with none returns at one compare. */
struct cogmaster__cheats {
    uint32_t count;
    uint32_t par_count;
    uint32_t xt_count;
    struct cogmaster__cheat_code code[COGMASTER_CHEAT_MAX];
};

/* The boot ROM image, owned by one load-time allocation through the instance
   allocator: rom is NULL when none, size is 0, 1024, 8192, 131072 or 262144,
   and page holds the three $FFFD-$FFFF page registers. Last in the instance,
   so no hot offset shifts. */
struct cogmaster__bios {
    uint8_t *rom;
    uint32_t size;
    uint32_t crc32;
    uint8_t page[3];
};

struct cogmaster {
    cogmaster_allocator allocator; /* the caller's, copied at create */
    uint64_t frame;                /* frames run since load */
    uint64_t ticks;                /* ticks run since load */
    uint32_t machine;              /* resolved machine: SMS1, SMS2 or GG; valid while loaded */
    uint32_t video_mode;
    uint32_t region;  /* resolved region: EXPORT or JAPAN; valid while loaded */
    uint32_t tv;      /* resolved TV: NTSC or PAL; valid while loaded */
    uint32_t loaded;  /* 1 after a successful load */
    uint32_t fm_unit; /* resolved fm: 1 when the YM2413 is attached, else 0; valid while loaded */
    uint32_t fm_mask; /* the $F2 bits the profile keeps: 3 with the unit, else 0 */
    /* Work RAM: 1 KiB on the SG-1000, 2 KiB on the SC-3000, 8 KiB otherwise. */
    uint32_t ram_mask;
    uint32_t ram_length;
    struct cogmaster__counters counters;
    uint32_t fault_present;        /* 1 once a fault is recorded */
    struct cogmaster__fault fault; /* valid while fault_present */
    struct cogmaster__z80 z80;
    struct cogmaster__bus bus;
    struct cogmaster__vdp vdp;
    struct cogmaster__cart cart;
    struct cogmaster__mapper mapper;
    /* The 93C46 on the Sega EEPROM board; zero and unused on every other board. */
    struct cogmaster__eeprom eeprom;
    struct cogmaster__io io;
    /* Derived from io.mem_ctrl and bios.size by cogmaster__bus_decode, which every writer of those
       two must call; only mem_read reads it. It is 1 when a read may be undriven or answered by the
       BIOS, so the hot path tests one byte. */
    uint8_t mem_slow;
    struct cogmaster__port ports[2]; /* the two controller ports' device blocks */
    uint32_t render_line;
    uint32_t render_x; /* next unrendered dot of render_line */
    cogmaster_input pending_input, input;
    uint8_t input_read;
    /* The keyboard matrix's ghosted column masks for rows 0-6, derived from input.keys once per
       frame and after a state load; never saved (a derived cache). Bit c set means column c reads
       low when row r is driven low, directly or through the bipartite ghosting path. */
    uint16_t ppi_ghost[7];
    struct cogmaster__gun_stats gun_stats;   /* counters the cost tests read; never saved */
    struct cogmaster__diag_stats diag_stats; /* the diagnostic write counter; never saved */
    /* The controllers the matched table row names, per port, as COGMASTER_DEVICE_* values. They
       are derived at load and are not saved; zero (a pad) when no row matched. */
    uint8_t table_device[2];
    struct cogmaster__synth synth;
    struct cogmaster__psg psg;
    /* The YM2413, reset at every load and reset and run only with fm_unit; fm_next is the tick
       its next sample completes at, a multiple of 216. */
    struct cogmaster__opll opll;
    uint64_t fm_next;
    uint32_t trace_cap;                /* the host's trace_records, kept across loads */
    cogmaster_audio_record *trace_log; /* trace_cap records, allocated by the first load */
    uint8_t ram[COGMASTER__RAM_SIZE];
    uint16_t field[COGMASTER__FIELD_MAX_H][COGMASTER__FIELD_W]; /* RGB444 per dot */
    struct {
        uint32_t height, backdrop, par_num, par_den;
        cogmaster__rect crop;
        uint16_t pixels[COGMASTER__FIELD_MAX_H][COGMASTER__FIELD_W];
    } completed;
    struct {
        uint32_t height, y, backdrop;
        uint8_t frozen;
        uint16_t pixels[144][160];
    } lcd;
    /* The read-substitution table: host configuration, outside the state visitor. Placed
       immediately before the BIOS so no hot offset shifts. */
    struct cogmaster__cheats cheats;
    /* The boot ROM image: a pointer into one allocator-owned buffer, never the
       image itself. Last, so no hot offset shifts. */
    struct cogmaster__bios bios;
};

/* The fault each prevents: an instance that carries the image would be 128 or
   256 KiB larger, blow the host's stack on a create and copy every BIOS byte
   into the state. The pointer assertion fails first, naming the cause; the
   size gate then bounds the whole struct. The bound holds the measured 339,248
   bytes on 64-bit and the smaller 32-bit layout. */
_Static_assert(sizeof(((struct cogmaster *)0)->bios.rom) == sizeof(uint8_t *),
               "the instance carries a BIOS pointer, not the image");
_Static_assert(sizeof(struct cogmaster) < 340000u, "the instance never carries a BIOS image");

static inline int cogmaster__native_gg(const cogmaster *m)
{
    return m->video_mode == COGMASTER_VIDEO_GG;
}

/* Whether a Light Phaser is in force on either port. Every call into the sensor is behind this,
   so a console without one pays a compare at each site and nothing else. */
static inline int cogmaster__gun_attached(const cogmaster *m)
{
    return m->input.port1 == COGMASTER_DEVICE_LIGHT_PHASER ||
           m->input.port2 == COGMASTER_DEVICE_LIGHT_PHASER;
}

/* Shared revision facts: the 315-5124 masks VDP addresses and has no
   pull-ups on an undriven bus (SMS-VDP section 1; SMS-SYSTEM C5). The
   SG-1000's TMS9918A is a different part with its own port decode and
   Graphics II table masks (SMS-VDP section 2.1; MAME tms9928a.cpp). */
struct cogmaster__profile {
    uint8_t vdp_masks, bus_pullup, tms, legacy_masks;
};
/* The one field per-line and per-step code asks for. Kept as its own inline
   so a hot path costs one compare rather than building the whole struct. */
static inline int cogmaster__tms(const cogmaster *m)
{
    return m->machine == COGMASTER_MACHINE_SG1000 || m->machine == COGMASTER_MACHINE_SC3000;
}
/* The SC-3000 Survivors boards, whose block latch is an I/O register the I/O chip must answer
   before its unmapped counter, and whose 32 KiB of cartridge RAM answers $8000-$FFFF. The board
   dispatch stays in the mapper; this is the one board fact the chip needs, kept here so io.c
   never reads the cartridge record (the no_title_table gate). */
static inline int cogmaster__survivors(const cogmaster *m)
{
    return m->cart.board == COGMASTER__BOARD_MEGACART ||
           m->cart.board == COGMASTER__BOARD_MULTICART;
}
/* The boards whose cartridge RAM answers all of $8000-$FFFF: the two Survivors boards and the
   SC-3000 BASIC Level 3 cartridge. This is the window fact alone; the block latch the I/O chip
   answers stays cogmaster__survivors above, so a BASIC Level 3 write to $E0-$FF never latches a
   block. The 32 KiB window is answered before the mapper and before the console's work RAM, so it
   shadows the SC-3000's 2 KiB (MAME sega8_basic_l3_device, src/devices/bus/sega8/rom.cpp at the
   pinned commit, BSD-3-Clause). */
static inline int cogmaster__survivors_window(const cogmaster *m)
{
    return cogmaster__survivors(m) || m->cart.board == COGMASTER__BOARD_BASIC_L3;
}
static inline struct cogmaster__profile cogmaster__profile(const cogmaster *m)
{
    struct cogmaster__profile p;
    p.vdp_masks = (uint8_t)(m->machine == COGMASTER_MACHINE_SMS1);
    p.bus_pullup = p.vdp_masks ? 0u : 0xFFu;
    p.tms = (uint8_t)cogmaster__tms(m);
    p.legacy_masks = (uint8_t)(m->machine == COGMASTER_MACHINE_SMS1 || p.tms);
    return p;
}

/* The mode select nibble M4 M3 M2 M1: M4 and M2 in register 0 bits 2 and 1, M3 and M1 in
   register 1 bits 3 and 4 (SMS-VDP section 2.5). */
static inline uint32_t cogmaster__vdp_mode(const cogmaster *m)
{
    const uint8_t *r = m->vdp.reg;
    return ((uint32_t)(r[0] & 4u) << 1) | ((r[1] & 8u) >> 1) | (r[0] & 2u) | ((r[1] & 16u) >> 4);
}

/* What the renderer does with the mode select nibble. Mode 4 is the nibble with M4 set; the
   315-5124 also treats the extended heights as invalid text, so only 8, 10 and 12 draw there
   (SMS-VDP section 2.5). The Graphics I, text, Graphics II and multicolour nibbles, 0, 1, 2 and
   4, are LEGACY on every profile except the native Game Gear LCD, which has no such modes. Every
   other nibble is BLOCKED. The TMS9918A renders the same four modes on the SG-1000 and faults on
   every other nibble, including 3, 5, 6, 7 and any forced nibble from 8 to 15 (SMS-VDP section 7).
 */
enum { COGMASTER__VDP_MODE4, COGMASTER__VDP_LEGACY, COGMASTER__VDP_BLOCKED };
static inline uint32_t cogmaster__vdp_class(const cogmaster *m)
{
    uint32_t mode = cogmaster__vdp_mode(m);
    if (cogmaster__tms(m)) {
        return (mode == 0u || mode == 1u || mode == 2u || mode == 4u) ? COGMASTER__VDP_LEGACY
                                                                      : COGMASTER__VDP_BLOCKED;
    }
    int mode4 = cogmaster__profile(m).vdp_masks ? (mode == 8u || mode == 10u || mode == 12u)
                                                : (mode >= 8u && mode != 9u && mode != 13u);
    if (mode4) {
        return COGMASTER__VDP_MODE4;
    }
    return (mode == 0u || mode == 1u || mode == 2u || mode == 4u) && !cogmaster__native_gg(m)
               ? COGMASTER__VDP_LEGACY
               : COGMASTER__VDP_BLOCKED;
}

/* The six-bit CRAM colour as RGB444: each two-bit channel c becomes 5c (0, 5, 10, 15). */
static inline uint16_t cogmaster__vdp_rgb444(uint32_t c)
{
    return (uint16_t)(((c & 3u) * 5u) | (((c >> 2) & 3u) * 5u << 4) | (((c >> 4) & 3u) * 5u << 8));
}

/* The public layouts, pinned on every target. P is the pointer size; on
   64-bit targets a pointer after a leading size field starts at P, leaving 4
   alignment bytes. */
#define COGMASTER__P sizeof(void *)
_Static_assert(offsetof(cogmaster_allocator, alloc) == 0, "allocator.alloc");
_Static_assert(offsetof(cogmaster_allocator, free) == COGMASTER__P, "allocator.free");
_Static_assert(offsetof(cogmaster_allocator, user) == 2 * COGMASTER__P, "allocator.user");
_Static_assert(sizeof(cogmaster_allocator) == 3 * COGMASTER__P, "allocator size");

_Static_assert(offsetof(cogmaster_config, size) == 0, "config.size");
_Static_assert(offsetof(cogmaster_config, allocator) == COGMASTER__P, "config.allocator");
_Static_assert(offsetof(cogmaster_config, trace_records) == 4 * COGMASTER__P,
               "config.trace_records");
/* The field after the allocator, and on 64-bit an explicit pad to a multiple of P. */
_Static_assert(sizeof(cogmaster_config) == 5 * COGMASTER__P, "config size");

_Static_assert(offsetof(cogmaster_versions, size) == 0, "versions.size");
_Static_assert(offsetof(cogmaster_versions, library_major) == 4, "versions.library_major");
_Static_assert(offsetof(cogmaster_versions, library_minor) == 8, "versions.library_minor");
_Static_assert(offsetof(cogmaster_versions, library_patch) == 12, "versions.library_patch");
_Static_assert(offsetof(cogmaster_versions, api) == 16, "versions.api");
_Static_assert(offsetof(cogmaster_versions, abi) == 20, "versions.abi");
_Static_assert(offsetof(cogmaster_versions, behaviour) == 24, "versions.behaviour");
_Static_assert(offsetof(cogmaster_versions, state) == 28, "versions.state");
_Static_assert(offsetof(cogmaster_versions, state_oldest_behaviour) == 32,
               "versions.state_oldest_behaviour");
_Static_assert(sizeof(cogmaster_versions) == 36, "versions size");

_Static_assert(offsetof(cogmaster_media, size) == 0, "media.size");
_Static_assert(offsetof(cogmaster_media, image) == COGMASTER__P, "media.image");
_Static_assert(offsetof(cogmaster_media, image_size) == 2 * COGMASTER__P, "media.image_size");
_Static_assert(offsetof(cogmaster_media, machine) == 3 * COGMASTER__P, "media.machine");
_Static_assert(offsetof(cogmaster_media, region) == 3 * COGMASTER__P + 4, "media.region");
_Static_assert(offsetof(cogmaster_media, tv) == 3 * COGMASTER__P + 8, "media.tv");
_Static_assert(offsetof(cogmaster_media, video_mode) == (COGMASTER__P == 8 ? 40 : 24),
               "media.video_mode");
/* Explicit pad to the next word, so fm starts at 48 on 64-bit and 28 on 32-bit. */
_Static_assert(offsetof(cogmaster_media, fm) == (COGMASTER__P == 8 ? 48 : 28), "media.fm");
#if UINTPTR_MAX > UINT32_MAX
_Static_assert(offsetof(cogmaster_media, reserved3) == 52, "media.reserved3");
#endif
_Static_assert(offsetof(cogmaster_media, bios) == (COGMASTER__P == 8 ? 56 : 32), "media.bios");
_Static_assert(offsetof(cogmaster_media, bios_size) == (COGMASTER__P == 8 ? 64 : 36),
               "media.bios_size");
_Static_assert(offsetof(cogmaster_media, unidentified_battery) == (COGMASTER__P == 8 ? 72 : 40),
               "media.unidentified_battery");
#if UINTPTR_MAX > UINT32_MAX
_Static_assert(offsetof(cogmaster_media, reserved4) == 76, "media.reserved4");
#endif
_Static_assert(sizeof(cogmaster_media) == (COGMASTER__P == 8 ? 80 : 44), "media size");

_Static_assert(offsetof(cogmaster_info, size) == 0, "info.size");
_Static_assert(offsetof(cogmaster_info, machine) == 4, "info.machine");
_Static_assert(offsetof(cogmaster_info, crop_w) == 8, "info.crop_w");
_Static_assert(offsetof(cogmaster_info, crop_h) == 12, "info.crop_h");
_Static_assert(offsetof(cogmaster_info, field_w) == 16, "info.field_w");
_Static_assert(offsetof(cogmaster_info, field_h) == 20, "info.field_h");
_Static_assert(offsetof(cogmaster_info, max_w) == 24, "info.max_w");
_Static_assert(offsetof(cogmaster_info, max_h) == 28, "info.max_h");
_Static_assert(offsetof(cogmaster_info, fps_num) == 32, "info.fps_num");
_Static_assert(offsetof(cogmaster_info, fps_den) == 36, "info.fps_den");
_Static_assert(offsetof(cogmaster_info, par_num) == 40, "info.par_num");
_Static_assert(offsetof(cogmaster_info, par_den) == 44, "info.par_den");
_Static_assert(offsetof(cogmaster_info, region) == 48, "info.region");
_Static_assert(offsetof(cogmaster_info, tv) == 52, "info.tv");
_Static_assert(offsetof(cogmaster_info, video_mode) == 56, "info.video_mode");
_Static_assert(offsetof(cogmaster_info, audio_channels) == 60, "info.audio_channels");
_Static_assert(offsetof(cogmaster_info, fm) == 64, "info.fm");
_Static_assert(offsetof(cogmaster_info, default_port1) == 68, "info.default_port1");
_Static_assert(offsetof(cogmaster_info, default_port2) == 72, "info.default_port2");
_Static_assert(offsetof(cogmaster_info, bios_size) == 76, "info.bios_size");
_Static_assert(sizeof(cogmaster_info) == 80, "info size");

_Static_assert(offsetof(cogmaster_frame, size) == 0, "frame.size");
_Static_assert(offsetof(cogmaster_frame, pixels) == COGMASTER__P, "frame.pixels");
_Static_assert(offsetof(cogmaster_frame, pitch_bytes) == 2 * COGMASTER__P, "frame.pitch_bytes");
_Static_assert(offsetof(cogmaster_frame, flags) == 2 * COGMASTER__P + 4, "frame.flags");
_Static_assert(offsetof(cogmaster_frame, x) == 2 * COGMASTER__P + 8, "frame.x");
_Static_assert(offsetof(cogmaster_frame, y) == 2 * COGMASTER__P + 12, "frame.y");
_Static_assert(offsetof(cogmaster_frame, w) == 2 * COGMASTER__P + 16, "frame.w");
_Static_assert(offsetof(cogmaster_frame, h) == 2 * COGMASTER__P + 20, "frame.h");
_Static_assert(offsetof(cogmaster_frame, field_h) == 2 * COGMASTER__P + 24, "frame.field_h");
_Static_assert(offsetof(cogmaster_frame, backdrop_rgb444) == 2 * COGMASTER__P + 28,
               "frame.backdrop_rgb444");
_Static_assert(sizeof(cogmaster_frame) == 2 * COGMASTER__P + 32, "frame size");

_Static_assert(offsetof(cogmaster_run_result, size) == 0, "run_result.size");
_Static_assert(offsetof(cogmaster_run_result, stop) == 4, "run_result.stop");
_Static_assert(offsetof(cogmaster_run_result, overshoot_ticks) == 8, "run_result.overshoot_ticks");
_Static_assert(offsetof(cogmaster_run_result, lagged) == 12, "run_result.lagged");
_Static_assert(offsetof(cogmaster_run_result, display_enabled) == 16, "run_result.display_enabled");
_Static_assert(offsetof(cogmaster_run_result, glasses) == 20, "run_result.glasses");
_Static_assert(sizeof(cogmaster_run_result) == 24, "run_result size");
_Static_assert(sizeof(cogmaster_input) == 60, "input size");
_Static_assert(offsetof(cogmaster_input, p1) == 4, "input.p1");
_Static_assert(offsetof(cogmaster_input, p2) == 8, "input.p2");
_Static_assert(offsetof(cogmaster_input, pause) == 12, "input.pause");
_Static_assert(offsetof(cogmaster_input, reset) == 16, "input.reset");
_Static_assert(offsetof(cogmaster_input, start) == 20, "input.start");
_Static_assert(offsetof(cogmaster_input, port1) == 24, "input.port1");
_Static_assert(offsetof(cogmaster_input, port2) == 28, "input.port2");
_Static_assert(offsetof(cogmaster_input, x1) == 32, "input.x1");
_Static_assert(offsetof(cogmaster_input, y1) == 36, "input.y1");
_Static_assert(offsetof(cogmaster_input, x2) == 40, "input.x2");
_Static_assert(offsetof(cogmaster_input, y2) == 44, "input.y2");
_Static_assert(offsetof(cogmaster_input, keys) == 48, "input.keys");
/* MSVC's C offsetof takes a member name, not a subscript (error C2057), so the
   two cells are pinned by the array's size and element width: 48 + 4 and
   48 + 8 are 52 and 56. */
_Static_assert(sizeof(((cogmaster_input *)0)->keys) == 12, "input.keys size");
_Static_assert(sizeof(((cogmaster_input *)0)->keys[0]) == 4, "input.keys element");

_Static_assert(offsetof(cogmaster_fault, size) == 0, "fault.size");
_Static_assert(offsetof(cogmaster_fault, present) == 4, "fault.present");
_Static_assert(offsetof(cogmaster_fault, frame) == 8, "fault.frame");
_Static_assert(offsetof(cogmaster_fault, line) == 16, "fault.line");
_Static_assert(offsetof(cogmaster_fault, dot) == 20, "fault.dot");
_Static_assert(offsetof(cogmaster_fault, pc) == 24, "fault.pc");
_Static_assert(offsetof(cogmaster_fault, addr) == 26, "fault.addr");
_Static_assert(offsetof(cogmaster_fault, opcode) == 28, "fault.opcode");
_Static_assert(offsetof(cogmaster_fault, width) == 29, "fault.width");
_Static_assert(offsetof(cogmaster_fault, device) == 30, "fault.device");
_Static_assert(offsetof(cogmaster_fault, kind) == 31, "fault.kind");
_Static_assert(sizeof(cogmaster_fault) == 32, "fault size");

_Static_assert(offsetof(cogmaster_cart_info, size) == 0, "cart_info.size");
_Static_assert(offsetof(cogmaster_cart_info, image_size) == 4, "cart_info.image_size");
_Static_assert(offsetof(cogmaster_cart_info, body_offset) == 8, "cart_info.body_offset");
_Static_assert(offsetof(cogmaster_cart_info, header_at) == 12, "cart_info.header_at");
_Static_assert(offsetof(cogmaster_cart_info, checksum) == 16, "cart_info.checksum");
_Static_assert(offsetof(cogmaster_cart_info, checksum_ok) == 20, "cart_info.checksum_ok");
_Static_assert(offsetof(cogmaster_cart_info, product_code) == 24, "cart_info.product_code");
_Static_assert(offsetof(cogmaster_cart_info, version) == 28, "cart_info.version");
_Static_assert(offsetof(cogmaster_cart_info, region_code) == 32, "cart_info.region_code");
_Static_assert(offsetof(cogmaster_cart_info, rom_size_code) == 36, "cart_info.rom_size_code");
_Static_assert(offsetof(cogmaster_cart_info, machine_guess) == 40, "cart_info.machine_guess");
_Static_assert(offsetof(cogmaster_cart_info, region_guess) == 44, "cart_info.region_guess");
_Static_assert(offsetof(cogmaster_cart_info, board) == 48, "cart_info.board");
_Static_assert(offsetof(cogmaster_cart_info, identified) == 52, "cart_info extension");
_Static_assert(offsetof(cogmaster_cart_info, default_port1) == 528, "cart_info.default_port1");
_Static_assert(offsetof(cogmaster_cart_info, default_port2) == 532, "cart_info.default_port2");
_Static_assert(sizeof(cogmaster_cart_info) == 536, "cart_info size");

/* cogmaster_audio: the buffer pointer first, then four counters. */
_Static_assert(offsetof(cogmaster_audio, size) == 0, "audio.size");
_Static_assert(offsetof(cogmaster_audio, samples) == COGMASTER__P, "audio.samples");
_Static_assert(offsetof(cogmaster_audio, capacity) == 2 * COGMASTER__P, "audio.capacity");
_Static_assert(offsetof(cogmaster_audio, written) == 2 * COGMASTER__P + 4, "audio.written");
_Static_assert(offsetof(cogmaster_audio, channels) == 2 * COGMASTER__P + 8, "audio.channels");
_Static_assert(offsetof(cogmaster_audio, dropped) == 2 * COGMASTER__P + 12, "audio.dropped");
_Static_assert(sizeof(cogmaster_audio) == 2 * COGMASTER__P + 16, "audio size");

/* One trace record is 16 bytes, never hashed as memory; the trace struct is
   the buffer pointer between its size and three counters. */
_Static_assert(offsetof(cogmaster_audio_record, tick) == 0, "audio_record.tick");
_Static_assert(offsetof(cogmaster_audio_record, source) == 8, "audio_record.source");
_Static_assert(offsetof(cogmaster_audio_record, level) == 12, "audio_record.level");
_Static_assert(sizeof(cogmaster_audio_record) == 16, "audio_record size");
_Static_assert(offsetof(cogmaster_audio_trace, size) == 0, "audio_trace.size");
_Static_assert(offsetof(cogmaster_audio_trace, records) == COGMASTER__P, "audio_trace.records");
_Static_assert(offsetof(cogmaster_audio_trace, capacity) == 2 * COGMASTER__P,
               "audio_trace.capacity");
_Static_assert(offsetof(cogmaster_audio_trace, written) == 2 * COGMASTER__P + 4,
               "audio_trace.written");
_Static_assert(offsetof(cogmaster_audio_trace, dropped) == 2 * COGMASTER__P + 8,
               "audio_trace.dropped");
/* 2P + 12 bytes rounded up to a multiple of P: 32 on 64-bit, 20 on 32-bit. */
_Static_assert(sizeof(cogmaster_audio_trace) == (COGMASTER__P == 8 ? 32 : 20), "audio_trace size");

/* The size of each struct as first released. A caller's size tag below it
   is refused; each is pinned to the layout above, so appending a field later
   cannot move it. */
#define COGMASTER__FIRST_SIZE_CONFIG ((uint32_t)(4 * COGMASTER__P))
#define COGMASTER__FIRST_SIZE_MEDIA ((uint32_t)(4 * COGMASTER__P))
#define COGMASTER__FIRST_SIZE_FRAME ((uint32_t)(2 * COGMASTER__P + 32))
#define COGMASTER__FIRST_SIZE_INFO 48u
#define COGMASTER__FIRST_SIZE_VERSIONS 32u
#define COGMASTER__FIRST_SIZE_RUN_RESULT 12u
#define COGMASTER__FIRST_SIZE_FAULT 32u
#define COGMASTER__FIRST_SIZE_CART_INFO 52u
#define COGMASTER__FIRST_SIZE_AUDIO ((uint32_t)(2 * COGMASTER__P + 16))
#define COGMASTER__FIRST_SIZE_AUDIO_TRACE ((uint32_t)(COGMASTER__P == 8 ? 32 : 20))
#define COGMASTER__FIRST_SIZE_CHEAT 12u
_Static_assert(COGMASTER__FIRST_SIZE_CONFIG == offsetof(cogmaster_config, trace_records),
               "config first size");
_Static_assert(COGMASTER__FIRST_SIZE_MEDIA == 4 * COGMASTER__P, "media first size");
_Static_assert(COGMASTER__FIRST_SIZE_FRAME == sizeof(cogmaster_frame), "frame first size");
_Static_assert(COGMASTER__FIRST_SIZE_INFO == offsetof(cogmaster_info, region), "info first size");
_Static_assert(COGMASTER__FIRST_SIZE_VERSIONS ==
                   offsetof(cogmaster_versions, state_oldest_behaviour),
               "versions first size");
_Static_assert(COGMASTER__FIRST_SIZE_RUN_RESULT == offsetof(cogmaster_run_result, lagged),
               "run_result first size");
_Static_assert(COGMASTER__FIRST_SIZE_FAULT == sizeof(cogmaster_fault), "fault first size");
_Static_assert(COGMASTER__FIRST_SIZE_CART_INFO == offsetof(cogmaster_cart_info, identified),
               "cart_info first size");
_Static_assert(COGMASTER__FIRST_SIZE_AUDIO == sizeof(cogmaster_audio), "audio first size");
_Static_assert(COGMASTER__FIRST_SIZE_AUDIO_TRACE == sizeof(cogmaster_audio_trace),
               "audio_trace first size");
/* cogmaster_cheat: size, address, compare, data, three tail pad bytes, then
   the four-byte kind at 12. FIRST_SIZE_CHEAT is the legacy caller's 12 bytes,
   which is exactly where kind begins; a caller that declares only 12 bytes
   reads kind as zero, a Game Genie code. */
_Static_assert(offsetof(cogmaster_cheat, address) == 4, "cheat.address");
_Static_assert(offsetof(cogmaster_cheat, compare) == 6, "cheat.compare");
_Static_assert(offsetof(cogmaster_cheat, data) == 8, "cheat.data");
_Static_assert(COGMASTER__FIRST_SIZE_CHEAT == offsetof(cogmaster_cheat, kind),
               "cheat first size is where kind begins");
_Static_assert(offsetof(cogmaster_cheat, kind) == 12, "cheat.kind");
_Static_assert(sizeof(cogmaster_cheat) == 16u, "cheat size");
_Static_assert(COGMASTER__CHEAT_KIND_GAME_GENIE == COGMASTER_CHEAT_KIND_GAME_GENIE,
               "internal Game Genie kind matches the public value");
_Static_assert(COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY == COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY,
               "internal Pro Action Replay kind matches the public value");
_Static_assert(COGMASTER__CHEAT_KIND_X_TERMINATOR == COGMASTER_CHEAT_KIND_X_TERMINATOR,
               "internal X-Terminator kind matches the public value");

/* Input structs: OK when the size tag at s is at least first and at most
   4096, and every byte past ours is zero; ERR_STRUCT_SIZE otherwise. */
cogmaster_status cogmaster__check_size(const void *s, uint32_t first, uint32_t ours);

/* Output structs: OK when the size tag at s is at least first, with no upper
   bound; ERR_STRUCT_SIZE otherwise. */
cogmaster_status cogmaster__check_out_size(const void *s, uint32_t first);

/* Writes min(caller's size tag, ours) bytes of the fully built struct full to
   out; bytes past ours are left as the caller set them. */
void cogmaster__write_out(void *out, const void *full, uint32_t ours);

/* Records f as the instance's fault unless one is already recorded since
   load or reset: the first fault wins. */
void cogmaster__fault_record(cogmaster *m, const struct cogmaster__fault *f);

/* Records a fault of kind on device at the bus address addr, stamped with
   the beam and the running instruction. Call sites are cold arms only. */
void cogmaster__bus_fault(cogmaster *m, uint16_t addr, uint8_t device, uint8_t kind);

/* CRC-32 as in Ethernet and PNG: reflected polynomial 0xEDB88320, initial
   value and final XOR 0xFFFFFFFF. Continue a running CRC by passing it back
   as crc; start from 0. */
uint32_t cogmaster__crc32(uint32_t crc, const uint8_t *p, size_t n);

/* The beam at the frame origin with ticks 0 and the first frame's deadline
   one frame away. Load and both resets call it. */
void cogmaster__bus_origin(cogmaster *m);

/* Where the beam is, as line x 684 + tick, when the bus was last synced at
   tick at in frame frame; at must lie within one frame of the frame's
   start. */
uint32_t cogmaster__bus_beam_at(const cogmaster *m, uint64_t frame, uint64_t at);

/* The loaded TV's frame length in ticks and in lines. */
uint32_t cogmaster__frame_ticks(const cogmaster *m);
uint32_t cogmaster__frame_lines(const cogmaster *m);

/* Brings the beam up to m->ticks. */
void cogmaster__bus_sync(cogmaster *m);
void cogmaster__bus_decode(cogmaster *m);

/* A device write to work RAM that is not a CPU cycle: answers the SG RAM window first, then work
   RAM when $3E bit 4 leaves it selected, and writes nothing otherwise. No beam sync, no fault
   record and no bus last-data update. */
void cogmaster__bus_poke_ram(cogmaster *m, uint16_t addr, uint8_t v);

/* Runs the Z80 until the frame deadline and returns the overshoot in ticks;
   the next frame's deadline is one frame after this one's. */
uint32_t cogmaster__bus_run_frame(cogmaster *m);

/* The control code in the second control byte's bits 7-6 that selects colour
   RAM on the 315-5124 (SMS-VDP section 2.2). The fast-boot hand-off leaves the
   address/code latch in this mode at CRAM $10. */
#define COGMASTER__VDP_CODE_CRAM_WRITE 3u

/* The VDP as load and reset leave it before the boot step: the power-on device
   reset, registers zero except R2 $0E and R10 $FF (MAME's tms9928a reset),
   status, latch and Pause clear; power also zeroes VRAM and CRAM. The fast-boot
   hand-off overlays the sourced BIOS table afterwards; a BIOS power-on keeps
   this state. */
void cogmaster__vdp_reset(cogmaster *m, int power);

/* The tick of the next VDP event on line after tick t, or the line's
   length when none is left. */
uint32_t cogmaster__vdp_next_event(const cogmaster *m, uint32_t line, uint32_t t);

/* Runs the event at tick t of line; the bus calls it when the beam reaches
   a tick cogmaster__vdp_next_event named. */
void cogmaster__vdp_event(cogmaster *m, uint32_t line, uint32_t t);

/* A CPU access to a decoded VDP port at the beam position. */
uint8_t cogmaster__vdp_read(cogmaster *m, uint32_t port);
void cogmaster__vdp_write(cogmaster *m, uint32_t port, uint8_t v);
void cogmaster__vdp_latch_h(cogmaster *m);
/* The H counter at an in-line tick, pure; and the latch of it at that tick. */
uint8_t cogmaster__vdp_hcount_at(const cogmaster *m, uint32_t tick);
void cogmaster__vdp_latch_h_at(cogmaster *m, uint32_t tick);
void cogmaster__vdp_render_to(cogmaster *m, uint32_t end);
void cogmaster__vdp_sprite_scan(cogmaster *m, uint32_t line);
void cogmaster__vdp_render_until(cogmaster *m, uint32_t line, uint32_t x);
/* Whether a render now would record an unsupported-mode fault: the display is on and the mode has
   no renderer. The sensor leaves the renderer to its own schedule then. */
int cogmaster__vdp_render_blocked(const cogmaster *m);
/* Any legacy mode (Graphics I and II, text, multicolour): the dots [x0, x1) of one line
   (background and sprites; text draws no sprite), the sprite scan of a line, and palette entry n
   of those modes (src/vdp_legacy.c). */
void cogmaster__legacy_span(cogmaster *m, uint32_t line, uint32_t x0, uint32_t x1);
void cogmaster__legacy_sprite_scan(cogmaster *m, uint32_t line);
uint16_t cogmaster__legacy_colour(const cogmaster *m, uint32_t nibble);
#define COGMASTER__VDP_PRIORITY 32u
uint32_t cogmaster__vdp_background(const cogmaster *m, uint32_t x, uint32_t y);
uint32_t cogmaster__vdp_pattern_address(const cogmaster *m, uint32_t address);
uint32_t cogmaster__vdp_sat_address(const cogmaster *m, uint32_t offset);
uint32_t cogmaster__vdp_sprite_address(const cogmaster *m, uint32_t tile, uint32_t row);
void cogmaster__vdp_finish_field(cogmaster *m);
uint16_t cogmaster__vdp_backdrop(const cogmaster *m);

/* cogmaster_probe without the size tag: fills all of out (size 0) and
   returns OK, ERR_ARGUMENT for a NULL image, ERR_UNSUPPORTED_SIZE outside
   the load bounds (image_size filled, the rest zero), or
   ERR_UNSUPPORTED_BOARD with board 0 and every other field filled. Reads
   only image[0, n). */
cogmaster_status cogmaster__cart_probe(const void *image, size_t n, cogmaster_cart_info *out);

/* Store sites to each board's registers found by the board scan: count[]
   indexed by the family. Sega is the mapper registers; the others are the
   boards the scan can tell from a store alone. */
enum {
    COGMASTER__SCAN_SEGA,
    COGMASTER__SCAN_KOREAN,
    COGMASTER__SCAN_ZEMINA,
    COGMASTER__SCAN_4PAK,
    COGMASTER__SCAN_JANGGUN,
    COGMASTER__SCAN_SEOJIN,
    COGMASTER__SCAN_188,
    COGMASTER__SCAN_FAMILIES
};
struct cogmaster__scan {
    uint32_t count[COGMASTER__SCAN_FAMILIES];
    /* Store sites inside the two Dahjee windows: $2000-$3FFF (A) and $D000-$F000 (B). */
    uint32_t dahjee_a, dahjee_b;
};
/* Counts absolute store sites at instruction boundaries over the first 32 KiB
   of b[0, body): LD (nn),A by register family, and every absolute store into
   the two Dahjee spans. Reads only that span; no allocation. */
void cogmaster__cart_scan(const uint8_t *b, size_t body, struct cogmaster__scan *out);

/* Copies a probed image into a new allocator buffer described by out, which
   the caller installs with cogmaster__cart_install. ERR_NO_MEMORY changes
   nothing. */
cogmaster_status cogmaster__cart_copy(cogmaster *m, const uint8_t *image, size_t n,
                                      const cogmaster_cart_info *p, struct cogmaster__cart *out);

/* The SG-1000 RAM window a catalog row names: its slot on the ROM-only board for
   either SG-1000-family machine, or the 2 KiB window an SC-3000 row declares. */
struct cogmaster__cart_fact;
uint32_t cogmaster__sg_window_row(const struct cogmaster__cart_fact *fact);

/* Frees the instance's image, if any, and installs c (which may be empty). */
void cogmaster__cart_install(cogmaster *m, const struct cogmaster__cart *c);

/* Copies a BIOS image into a new allocator buffer described by out, which the
   caller installs with cogmaster__bios_install. ERR_NO_MEMORY changes nothing. */
cogmaster_status cogmaster__bios_copy(cogmaster *m, const uint8_t *image, size_t n,
                                      struct cogmaster__bios *out);

/* Frees the instance's BIOS image, if any, and installs b (which may be empty). */
void cogmaster__bios_install(cogmaster *m, const struct cogmaster__bios *b);
uint32_t cogmaster__battery_length(const cogmaster *m);
/* Marks probe as a 32 KiB battery when it is an unidentified image on the Sega board of a Master
   System or Game Gear, and returns 1; otherwise changes nothing and returns 0. */
int cogmaster__battery_assume(cogmaster_cart_info *probe, uint32_t machine);
void cogmaster__battery_write(cogmaster *m, uint32_t offset, uint8_t value);

/* The 93C46. reset gives the powered-up chip: writes disabled, idle, chip select
   low. write takes the byte a game wrote to the cartridge window and changes
   image, 128 bytes, only when it completes a WRITE, ERASE, WRAL or ERAL that
   leaves a byte different; it returns 1 then and 0 otherwise. read is the byte
   a game reads back from the window. */
void cogmaster__eeprom_reset(struct cogmaster__eeprom *e);
uint32_t cogmaster__eeprom_write(struct cogmaster__eeprom *e, uint8_t *image, uint8_t v);
uint8_t cogmaster__eeprom_read(const struct cogmaster__eeprom *e);

/* The mapper. read and write take an address below $C000; write also takes
   the Sega registers at $FFFC-$FFFF, which the bus stores in work RAM too.
   reset sets the registers the board powers up with: power is nonzero for a
   power-on reset and zero for a soft reset, which only a board whose latch has
   no reset line can tell apart. */
uint8_t cogmaster__mapper_read(const cogmaster *m, uint16_t addr);
void cogmaster__mapper_write(cogmaster *m, uint16_t addr, uint8_t v);
void cogmaster__mapper_reset(cogmaster *m, int power);

/* The cheat table. add appends a Game Genie code or returns a COGMASTER__CHEAT_*
   reason, changing nothing on a refusal; add_kind admits any of the three kinds
   and takes the kind separately so the public wrapper can read it through a size
   guard; apply returns the substituted byte for a matching read; reset clears
   the table (a successful load does, a SOFT or POWER reset does not). */
uint32_t cogmaster__cheat_add(cogmaster *m, const struct cogmaster__cheat_code *c);
uint32_t cogmaster__cheat_add_kind(cogmaster *m, const struct cogmaster__cheat_code *c,
                                   uint32_t kind);
uint8_t cogmaster__cheat_apply(const cogmaster *m, uint16_t addr, uint8_t v);
/* The once-per-frame Pro Action Replay write: returns at the cached count when
   no Pro Action Replay entry is stored, otherwise writes every one of them to
   work RAM in slot order. Allocates nothing, records no fault and leaves the
   bus's last-data byte alone. */
void cogmaster__cheat_write_ram(cogmaster *m);
/* The interrupt-apply X-Terminator write: returns at the cached count when no
   X-Terminator entry is stored, otherwise writes every one of them to work RAM
   in slot order. Same contract as the frame write: allocates nothing, records
   no fault and leaves the bus's last-data byte alone. */
void cogmaster__cheat_write_ram_interrupt(cogmaster *m);
void cogmaster__cheat_reset(cogmaster *m);
/* The boards outside the mapper's three switch arms: same contract, same
   address range. reset runs after the registers are cleared. */
uint8_t cogmaster__mapext_read(const cogmaster *m, uint16_t addr);
void cogmaster__mapext_write(cogmaster *m, uint16_t addr, uint8_t v);
void cogmaster__mapext_reset(cogmaster *m);

/* The I/O ports outside the VDP's: the bus calls these for every other
   port address (the full 16-bit address). open_bus returns what an undriven
   read sees and counts it. reset sets the power-on port values. */
uint8_t cogmaster__io_in(cogmaster *m, uint16_t port);
void cogmaster__io_out(cogmaster *m, uint16_t port, uint8_t v);
uint8_t cogmaster__io_open_bus(cogmaster *m);
void cogmaster__io_reset(cogmaster *m);
/* A write at $FFF8-$FFFF that reached work RAM's mirror: the Sega mapper registers at $FFFC and up,
   the 3-D glasses eye below them. Faults as the bus does when it reaches nothing. */
void cogmaster__io_glasses_write(cogmaster *m, uint16_t addr, uint8_t v);
/* Every $3F write: the latch of the H counter on a rising TH lives here. */
void cogmaster__io_th_changed(cogmaster *m, uint8_t old_ctrl, uint8_t new_ctrl, uint64_t tick);
/* The Light Phaser sensor: sync runs it up to the beam, finish ends the old picture's scan and wrap
   arms the next picture (after the height changes). */
void cogmaster__gun_sync(cogmaster *m);
void cogmaster__gun_finish(cogmaster *m);
void cogmaster__gun_wrap(cogmaster *m);
/* The sensor of a port saw light (lit 1) or stopped seeing it (0) at an in-line tick. */
void cogmaster__io_sensor_edge(cogmaster *m, uint32_t port, uint32_t lit, uint32_t tick);
/* The six pins a port's device drives (b0-b3 D0-D3, b4 TL, b5 TR), 0 = low.
   Port is 0 or 1. Pure. */
uint8_t cogmaster__ports_pins(const cogmaster *m, uint32_t port, uint64_t tick);
/* The SC-3000's 8255 PPI at $DC-$DF: port A, port B, port C and the control register, answered
   from the latches and, on keyboard row 7, the pads. Read pure; a write stores the latch. */
uint8_t cogmaster__ppi_read(const cogmaster *m, uint32_t port);
void cogmaster__ppi_write(cogmaster *m, uint32_t port, uint8_t value);
/* Rebuild the derived ghost cache from input.keys: called at the frame boundary after the pending
   input is latched and again after a state load, never per read. Bounded to the 19-node graph. */
void cogmaster__ppi_frame(cogmaster *m);
/* TH of a port changed to the wire level (0 or 1) at tick: a Sports Pad steps its read sequence;
   every other device ignores it. Called only on a change, so a port's edges alternate. */
void cogmaster__ports_th(cogmaster *m, uint32_t port, uint32_t wire, uint64_t tick);
/* Start of a frame, before the pending input becomes the input: a port whose device changed starts
   clean, the pending motion joins the devices' own accumulators, and the axes of both input
   records return to 0. */
void cogmaster__ports_frame(cogmaster *m);
/* Whether the instance's profile can take the device on a port. */
int cogmaster__device_ok(const cogmaster *m, uint32_t device);

/* The fast-boot hand-off: the CPU, RAM and VDP as the sourced BIOS leaves them,
   including IM 1 and the sourced register table. power also clears work RAM
   first. */
void cogmaster__boot_handoff(cogmaster *m, int power);
/* The state a BIOS starts from: reset Z80 at address 0, BIOS visible, nothing handed off. */
void cogmaster__boot_power_on(cogmaster *m, int power);

/* The synthesiser. reset runs last in load and in both resets, after the bus,
   the VDP power-on reset, the boot hand-off or BIOS power-on, and the mapper
   and I/O resets: power zeroes everything, a soft reset keeps the phase, ring,
   integrator, DC estimate, levels and the undrained PCM.
   frame_end runs when a frame's ticks are final and replaces the pending PCM
   with the frame's samples, counting any frames the host never took in the
   dropped counter. */
void cogmaster__synth_reset(cogmaster *m, int power);
void cogmaster__synth_frame_end(cogmaster *m);

/* Appends a level change to the host's trace log, if it asked for one, a full
   log counts the append in its dropped total instead. Records of one source
   are in tick order; across sources they are in the order the chips were
   brought up to date, so a consumer sorts by tick, source and emission index.
   Load and both resets empty the log, because ticks restart there. */
void cogmaster__synth_trace(cogmaster *m, uint64_t tick, uint32_t source, uint32_t level);

/* A sound source's level changed at tick (counted from the last load or reset)
   in the frame being run. Traces the raw level, gains it, and feeds the change
   to the ring as a band-limited step. Sources: 0 to 3 the PSG channels (bit 4
   output, bits 3 to 0 attenuation), 4 the Game Gear stereo mask; 5 and 6 are
   the FM unit's. Call only for frames already begun: state is saved between
   frames. */
void cogmaster__synth_level(cogmaster *m, uint64_t tick, uint32_t source, uint32_t level);

/* The PSG. reset gives the power-on constants with the step origin at tick 0;
   catch_up runs every step at a multiple of 48 ticks up to tick, inclusive;
   write catches up to tick, applies one byte and stamps the level changes at
   tick; level is what channel ch presents (bit 4 output, bits 3 to 0
   attenuation); snapshot hands every active source's level to the synthesiser
   at the current tick. */
void cogmaster__psg_reset(cogmaster *m);
void cogmaster__psg_catch_up(cogmaster *m, uint64_t tick);
void cogmaster__psg_write(cogmaster *m, uint64_t tick, uint8_t v);
uint32_t cogmaster__psg_level(const cogmaster *m, uint32_t ch);
void cogmaster__psg_snapshot(cogmaster *m);

/* The YM2413 unit, attached when fm_unit is set. A sample completes every 216 ticks
   (72 Z80 clocks) from tick 216 at a load or a reset, counted like the PSG's steps;
   catch_up runs every sample at or before tick, in order, and hands the sum, as 16 bits,
   to the synthesiser as source 5 when it changes; reset gives the power-on chip, the next
   sample at tick 216 and $F2 at 0. */
void cogmaster__fm_catch_up(cogmaster *m, uint64_t tick);
void cogmaster__fm_reset(cogmaster *m);

/* The largest gained level a source may hold in this profile, for the state
   bounds. */
uint32_t cogmaster__synth_gained_max(const cogmaster *m, uint32_t source);

/* One kernel table entry, Q15; every row sums to 32,768. For tests. */
int32_t cogmaster__synth_kernel(uint32_t row, uint32_t tap);

/* The test card's RGB444 colour at field dot (x, y) for a resolved machine. */
uint16_t cogmaster__testcard_pixel(uint32_t x, uint32_t y, uint32_t machine);

#endif /* COGMASTER_INTERNAL_H */
