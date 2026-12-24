#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"
#include "cartdb.h"
#include "internal.h"

static uint8_t image[32768];
static void *allocate(void *u, size_t n)
{
    (void)u;
    return malloc(n);
}
static void release(void *u, void *p, size_t n)
{
    (void)u;
    (void)n;
    free(p);
}
static const struct cogmaster__cart_fact *find_hex(const char *hex)
{
    uint8_t digest[20];
    for (size_t i = 0; i < 20u; i++) {
        unsigned int v = 0;
        for (size_t j = 0; j < 2u; j++) {
            char c = hex[2u * i + j];
            v = v * 16u + (unsigned int)(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        digest[i] = (uint8_t)v;
    }
    return cogmaster__cartdb_find(digest);
}
/* Whether a row's size fits its board's geometry, so a row on the wrong board
   fails here and not as a bad bank at run time. Korean and 4 PAK page 16 KiB;
   Zemina pages 8 KiB and has more than 64 KiB to page; Nemesis is 128 KiB;
   Hi-Com pages 32 KiB; Korean no-bank is 8 KiB banks up to 48 KiB; no mapper
   is at most 48 KiB. The Sega and Codemasters boards need no 8 KiB multiple:
   17 Game Gear rows on the Sega board measure 514313 to 524282 bytes on the
   pinned data. The Megacart is exactly 4 MiB on its own board and the two
   Multicart rows are exactly 2 MiB in slot 23; every other row, including the
   Korean-family arms below, is at most 1 MiB, and each arm that has no other
   upper bound states that cap. */
static int row_fits(const struct cogmaster__cart_fact *row)
{
    uint32_t n = row->bytes;
    if (row->board == COGMASTER_BOARD_MEGACART)
        return n == 4194304u;
    if (row->board == COGMASTER_BOARD_MULTICART)
        return n == 2097152u;
    switch (row->board) {
    case COGMASTER_BOARD_ROM_ONLY:
        return n <= 49152u;
    case COGMASTER_BOARD_KOREAN:
    case COGMASTER_BOARD_4PAK:
    case COGMASTER_BOARD_SEOJIN:
        return n % 16384u == 0u && n <= 1048576u;
    case COGMASTER_BOARD_KOREAN_NB:
        return n % 8192u == 0u && n <= 49152u;
    case COGMASTER_BOARD_HICOM:
        return n % 32768u == 0u;
    case COGMASTER_BOARD_ZEMINA:
        return n % 8192u == 0u && n > 65536u;
    case COGMASTER_BOARD_NEMESIS:
        return n == 131072u;
    case COGMASTER_BOARD_JANGGUN:
        return n % 8192u == 0u && n <= 1048576u;
    case COGMASTER_BOARD_KOREAN_188:
        return n % 8192u == 0u && n <= 1048576u;
    default:
        return n <= 1048576u;
    }
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        static uint8_t fixture[65536 + 512];
        FILE *file = fopen(argv[1], "rb");
        CHECK(file != NULL);
        if (file == NULL)
            CHECK_DONE();
        size_t n = fread(fixture, 1, sizeof fixture, file);
        fclose(file);
        cogmaster_cart_info p = {0};
        p.size = sizeof p;
        CHECK_EQ_U64(cogmaster_probe(fixture, n, &p), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(p.identified, 1u);
        CHECK_EQ_U64(p.public_identity, 0u);
        CHECK_EQ_U64(p.title[0], 0u);
        CHECK_EQ_U64(p.board_source, COGMASTER_BOARD_SOURCE_DB);
        CHECK_EQ_U64(p.persistence, COGMASTER_PERSISTENCE_BATTERY);
        CHECK_EQ_U64(p.persistent_size, 32768u);
        CHECK_EQ_U64(p.persistence_geometry, COGMASTER_GEOMETRY_SUPPORTED);
        cogmaster_config cfg = {0};
        cfg.size = sizeof cfg;
        cfg.allocator.alloc = allocate;
        cfg.allocator.free = release;
        cogmaster *m = NULL;
        CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
        cogmaster_media media = {0};
        media.size = sizeof media;
        media.image = fixture;
        media.image_size = n;
        CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
        cogmaster_run_result result = {0};
        result.size = sizeof result;
        for (unsigned int frame = 0; frame < 8u; frame++)
            CHECK_EQ_U64(cogmaster_run_frame(m, &result), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xc105), 0u);
        CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xc112), 0u);
        CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xc113), 1u);
        CHECK_EQ_U64(cogmaster_peek(m, COGMASTER_SPACE_BUS, 0x8000), 0xa5u);
        cogmaster_destroy(m);
        fixture[32] ^= 1u;
        CHECK_EQ_U64(cogmaster_probe(fixture, n, &p), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(p.identified, 0u);
        CHECK_EQ_U64(p.persistence, COGMASTER_PERSISTENCE_UNKNOWN);
        fixture[32] ^= 1u;
        memmove(fixture + 512, fixture, n);
        memset(fixture, 0, 512);
        CHECK_EQ_U64(cogmaster_probe(fixture, n + 512u, &p), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(p.identified, 1u);
        CHECK_EQ_U64(p.body_offset, 512u);
        CHECK_DONE();
    }
    const struct cogmaster__cart_fact *f = find_hex("0dad260b5357b2f61d1452bb73d8321ca53d7262");
    CHECK(f != NULL);
    if (f) {
        CHECK_EQ_U64(f->persistence, COGMASTER_PERSISTENCE_BATTERY);
        CHECK_EQ_U64(f->ram_bytes, 24576u);
        CHECK_EQ_U64(f->geometry, COGMASTER_GEOMETRY_UNSUPPORTED);
    }
    /* The owned EEPROM fixture, by the hash of the built image. */
    f = find_hex("0170c40f75d8ed3f3bbc9547fa2d9e89192fc3f0");
    CHECK(f != NULL);
    if (f) {
        CHECK_EQ_U64(f->board, COGMASTER_BOARD_SEGA_EEPROM);
        CHECK_EQ_U64(f->persistence, COGMASTER_PERSISTENCE_BATTERY);
        CHECK_EQ_U64(f->ram_bytes, 128u);
        CHECK_EQ_U64(f->geometry, COGMASTER_GEOMETRY_SUPPORTED);
        CHECK_EQ_U64(f->machine, COGMASTER_MACHINE_GG);
    }
    CHECK(find_hex("0000000000000000000000000000000000000000") == NULL);
    f = find_hex("c3305d745792a931ea92da6e6457c43d7cc45cf2");
    CHECK(f != NULL);
    if (f) {
        CHECK_EQ_U64(f->machine, COGMASTER_MACHINE_GG);
        CHECK_EQ_U64(f->video, COGMASTER_VIDEO_SMS);
        CHECK_EQ_U64(f->persistence, COGMASTER_PERSISTENCE_NONE);
        CHECK_EQ_U64(f->flags & 1u, 1u);
    }
    /* The library hash path: a machine-0/slot-0 row is an SG-1000 ROM-only cartridge, while a
       fact on a board-specific SG slot that stays unsupported still refuses with its own reason. */
    {
        struct cogmaster__cart_fact fact = {0};
        fact.machine = 0u;
        fact.slot = 0u;
        fact.board = 0u;
        cogmaster_cart_info sg_info = {0};
        sg_info.size = sizeof sg_info;
        CHECK_EQ_U64(cogmaster__cart_fact_to_info(&fact, &sg_info), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(sg_info.machine_guess, COGMASTER_MACHINE_SG1000);
        CHECK_EQ_U64(sg_info.board, COGMASTER_BOARD_ROM_ONLY);
        CHECK_EQ_U64(sg_info.board_source, COGMASTER_BOARD_SOURCE_DB);
        CHECK_EQ_U64(sg_info.video_mode, COGMASTER_VIDEO_SMS);
        const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot_named("mgear");
        CHECK(slot != NULL && slot->board == 0u);
        fact.slot = slot != NULL ? slot->id : 1u;
        cogmaster_cart_info refused = {0};
        refused.size = sizeof refused;
        CHECK_EQ_U64(cogmaster__cart_fact_to_info(&fact, &refused),
                     COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
        CHECK_EQ_U64(refused.board, 0u);
        CHECK_EQ_U64(refused.unsupported_id, fact.slot);
        /* A machine-0 fact on a sourced SG-1000 board slot (board ROM_ONLY) is also machine sg. */
        fact.slot = 6u;
        fact.board = COGMASTER_BOARD_ROM_ONLY;
        cogmaster_cart_info window = {0};
        window.size = sizeof window;
        CHECK_EQ_U64(cogmaster__cart_fact_to_info(&fact, &window), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(window.machine_guess, COGMASTER_MACHINE_SG1000);
        CHECK_EQ_U64(window.board, COGMASTER_BOARD_ROM_ONLY);
        CHECK_EQ_U64(window.board_source, COGMASTER_BOARD_SOURCE_DB);
    }
    /* The machine-5 hash path: the 4 MiB row is the Megacart on the SC-3000. Its board is the one
       this phase changes, so the twin pins the machine, the video mode, the source, the 32 KiB
       save and the no-geometry verdict and leaves the board to the catalogue assertions below.
       The two 2 MiB rows are the MkII Multicart, board 15 with the same SC-3000 pair. */
    {
        const struct cogmaster__cart_fact *row =
            find_hex("17c226646d937845caa1af0dac356f0ee1fa9677");
        CHECK(row != NULL);
        if (row != NULL) {
            cogmaster_cart_info megacart_info = {0};
            megacart_info.size = sizeof megacart_info;
            CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &megacart_info), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(megacart_info.machine_guess, COGMASTER_MACHINE_SC3000);
            CHECK_EQ_U64(megacart_info.video_mode, COGMASTER_VIDEO_SMS);
            CHECK_EQ_U64(megacart_info.board_source, COGMASTER_BOARD_SOURCE_DB);
            CHECK_EQ_U64(megacart_info.persistent_size, 32768u);
            CHECK_EQ_U64(megacart_info.persistence, COGMASTER_PERSISTENCE_NONE);
            CHECK_EQ_U64(megacart_info.persistence_geometry, COGMASTER_GEOMETRY_NONE);
        }
        static const char *const multicart[2] = {"4a75f6c24978a01cea70c068a3b0b3f8d60fe590",
                                                 "faff64ade6ef21e6673793d2d7b9603447bd5a01"};
        for (size_t k = 0; k < 2u; k++) {
            row = find_hex(multicart[k]);
            CHECK(row != NULL);
            if (row == NULL)
                continue;
            cogmaster_cart_info multicart_info = {0};
            multicart_info.size = sizeof multicart_info;
            CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &multicart_info), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(multicart_info.board, COGMASTER_BOARD_MULTICART);
            CHECK_EQ_U64(multicart_info.machine_guess, COGMASTER_MACHINE_SC3000);
            CHECK_EQ_U64(multicart_info.video_mode, COGMASTER_VIDEO_SMS);
            CHECK_EQ_U64(multicart_info.persistent_size, 32768u);
            CHECK_EQ_U64(multicart_info.persistence, COGMASTER_PERSISTENCE_NONE);
        }
    }
    /* The SC-3000 list's three 2 KiB window rows keep the Othello window even though the converter
       leaves their slot feature out of the slot table; every other SC-3000 row maps none. The
       SG-1000 othello row still maps the window by its slot, and another machine or board none. */
    {
        uint32_t othello_rows = 0u;
        for (size_t i = 0;; i++) {
            const struct cogmaster__cart_fact *row = cogmaster__cartdb_row(i);
            if (row == NULL)
                break;
            if (row->machine != COGMASTER_MACHINE_SC3000)
                continue;
            uint32_t kind = cogmaster__sg_window_row(row);
            if (row->ram_bytes == 2048u) {
                CHECK_EQ_U64(kind, COGMASTER__SG_WINDOW_OTHELLO);
                othello_rows++;
            } else {
                CHECK_EQ_U64(kind, COGMASTER__SG_WINDOW_NONE);
            }
        }
        CHECK_EQ_U64(othello_rows, 3u);
        struct cogmaster__cart_fact row = {0};
        row.board = COGMASTER_BOARD_ROM_ONLY;
        row.slot = 10u;
        CHECK_EQ_U64(cogmaster__sg_window_row(&row), COGMASTER__SG_WINDOW_OTHELLO);
        row.machine = COGMASTER_MACHINE_SMS2;
        CHECK_EQ_U64(cogmaster__sg_window_row(&row), COGMASTER__SG_WINDOW_NONE);
        row.machine = COGMASTER_MACHINE_SC3000;
        row.board = COGMASTER_BOARD_SEGA;
        row.ram_bytes = 2048u;
        CHECK_EQ_U64(cogmaster__sg_window_row(&row), COGMASTER__SG_WINDOW_NONE);
    }
    /* Fault prevented: a Sega Master System or Game Gear row of board 0 that the loader would run,
       so a boot result would be recorded for a cartridge the core refuses. Every public row of
       board 0 refuses, names its own slot and reason, and the one row whose controller code is the
       Graphic Board sits in the graphic slot. */
    {
        const struct cogmaster__cart_slot *graphic = cogmaster__cartdb_slot_named("graphic");
        uint32_t refused = 0u, graphic_rows = 0u;
        CHECK(graphic != NULL);
        for (size_t i = 0;; i++) {
            const struct cogmaster__cart_fact *row = cogmaster__cartdb_row(i);
            if (row == NULL)
                break;
            if (graphic != NULL && (row->ctrl1 == 4u || row->ctrl2 == 4u)) {
                graphic_rows++;
                CHECK_EQ_U64(row->slot, graphic->id);
                CHECK_EQ_U64(row->board, 0u);
            }
            if (!(row->flags & 1u) || row->machine == 0u || row->board != 0u)
                continue;
            const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot(row->slot);
            CHECK(slot != NULL);
            if (slot == NULL)
                continue;
            cogmaster_cart_info refusal = {0};
            refusal.size = sizeof refusal;
            CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &refusal),
                         COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD);
            CHECK_EQ_U64(refusal.board, 0u);
            CHECK_EQ_U64(refusal.unsupported_id, slot->id);
            CHECK(strncmp(refusal.unsupported_reason, slot->name, strlen(slot->name)) == 0);
            refused++;
        }
        CHECK_EQ_U64(graphic_rows, 1u);
        /* Slot 23's two rows now carry board 15, so four public board-0 rows remain. */
        CHECK(refused >= 4u);
    }
    /* The first row of each Korean-family slot probes OK on its board, from the table. */
    static const char *const korean_slot[9] = {"korean",  "korean_nb", "hicom",
                                               "zemina",  "nemesis",   "4pak",
                                               "janggun", "seojin",    "korean_188in1"};
    static const uint8_t korean_board[9] = {
        COGMASTER_BOARD_KOREAN,  COGMASTER_BOARD_KOREAN_NB, COGMASTER_BOARD_HICOM,
        COGMASTER_BOARD_ZEMINA,  COGMASTER_BOARD_NEMESIS,   COGMASTER_BOARD_4PAK,
        COGMASTER_BOARD_JANGGUN, COGMASTER_BOARD_SEOJIN,    COGMASTER_BOARD_KOREAN_188};
    for (size_t k = 0; k < 9u; k++) {
        const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot_named(korean_slot[k]);
        CHECK(slot != NULL);
        const struct cogmaster__cart_fact *row = NULL;
        for (size_t i = 0; slot != NULL && (row = cogmaster__cartdb_row(i)) != NULL; i++)
            if (row->slot == slot->id)
                break;
        CHECK(row != NULL);
        if (slot == NULL || row == NULL)
            continue;
        cogmaster_cart_info korean_info = {0};
        korean_info.size = sizeof korean_info;
        CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &korean_info), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(korean_info.board, korean_board[k]);
        CHECK_EQ_U64(korean_info.board_source, COGMASTER_BOARD_SOURCE_DB);
    }
    /* The first row of the eeprom slot probes as the EEPROM board with its 128-byte save. */
    {
        const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot_named("eeprom");
        const struct cogmaster__cart_fact *row = NULL;
        CHECK(slot != NULL);
        for (size_t i = 0; slot != NULL && (row = cogmaster__cartdb_row(i)) != NULL; i++)
            if (row->slot == slot->id)
                break;
        CHECK(row != NULL);
        if (row != NULL) {
            cogmaster_cart_info eeprom_info = {0};
            eeprom_info.size = sizeof eeprom_info;
            CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &eeprom_info), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(eeprom_info.board, COGMASTER_BOARD_SEGA_EEPROM);
            CHECK_EQ_U64(eeprom_info.persistence, COGMASTER_PERSISTENCE_BATTERY);
            CHECK_EQ_U64(eeprom_info.persistent_size, 128u);
            CHECK_EQ_U64(eeprom_info.persistence_geometry, COGMASTER_GEOMETRY_SUPPORTED);
        }
    }
    /* The four sourced SG-1000 window boards sit on the ROM-only board: their rows probe as machine
       sg with board_source DB. The Card Catcher, BASIC Level 3 and the Terebi Oekaki each name
       their own board, so no SG board slot stays unsupported.
     */
    {
        static const char *const sg_supported[4] = {"castle", "othello", "dahjee_typea",
                                                    "dahjee_typeb"};
        for (size_t k = 0; k < 4u; k++) {
            const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot_named(sg_supported[k]);
            CHECK(slot != NULL);
            const struct cogmaster__cart_fact *row = NULL;
            for (size_t i = 0; slot != NULL && (row = cogmaster__cartdb_row(i)) != NULL; i++)
                if (row->slot == slot->id)
                    break;
            CHECK(row != NULL);
            if (slot == NULL || row == NULL)
                continue;
            cogmaster_cart_info sg_board_info = {0};
            sg_board_info.size = sizeof sg_board_info;
            CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &sg_board_info), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(sg_board_info.machine_guess, COGMASTER_MACHINE_SG1000);
            CHECK_EQ_U64(sg_board_info.board, COGMASTER_BOARD_ROM_ONLY);
            CHECK_EQ_U64(sg_board_info.board_source, COGMASTER_BOARD_SOURCE_DB);
            CHECK_EQ_U64(sg_board_info.video_mode, COGMASTER_VIDEO_SMS);
        }
        /* Slot 5 is the Card Catcher: board 16 with an empty reason. Its only row is the owned
           fixture's fact, so a machine-0 fact on board 16 reports SG-1000 and keeps the board. */
        {
            const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot_named("cardcatcher");
            CHECK(slot != NULL);
            if (slot != NULL) {
                CHECK_EQ_U64(slot->board, COGMASTER_BOARD_CARDCATCHER);
                CHECK(slot->reason[0] == 0);
            }
            struct cogmaster__cart_fact fact = {0};
            fact.machine = 0u;
            fact.slot = 5u;
            fact.board = COGMASTER_BOARD_CARDCATCHER;
            cogmaster_cart_info card_info = {0};
            card_info.size = sizeof card_info;
            CHECK_EQ_U64(cogmaster__cart_fact_to_info(&fact, &card_info), COGMASTER_STATUS_OK);
            CHECK_EQ_U64(card_info.machine_guess, COGMASTER_MACHINE_SG1000);
            CHECK_EQ_U64(card_info.board, COGMASTER_BOARD_CARDCATCHER);
            CHECK_EQ_U64(card_info.board_source, COGMASTER_BOARD_SOURCE_DB);
            CHECK_EQ_U64(card_info.video_mode, COGMASTER_VIDEO_SMS);
        }
        /* Slot 9 is BASIC Level 3: board 17 with an empty reason, so its two SG rows probe OK on
           the board and report machine sg. */
        {
            const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot_named("level3");
            CHECK(slot != NULL);
            if (slot != NULL) {
                CHECK_EQ_U64(slot->board, COGMASTER_BOARD_BASIC_L3);
                CHECK(slot->reason[0] == 0);
                uint32_t rows = 0u;
                for (size_t i = 0;; i++) {
                    const struct cogmaster__cart_fact *row = cogmaster__cartdb_row(i);
                    if (row == NULL)
                        break;
                    if (row->slot != slot->id || !(row->flags & 1u) || row->machine != 0u)
                        continue;
                    CHECK_EQ_U64(row->board, COGMASTER_BOARD_BASIC_L3);
                    cogmaster_cart_info info = {0};
                    info.size = sizeof info;
                    CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &info), COGMASTER_STATUS_OK);
                    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SG1000);
                    CHECK_EQ_U64(info.board, COGMASTER_BOARD_BASIC_L3);
                    rows++;
                }
                CHECK_EQ_U64(rows, 2u);
            }
        }
        /* Slot 11 is the Terebi Oekaki: board 19 with an empty reason, so its SG row probes OK on
           the board and reports machine sg. The tablet is an SG-1000 board; the Light Phaser it
           drives is refused on the SC-3000 profile, which is documented rather than worked around.
         */
        {
            const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot_named("terebi");
            CHECK(slot != NULL);
            if (slot != NULL) {
                CHECK_EQ_U64(slot->board, COGMASTER_BOARD_TEREBI);
                CHECK(slot->reason[0] == 0);
                uint32_t rows = 0u;
                for (size_t i = 0;; i++) {
                    const struct cogmaster__cart_fact *row = cogmaster__cartdb_row(i);
                    if (row == NULL)
                        break;
                    if (row->slot != slot->id || !(row->flags & 1u))
                        continue;
                    CHECK_EQ_U64(row->board, COGMASTER_BOARD_TEREBI);
                    cogmaster_cart_info info = {0};
                    info.size = sizeof info;
                    CHECK_EQ_U64(cogmaster__cart_fact_to_info(row, &info), COGMASTER_STATUS_OK);
                    CHECK_EQ_U64(info.machine_guess, COGMASTER_MACHINE_SG1000);
                    CHECK_EQ_U64(info.board, COGMASTER_BOARD_TEREBI);
                    CHECK_EQ_U64(info.video_mode, COGMASTER_VIDEO_SMS);
                    rows++;
                }
                CHECK_EQ_U64(rows, 1u);
            }
        }
    }
    /* The SC-3000 rows that ran on the ROM-only fallback now name their boards: the three level3
       rows carry board 17 and slot 9, and the two music_editor rows carry board 18 and slot 24 with
       the modelled board's 8192-byte window, not MAME's 10240-byte declaration. */
    {
        uint32_t level3_rows = 0u, music_rows = 0u;
        for (size_t i = 0;; i++) {
            const struct cogmaster__cart_fact *row = cogmaster__cartdb_row(i);
            if (row == NULL)
                break;
            if (row->machine != COGMASTER_MACHINE_SC3000 || !(row->flags & 1u))
                continue;
            if (row->board == COGMASTER_BOARD_BASIC_L3) {
                CHECK_EQ_U64(row->slot, 9u);
                level3_rows++;
            } else if (row->board == COGMASTER_BOARD_MUSIC_EDITOR) {
                CHECK_EQ_U64(row->slot, 24u);
                CHECK_EQ_U64(row->ram_bytes, 8192u);
                music_rows++;
            }
        }
        CHECK_EQ_U64(level3_rows, 3u);
        CHECK_EQ_U64(music_rows, 2u);
    }
    /* A slot is a board or a reason, never both. */
    for (uint32_t id = 1; id <= 24u; id++) {
        const struct cogmaster__cart_slot *slot = cogmaster__cartdb_slot(id);
        CHECK(slot != NULL);
        if (slot != NULL)
            CHECK_EQ_U64(slot->board == 0u, slot->reason[0] != 0);
    }
    CHECK(cogmaster__cartdb_slot(0) == NULL);
    /* Slot 22 is the SC-3000 Megacart: a board of its own, so a 4 MiB image is identified as the
       board the mapper models rather than running flat as a ROM-only image. */
    {
        const struct cogmaster__cart_slot *megacart = cogmaster__cartdb_slot(22u);
        CHECK(megacart != NULL);
        if (megacart != NULL) {
            CHECK_EQ_U64(megacart->board, 11u);
            CHECK(strcmp(megacart->name, "megacart") == 0);
        }
    }
    /* Slot 23 is the MkII Multicart: board 15 with an empty reason, so its rows run. */
    {
        const struct cogmaster__cart_slot *multicart = cogmaster__cartdb_slot(23u);
        CHECK(multicart != NULL);
        if (multicart != NULL) {
            CHECK_EQ_U64(multicart->board, 15u);
            CHECK(multicart->reason[0] == 0);
        }
    }
    /* Slot 24 is the Music Editor: board 18 with an empty reason, so its SC rows run. */
    {
        const struct cogmaster__cart_slot *music = cogmaster__cartdb_slot(24u);
        CHECK(music != NULL);
        if (music != NULL) {
            CHECK_EQ_U64(music->board, COGMASTER_BOARD_MUSIC_EDITOR);
            CHECK(strcmp(music->name, "music_editor") == 0);
            CHECK(music->reason[0] == 0);
        }
    }
    CHECK(cogmaster__cartdb_slot(25u) == NULL);
    CHECK(cogmaster__cartdb_slot_named("zz_new") == NULL);
    /* Every supported board owns at least one row, so a slot-to-board slip fails here. */
    static const uint8_t supported[19] = {
        COGMASTER_BOARD_ROM_ONLY,    COGMASTER_BOARD_SEGA,       COGMASTER_BOARD_CODEMASTERS,
        COGMASTER_BOARD_KOREAN,      COGMASTER_BOARD_KOREAN_NB,  COGMASTER_BOARD_HICOM,
        COGMASTER_BOARD_ZEMINA,      COGMASTER_BOARD_NEMESIS,    COGMASTER_BOARD_4PAK,
        COGMASTER_BOARD_SEGA_EEPROM, COGMASTER_BOARD_MEGACART,   COGMASTER_BOARD_JANGGUN,
        COGMASTER_BOARD_SEOJIN,      COGMASTER_BOARD_KOREAN_188, COGMASTER_BOARD_MULTICART,
        COGMASTER_BOARD_CARDCATCHER, COGMASTER_BOARD_BASIC_L3,   COGMASTER_BOARD_MUSIC_EDITOR,
        COGMASTER_BOARD_TEREBI};
    uint32_t per_board[sizeof supported / sizeof supported[0]] = {0};
    uint32_t per_persistence[4] = {0, 0, 0, 0};
    uint32_t per_ctrl1[5] = {0}, per_ctrl2[5] = {0};
    for (size_t i = 0;; i++) {
        const struct cogmaster__cart_fact *row = cogmaster__cartdb_row(i);
        if (row == NULL)
            break;
        for (size_t b = 0; b < sizeof supported / sizeof supported[0]; b++)
            per_board[b] += row->board == supported[b];
        if (!row_fits(row)) {
            fprintf(stderr, "row %lu: slot %u board %u size %lu does not fit\n", (unsigned long)i,
                    (unsigned)row->slot, (unsigned)row->board, (unsigned long)row->bytes);
            check_failures++;
        }
        CHECK(row->persistence < 4u && row->ctrl1 < 5u && row->ctrl2 < 5u);
        if (row->persistence < 4u && row->ctrl1 < 5u && row->ctrl2 < 5u) {
            per_persistence[row->persistence]++;
            per_ctrl1[row->ctrl1]++;
            per_ctrl2[row->ctrl2]++;
        }
    }
    for (size_t b = 0; b < sizeof supported / sizeof supported[0]; b++)
        CHECK(per_board[b] > 0u);
    /* Fault prevented: the machine-5 size exemption outliving the board rules. Every real
       SC-3000 row fits under both the old exemption and the new arms, so a 4 MiB row on the
       ROM-only board stands in: the exemption accepts it, while the ROM-only arm refuses it at
       49,152 bytes. A 2 MiB row fits only on the Multicart board. */
    {
        struct cogmaster__cart_fact row = {0};
        row.machine = COGMASTER_MACHINE_SC3000;
        row.board = COGMASTER_BOARD_ROM_ONLY;
        row.bytes = 4194304u;
        CHECK_EQ_U64(row_fits(&row), 0u);
        row.slot = 23u;
        row.bytes = 2097152u;
        CHECK_EQ_U64(row_fits(&row), 0u);
        row.board = COGMASTER_BOARD_MULTICART;
        CHECK_EQ_U64(row_fits(&row), 1u);
        row.bytes = 2097153u;
        CHECK_EQ_U64(row_fits(&row), 0u);
    }
    /* Row counts from the pinned lists: EEPROM, battery, and the controller defaults. */
    CHECK_EQ_U64(per_persistence[2], 71u);
    CHECK_EQ_U64(per_persistence[3], 0u);
    CHECK_EQ_U64(per_ctrl1[0], 1672u);
    CHECK_EQ_U64(per_ctrl1[1], 13u);
    CHECK_EQ_U64(per_ctrl1[2], 5u);
    CHECK_EQ_U64(per_ctrl1[3], 4u);
    CHECK_EQ_U64(per_ctrl1[4], 1u);
    CHECK_EQ_U64(per_ctrl2[0], 1689u);
    CHECK_EQ_U64(per_ctrl2[1], 1u);
    CHECK_EQ_U64(per_ctrl2[2], 1u);
    CHECK_EQ_U64(per_ctrl2[3], 4u);
    static const uint8_t magic[8] = {0x54, 0x4d, 0x52, 0x20, 0x53, 0x45, 0x47, 0x41};
    memcpy(image + 0x7ff0, magic, 8);
    image[0x7fff] = 0x6c;
    cogmaster_cart_info probe = {0};
    probe.size = sizeof probe;
    CHECK_EQ_U64(cogmaster_probe(image, sizeof image, &probe), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(probe.persistence, COGMASTER_PERSISTENCE_UNKNOWN);
    probe.size = 52u;
    probe.identified = 0xabcdefu;
    CHECK_EQ_U64(cogmaster_probe(image, sizeof image, &probe), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(probe.identified, 0xabcdefu);
    cogmaster_config cfg = {0};
    cfg.size = sizeof cfg;
    cfg.allocator.alloc = allocate;
    cfg.allocator.free = release;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    cogmaster_media media = {0};
    media.size = sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    cogmaster_info info = {0};
    info.size = sizeof info;
    CHECK_EQ_U64(cogmaster_get_info(m, &info), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(info.machine, COGMASTER_MACHINE_GG);
    cogmaster_destroy(m);
    CHECK_DONE();
}
