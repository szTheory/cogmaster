/* cogmaster: a Sega Master System and Game Gear emulator core. Behaviour is described in docs/. */
#ifndef COGMASTER_H
#define COGMASTER_H

#include <stddef.h>
#include <stdint.h>

#include "cogmaster_version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define COGMASTER_API_VERSION 28
#define COGMASTER_ABI_VERSION 1
#define COGMASTER_BEHAVIOUR_REVISION 34
#define COGMASTER_STATE_FORMAT_VERSION 20
#define COGMASTER_STATE_OLDEST_BEHAVIOUR 30

typedef uint32_t cogmaster_status;
#define COGMASTER_STATUS_OK 0u
#define COGMASTER_STATUS_ERR_ARGUMENT 1u
#define COGMASTER_STATUS_ERR_STRUCT_SIZE 2u
#define COGMASTER_STATUS_ERR_NO_MEMORY 3u
#define COGMASTER_STATUS_ERR_BUFFER_TOO_SMALL 4u
#define COGMASTER_STATUS_ERR_NO_CONTENT 5u
#define COGMASTER_STATUS_ERR_PROFILE_REJECTED 6u
#define COGMASTER_STATUS_ERR_UNSUPPORTED_SIZE 7u
#define COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD 8u
#define COGMASTER_STATUS_ERR_SAVE_SIZE 9u
#define COGMASTER_STATUS_ERR_STATE_SIZE 10u
#define COGMASTER_STATUS_ERR_STATE_VERSION 11u
#define COGMASTER_STATUS_ERR_STATE_CORRUPT 12u
#define COGMASTER_STATUS_ERR_CHEAT_FULL 13u  /* the fixed code table is full */
#define COGMASTER_STATUS_ERR_CHEAT_RANGE 14u /* the address can never be patched */

#define COGMASTER_BATTERY_UNKNOWN 0u
#define COGMASTER_BATTERY_NONE 1u
#define COGMASTER_BATTERY_KNOWN 2u
#define COGMASTER_BATTERY_UNSUPPORTED 3u
#define COGMASTER_BATTERY_ASSUMED 4u /* a guessed span the host asked for */

typedef struct cogmaster_battery {
    uint32_t size;
    uint8_t *data;
    size_t length;
    uint32_t knowledge; /* COGMASTER_BATTERY_* */
    uint64_t generation;
} cogmaster_battery;

#define COGMASTER_MACHINE_AUTO 0u
#define COGMASTER_MACHINE_SMS2 1u
#define COGMASTER_MACHINE_GG 2u
#define COGMASTER_MACHINE_SMS1 3u
#define COGMASTER_MACHINE_SG1000 4u
#define COGMASTER_MACHINE_SC3000 5u /* 2 KiB of work RAM, no BIOS */

#define COGMASTER_REGION_AUTO 0u
#define COGMASTER_REGION_EXPORT 1u
#define COGMASTER_REGION_JAPAN 2u

#define COGMASTER_TV_AUTO 0u
#define COGMASTER_TV_NTSC 1u
#define COGMASTER_TV_PAL 2u

#define COGMASTER_FM_AUTO 0u
#define COGMASTER_FM_OFF 1u
#define COGMASTER_FM_ON 2u

#define COGMASTER_VIDEO_AUTO 0u
#define COGMASTER_VIDEO_SMS 1u
#define COGMASTER_VIDEO_GG 2u

#define COGMASTER_STOP_FRAME 0u

#define COGMASTER_FRAME_FULL_FIELD 1u

#define COGMASTER_RESET_SOFT 0u
#define COGMASTER_RESET_POWER 1u

#define COGMASTER_BOARD_ROM_ONLY 1u
#define COGMASTER_BOARD_SEGA 2u
#define COGMASTER_BOARD_CODEMASTERS 3u
#define COGMASTER_BOARD_KOREAN 4u
#define COGMASTER_BOARD_KOREAN_NB 5u
#define COGMASTER_BOARD_HICOM 6u
#define COGMASTER_BOARD_ZEMINA 7u
#define COGMASTER_BOARD_NEMESIS 8u
#define COGMASTER_BOARD_4PAK 9u
#define COGMASTER_BOARD_SEGA_EEPROM 10u /* Sega board with a 93C46 save chip */
#define COGMASTER_BOARD_MEGACART 11u    /* SC-3000 4 MiB board with a 32 KiB block latch */
#define COGMASTER_BOARD_JANGGUN 12u     /* six 8 KiB banks, four registers, a reversed read */
#define COGMASTER_BOARD_SEOJIN 13u      /* $FFF0 game select, first 1 KiB, inverted read */
#define COGMASTER_BOARD_KOREAN_188 14u  /* one 8 KiB base register, static first 16 KiB */
#define COGMASTER_BOARD_MULTICART 15u   /* SC-3000 2 MiB board with an I/O latch and 32 KiB SRAM */
/* SG-1000 Card Catcher: a passthrough with $0000-$7FFF from the card and $8000-$BFFF reading
   $FF; there is no register (MAME src/devices/bus/sega8/ccatch.cpp at pin 1d7a454ed79e,
   BSD-3-Clause). */
#define COGMASTER_BOARD_CARDCATCHER 16u
/* SC-3000 BASIC Level 3: ROM at $0000-$7FFF and 32 KiB of cartridge RAM answering $8000-$FFFF,
   the lower 16 KiB through the cartridge read path and the upper 16 KiB in place of the console's
   own 2 KiB (MAME sega8_basic_l3_device, src/devices/bus/sega8/rom.cpp at pin 1d7a454ed79e,
   BSD-3-Clause). MAME's own comment is a question and is recorded as its guess: "BASIC Level III
   cart featured 32K of oncart RAM, mapped at 0x8000-0xffff?"; its read and write comments still say
   8K while the code masks 32 KiB. */
#define COGMASTER_BOARD_BASIC_L3 17u
/* SC-3000 Music Editor: 8 KiB of read/write RAM at $8000-$9FFF with the ROM above it, modelled on
   that window only. MAME places a further 2 KiB at $C000-$C3FF, but its own source asks "or should
   it simply go to the 2K of SC3000 RAM???", so that 2 KiB is deliberately not installed and the
   console's own 2 KiB keeps $C000-$FFFF (MAME sega8_music_editor_device,
   src/devices/bus/sega8/rom.cpp at pin 1d7a454ed79e, BSD-3-Clause). */
#define COGMASTER_BOARD_MUSIC_EDITOR 18u
/* SG-1000 Terebi Oekaki: a drawing tablet on its own board. A write to $6000 with bit 0 clear
   latches the Y sample (y + $20) and with bit 0 set latches the X sample clamped to 4..251;
   $8000 reads the pen port only (0 touching, 1 up) with no BUSY bit 7; $A000 reads the latched
   sample unconditionally; a $A000 write is a no-op (MAME sega8_terebi_device,
   src/devices/bus/sega8/rom.cpp at pin 1d7a454ed79e, BSD-3-Clause). MAME's address-table comment
   describes a BUSY bit 7 and "return 0 when the pen is up", which the code it ships does neither
   of; the code is copied and the two disagreements are recorded in docs/boards.md. The tablet's aim
   and pen reuse the Light Phaser's input surface, and the Light Phaser is refused on the SC-3000,
   so the board is drivable on the SG-1000 profile only. */
#define COGMASTER_BOARD_TEREBI 19u

#define COGMASTER_BOARD_SOURCE_DB 1u
#define COGMASTER_BOARD_SOURCE_HEADER 2u
#define COGMASTER_BOARD_SOURCE_HEURISTIC 3u
#define COGMASTER_BOARD_SOURCE_DEFAULT 4u

#define COGMASTER_SPACE_BUS 0u

#define COGMASTER_FAULT_KIND_UNMAPPED_READ 1u
#define COGMASTER_FAULT_KIND_UNMAPPED_WRITE 2u
#define COGMASTER_FAULT_KIND_ROM_WRITE 3u
#define COGMASTER_FAULT_KIND_MAPPER_RANGE 4u
#define COGMASTER_FAULT_KIND_ED_UNDEFINED 5u
#define COGMASTER_FAULT_KIND_UNSUPPORTED_VIDEO_MODE 6u

#define COGMASTER_FAULT_DEVICE_NONE 0u
#define COGMASTER_FAULT_DEVICE_CPU 1u
#define COGMASTER_FAULT_DEVICE_CART 2u
#define COGMASTER_FAULT_DEVICE_RAM 3u
#define COGMASTER_FAULT_DEVICE_MAPPER 4u
#define COGMASTER_FAULT_DEVICE_CTRL 5u
#define COGMASTER_FAULT_DEVICE_VDP 6u

typedef struct cogmaster cogmaster;

typedef struct cogmaster_allocator {
    void *(*alloc)(void *user, size_t size); /* max_align_t-aligned */
    void (*free)(void *user, void *ptr, size_t size);
    void *user;
} cogmaster_allocator;

typedef struct cogmaster_config {
    uint32_t size;
    cogmaster_allocator allocator; /* alloc and free required */
    uint32_t trace_records;        /* audio trace log size in records, 0 for none */
#if UINTPTR_MAX > UINT32_MAX
    uint32_t reserved;
#endif
} cogmaster_config;

typedef struct cogmaster_audio {
    uint32_t size;
    int16_t *samples;  /* in: the caller's buffer */
    uint32_t capacity; /* in: sample frames it holds */
    uint32_t written;  /* out */
    uint32_t channels; /* out: 1 or 2 */
    uint32_t dropped;  /* out */
} cogmaster_audio;

typedef struct cogmaster_audio_record {
    uint64_t tick;
    uint32_t source;
    uint32_t level;
} cogmaster_audio_record;

typedef struct cogmaster_audio_trace {
    uint32_t size;
    cogmaster_audio_record *records; /* in: the caller's buffer */
    uint32_t capacity;               /* in: records it holds */
    uint32_t written;                /* out */
    uint32_t dropped;                /* out */
} cogmaster_audio_trace;

typedef struct cogmaster_versions {
    uint32_t size;
    uint32_t library_major, library_minor, library_patch;
    uint32_t api, abi, behaviour, state;
    uint32_t state_oldest_behaviour; /* 0 from an older library, which has no older load */
} cogmaster_versions;

typedef struct cogmaster_media {
    uint32_t size;
    const void *image; /* NULL with image_size 0: the built-in test card, or a BIOS-only boot when
                          bios is set */
    size_t image_size;
    uint32_t machine; /* COGMASTER_MACHINE_* */
    uint32_t region;  /* COGMASTER_REGION_* */
    uint32_t tv;      /* COGMASTER_TV_* */
#if UINTPTR_MAX > UINT32_MAX
    uint32_t reserved;
#endif
    uint32_t video_mode; /* COGMASTER_VIDEO_* */
#if UINTPTR_MAX > UINT32_MAX
    uint32_t reserved2;
#endif
    uint32_t fm; /* COGMASTER_FM_* */
#if UINTPTR_MAX > UINT32_MAX
    uint32_t reserved3;
#endif
    const void *bios; /* NULL with bios_size 0: fast boot; else see docs/bios.md */
    size_t bios_size;
    uint32_t unidentified_battery; /* 0 off, 1 on: see docs/saves.md */
#if UINTPTR_MAX > UINT32_MAX
    uint32_t reserved4;
#endif
} cogmaster_media;

typedef struct cogmaster_info {
    uint32_t size;
    uint32_t machine;
    uint32_t crop_w, crop_h;
    uint32_t field_w, field_h;
    uint32_t max_w, max_h;
    uint32_t fps_num, fps_den;
    uint32_t par_num, par_den;
    uint32_t region, tv;
    uint32_t video_mode;
    uint32_t audio_channels;               /* 1 or 2 */
    uint32_t fm;                           /* COGMASTER_FM_ON or COGMASTER_FM_OFF */
    uint32_t default_port1, default_port2; /* COGMASTER_DEVICE_*, 0 is a pad */
    uint32_t bios_size;                    /* 0 under fast boot, else 1024, 8192, 131072, 262144 */
} cogmaster_info;

typedef struct cogmaster_frame {
    uint32_t size;
    uint16_t *pixels;         /* in: RGB444 0000BBBBGGGGRRRR */
    uint32_t pitch_bytes;     /* in */
    uint32_t flags;           /* in */
    uint32_t x, y, w, h;      /* out: the rectangle copied, in field coordinates */
    uint32_t field_h;         /* out */
    uint32_t backdrop_rgb444; /* out */
} cogmaster_frame;

typedef struct cogmaster_run_result {
    uint32_t size;
    uint32_t stop; /* COGMASTER_STOP_* */
    uint32_t overshoot_ticks;
    uint32_t lagged;
    uint32_t display_enabled;
    uint32_t glasses; /* COGMASTER_GLASSES_*, 0 for no eye */
} cogmaster_run_result;

#define COGMASTER_DEVICE_PAD 0u
#define COGMASTER_DEVICE_NONE 1u
#define COGMASTER_DEVICE_PADDLE 2u
#define COGMASTER_DEVICE_SPORTS_PAD 3u
#define COGMASTER_DEVICE_LIGHT_PHASER 4u
#define COGMASTER_GLASSES_NONE 0u
#define COGMASTER_GLASSES_RIGHT 1u
#define COGMASTER_GLASSES_LEFT 2u
typedef struct cogmaster_input {
    uint32_t size;
    uint32_t p1, p2;
    uint32_t pause, reset, start;
    uint32_t port1, port2;
    int32_t x1, y1, x2, y2; /* axis deltas per port; a phaser port: absolute aim, 0 0 none */
    /* The keyboard matrix, 7 rows of 12 columns: bit (row*12 + col) set is the
       key pressed. Rows 0-6 are the SK-1100 matrix and row 7 is the controller
       pad; bits 84-95 are reserved and a set one is refused. */
    uint32_t keys[3];
} cogmaster_input;

typedef struct cogmaster_fault {
    uint32_t size;
    uint32_t present; /* 1 when a fault was recorded since load or reset */
    uint64_t frame;
    uint32_t line, dot;
    uint16_t pc, addr;
    uint8_t opcode, width;
    uint8_t device, kind; /* COGMASTER_FAULT_DEVICE_*, COGMASTER_FAULT_KIND_* */
} cogmaster_fault;

enum {
    COGMASTER_PERSISTENCE_UNKNOWN = 0,
    COGMASTER_PERSISTENCE_NONE = 1,
    COGMASTER_PERSISTENCE_BATTERY = 2
};
enum {
    COGMASTER_GEOMETRY_NONE = 0,
    COGMASTER_GEOMETRY_SUPPORTED = 1,
    COGMASTER_GEOMETRY_UNSUPPORTED = 2
};
typedef struct cogmaster_cart_info {
    uint32_t size;
    uint32_t image_size;
    uint32_t body_offset; /* 0, or 512 after a copier header */
    uint32_t header_at;   /* 0 (none), 0x1FF0, 0x3FF0 or 0x7FF0 */
    uint32_t checksum, checksum_ok;
    uint32_t product_code, version, region_code, rom_size_code;
    uint32_t machine_guess; /* COGMASTER_MACHINE_*, 0 when unknown */
    uint32_t region_guess;  /* COGMASTER_REGION_*, 0 when unknown */
    uint32_t board;         /* COGMASTER_BOARD_*, 0 when none is supported */
    uint32_t identified, public_identity;
    uint32_t persistence, persistent_size, persistence_geometry;
    uint32_t video_mode;
    char sha1[41], title[256];
    uint32_t board_source;    /* COGMASTER_BOARD_SOURCE_*, 0 when no board was guessed */
    uint32_t board_candidate; /* board the scan pointed at, 0 for none */
    uint32_t scan_sega, scan_candidate, scan_runner_up; /* store-site counts */
    uint32_t unsupported_id;               /* slot id of an unsupported-by-design row, 0 for none */
    char unsupported_reason[128];          /* "<slot>: <reason>", empty for none */
    uint32_t default_port1, default_port2; /* COGMASTER_DEVICE_*, 0 is a pad */
} cogmaster_cart_info;

/* A cheat: a Game Genie read substitution gated on an optional compare byte, or
   a Pro Action Replay or X-Terminator work-RAM write. COGMASTER_CHEAT_ANY means
   no compare byte. The smallest accepted struct is 12 bytes (size, address,
   compare, data); kind is read only when the declared size reaches its field,
   so any tag below 16 decodes as a Game Genie code and a 16-byte or larger tag
   carries kind. */
#define COGMASTER_CHEAT_ANY 0x100u
#define COGMASTER_CHEAT_KIND_GAME_GENIE 0u
#define COGMASTER_CHEAT_KIND_PRO_ACTION_REPLAY 1u
#define COGMASTER_CHEAT_KIND_X_TERMINATOR 2u
typedef struct cogmaster_cheat {
    uint32_t size;
    uint16_t address;
    uint16_t compare; /* COGMASTER_CHEAT_ANY means no compare byte */
    uint8_t data;
    uint32_t kind; /* COGMASTER_CHEAT_KIND_* */
} cogmaster_cheat;

cogmaster_status cogmaster_get_versions(cogmaster_versions *out);
cogmaster_status cogmaster_set_input(cogmaster *m, const cogmaster_input *in);
cogmaster_status cogmaster_create(const cogmaster_config *cfg, cogmaster **out);
void cogmaster_destroy(cogmaster *m); /* NULL-safe */
cogmaster_status cogmaster_load(cogmaster *m, const cogmaster_media *media);
cogmaster_status cogmaster_run_frame(cogmaster *m, cogmaster_run_result *out); /* out may be NULL */
cogmaster_status cogmaster_get_frame(const cogmaster *m, cogmaster_frame *io);
cogmaster_status cogmaster_get_audio(cogmaster *m, cogmaster_audio *io);
cogmaster_status cogmaster_get_audio_trace(cogmaster *m, cogmaster_audio_trace *io);
cogmaster_status cogmaster_get_info(const cogmaster *m, cogmaster_info *out);
cogmaster_status cogmaster_reset(cogmaster *m, uint32_t kind); /* COGMASTER_RESET_* */
cogmaster_status cogmaster_get_fault(const cogmaster *m, cogmaster_fault *out);
cogmaster_status cogmaster_probe(const void *image, size_t n, cogmaster_cart_info *out);
cogmaster_status cogmaster_get_battery(const cogmaster *m, cogmaster_battery *out);
cogmaster_status cogmaster_import_battery(cogmaster *m, const void *data, size_t length);
/* The state's size in bytes: 0 from create until a successful load, then
   constant until destroy. */
size_t cogmaster_state_size(const cogmaster *m);
/* Writes exactly the state size into buf, leaves capacity - size tail bytes
   untouched and allocates nothing. */
cogmaster_status cogmaster_state_save(const cogmaster *m, void *buf, size_t capacity);
/* Restores a state of exactly size bytes; a refused state changes nothing. */
cogmaster_status cogmaster_state_load(cogmaster *m, const void *buf, size_t size);
/* The same, also taking this state format's behaviour revisions from
   COGMASTER_STATE_OLDEST_BEHAVIOUR to the current one. */
cogmaster_status cogmaster_state_load_older(cogmaster *m, const void *buf, size_t size);
/* What cogmaster_state_load_older would return, without loading. A behaviour that is not NULL
   receives the state's revision, or 0 where buf holds no state header. */
cogmaster_status cogmaster_state_check(cogmaster *m, const void *buf, size_t size,
                                       uint32_t *behaviour);
/* The writable RAM the CPU sees at $C000-$FFFF: 8 KiB on the Master System and
   Game Gear, 1 KiB on the SG-1000 and 2 KiB on the SC-3000, or the 8 KiB
   cartridge RAM on an SG-1000 Dahjee B board, which replaces that window and
   mirrors through it. A Megacart returns its 32 KiB of cartridge RAM, the whole
   $8000-$FFFF window, which shadows the SC-3000's 2 KiB. ERR_NO_CONTENT with
   *data NULL and *length 0 before a load; the pointer is stable across a state
   load and both resets, not across a new load: a load frees and reallocates the
   cartridge buffer, so call this again after every load. */
cogmaster_status cogmaster_get_system_ram(const cogmaster *m, uint8_t **data, size_t *length);
uint32_t cogmaster_peek(const cogmaster *m, uint32_t space, uint32_t addr); /* above 255: none */
/* Appends one code to the instance's fixed 64-entry table. Refused with
   ERR_CHEAT_FULL when the table is full, and with ERR_CHEAT_RANGE when the
   address can never be patched: for a Game Genie code, at or above $C000, at
   or above the image size on a board that cannot bank, or an SG RAM-window
   image; a Pro Action Replay or X-Terminator code is admitted only inside
   $C000-$DFFF; an SG-1000 family profile is refused for every kind. A work-RAM kind
   refuses a compare. A refused add changes nothing. A successful
   cogmaster_load clears the table; a refused load and both reset kinds
   preserve it. */
cogmaster_status cogmaster_cheat_add(cogmaster *m, const cogmaster_cheat *c);
/* Empties the table; NULL is ERR_ARGUMENT and an empty table is OK. */
cogmaster_status cogmaster_cheat_clear(cogmaster *m);

#ifdef __cplusplus
}
#endif

#endif /* COGMASTER_H */
