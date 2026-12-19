/* --mailbox-check: recompute a typed hardware session's CRC-16 over the 16
   records of each console block and refuse a set that differs from the
   photographed value (docs/runner.md, docs/conformance.md). Blocks are keyed
   by console and rom across the whole file, as the policy oracle groups them,
   so a repeated key is refused rather than treated as a second block. The
   record layout and the CRC are the mailbox's: record n at 4n as its id, its
   flags (bit 0 clear for ----), its value low byte first, zeros past 0F, and
   CCITT over all 240 bytes. The check runs no emulation and takes no run
   option. */
#include "mailbox_check.h"

#include <stdio.h>
#include <string.h>

#include "exit_status.h"
#include "mailbox.h"
#include "path.h"

#define LINE_MAX_BYTES 512
#define FIELDS 12
#define RECORDS 16
#define SESSION_BYTES 240u
#define NAME_MAX_BYTES 256
#define BLOCKS_MAX 64

static const char header[] =
    "console,rom,record,value,model,region,tv,vdp,cartridge,firmware,video,crc";

static const char *const inventory_names[] = {"model",     "region",   "tv",   "vdp",
                                              "cartridge", "firmware", "video"};

/* One console block: its inventory names, the 240 record bytes and which ids
   have appeared. */
typedef struct block {
    char console[NAME_MAX_BYTES];
    char rom[NAME_MAX_BYTES];
    uint8_t records[SESSION_BYTES];
    unsigned char seen[RECORDS];
    unsigned typed_crc;
    unsigned count;
} block;

static int hex_digit(char c, unsigned *out)
{
    if (c >= '0' && c <= '9') {
        *out = (unsigned)(c - '0');
        return 1;
    }
    if (c >= 'A' && c <= 'F') {
        *out = (unsigned)(c - 'A') + 10u;
        return 1;
    }
    if (c >= 'a' && c <= 'f') {
        *out = (unsigned)(c - 'a') + 10u;
        return 1;
    }
    return 0;
}

/* Exactly four hex digits as a word; 0 on any other text. */
static int hex_word(const char *text, unsigned *out)
{
    unsigned v = 0;
    if (strlen(text) != 4u) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        unsigned d;
        if (!hex_digit(text[i], &d)) {
            return 0;
        }
        v = (v << 4) | d;
    }
    *out = v;
    return 1;
}

/* A record id from 00 to 0F as its index; 0 on any other text. */
static int record_index(const char *text, unsigned *out)
{
    unsigned d;
    if (text[0] != '0' || text[1] == '\0' || text[2] != '\0' || !hex_digit(text[1], &d)) {
        return 0;
    }
    *out = d;
    return 1;
}

/* Splits a mutable line in place on commas; returns the field count, or -1
   when there are more than FIELDS. */
static int split(char *line, char *fields[FIELDS])
{
    int n = 0;
    fields[n++] = line;
    for (char *p = line; *p != '\0'; p++) {
        if (*p == ',') {
            if (n == FIELDS) {
                return -1;
            }
            *p = '\0';
            fields[n++] = p + 1;
        }
    }
    return n;
}

static int copy_name(char *dst, const char *src, const char *path, unsigned long row,
                     const char *field)
{
    size_t n = strlen(src);
    if (n == 0u || n >= NAME_MAX_BYTES) {
        fprintf(stderr, "cogmaster-run: %s: row %lu: the %s field is %s\n", path, row, field,
                n == 0u ? "empty" : "too long");
        return 0;
    }
    memcpy(dst, src, n + 1u);
    return 1;
}

/* Requires every id 00-0F once, recomputes the block's CRC and prints its
   line. Returns the status to propagate. */
static int finish_block(const char *path, block *b, unsigned *blocks, unsigned *records)
{
    for (unsigned n = 0; n < RECORDS; n++) {
        if (b->seen[n] == 0u) {
            fprintf(stderr, "cogmaster-run: %s: console %s rom %s record %02X is missing\n", path,
                    b->console, b->rom, n);
            return COGMASTER__EXIT_MISMATCH;
        }
    }
    unsigned computed = (unsigned)cogmaster__crc16_ccitt(b->records, SESSION_BYTES);
    if (computed != b->typed_crc) {
        fprintf(stderr, "cogmaster-run: %s: console %s rom %s crc %04X typed, %04X computed\n",
                path, b->console, b->rom, b->typed_crc, computed);
        return COGMASTER__EXIT_MISMATCH;
    }
    printf("console=%s rom=%s records=%u crc=ok\n", b->console, b->rom, b->count);
    (*blocks)++;
    *records += b->count;
    return COGMASTER__EXIT_OK;
}

/* The entry point in mailbox_check.h. */
int cogmaster__mailbox_check(const char *path)
{
    FILE *f = cogmaster__path_open(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "cogmaster-run: %s: cannot be read\n", path);
        return COGMASTER__EXIT_FAILURE;
    }
    char line[LINE_MAX_BYTES];
    unsigned long line_number = 0;
    int have_header = 0;
    int in_block = 0;
    unsigned blocks = 0;
    unsigned records = 0;
    int status = COGMASTER__EXIT_OK;
    block b;
    memset(&b, 0, sizeof b);
    /* The keys of the blocks already finished, so a later row with the same
       console and rom is refused instead of starting a second block. */
    char done_console[BLOCKS_MAX][NAME_MAX_BYTES];
    char done_rom[BLOCKS_MAX][NAME_MAX_BYTES];
    unsigned done = 0;

    while (status == COGMASTER__EXIT_OK && fgets(line, (int)sizeof line, f) != NULL) {
        line_number++;
        size_t len = strlen(line);
        if (len == sizeof line - 1u && line[len - 1u] != '\n' && !feof(f)) {
            fprintf(stderr, "cogmaster-run: %s: line %lu is longer than %u bytes\n", path,
                    line_number, (unsigned)(LINE_MAX_BYTES - 1));
            status = COGMASTER__EXIT_USAGE;
            break;
        }
        if (len > 0u && line[len - 1u] == '\n') {
            line[--len] = '\0';
        }
        if (len > 0u && line[len - 1u] == '\r') {
            line[--len] = '\0';
        }
        char *start = line;
        while (*start == ' ' || *start == '\t') {
            start++;
        }
        if (*start == '\0' || *start == '#') {
            continue;
        }
        if (!have_header) {
            if (strcmp(start, header) != 0) {
                fprintf(stderr, "cogmaster-run: %s: row %lu: the header is not '%s'\n", path,
                        line_number, header);
                status = COGMASTER__EXIT_USAGE;
                break;
            }
            have_header = 1;
            continue;
        }

        char *fields[FIELDS];
        int n = split(start, fields);
        if (n != FIELDS) {
            fprintf(stderr, "cogmaster-run: %s: row %lu: %d columns, expected %d\n", path,
                    line_number, n, FIELDS);
            status = COGMASTER__EXIT_USAGE;
            break;
        }
        if (fields[0][0] == '\0' || fields[1][0] == '\0') {
            fprintf(stderr, "cogmaster-run: %s: row %lu: no console or no rom\n", path,
                    line_number);
            status = COGMASTER__EXIT_USAGE;
            break;
        }
        unsigned id;
        if (!record_index(fields[2], &id)) {
            fprintf(stderr, "cogmaster-run: %s: row %lu: record '%s' is not 00-0F\n", path,
                    line_number, fields[2]);
            status = COGMASTER__EXIT_USAGE;
            break;
        }
        int valid = 0;
        unsigned word = 0;
        if (strcmp(fields[3], "----") != 0) {
            if (!hex_word(fields[3], &word)) {
                fprintf(stderr,
                        "cogmaster-run: %s: row %lu: record %s value '%s' is not four hex digits "
                        "or ----\n",
                        path, line_number, fields[2], fields[3]);
                status = COGMASTER__EXIT_USAGE;
                break;
            }
            valid = 1;
        }
        int empty = 0;
        for (int k = 0; k < 7; k++) {
            if (fields[4 + k][0] == '\0') {
                fprintf(stderr, "cogmaster-run: %s: row %lu: the %s field is empty\n", path,
                        line_number, inventory_names[k]);
                empty = 1;
                break;
            }
        }
        if (empty) {
            status = COGMASTER__EXIT_USAGE;
            break;
        }
        unsigned typed_crc;
        if (!hex_word(fields[11], &typed_crc)) {
            fprintf(stderr,
                    "cogmaster-run: %s: row %lu: record %s crc '%s' is not four hex "
                    "digits\n",
                    path, line_number, fields[2], fields[11]);
            status = COGMASTER__EXIT_USAGE;
            break;
        }

        if (!in_block || strcmp(fields[0], b.console) != 0 || strcmp(fields[1], b.rom) != 0) {
            if (in_block) {
                status = finish_block(path, &b, &blocks, &records);
                if (status != COGMASTER__EXIT_OK) {
                    break;
                }
                if (done == BLOCKS_MAX) {
                    fprintf(stderr, "cogmaster-run: %s: row %lu: more than %u console blocks\n",
                            path, line_number, (unsigned)BLOCKS_MAX);
                    status = COGMASTER__EXIT_USAGE;
                    break;
                }
                memcpy(done_console[done], b.console, strlen(b.console) + 1u);
                memcpy(done_rom[done], b.rom, strlen(b.rom) + 1u);
                done++;
            }
            for (unsigned k = 0u; k < done; k++) {
                if (strcmp(fields[0], done_console[k]) == 0 &&
                    strcmp(fields[1], done_rom[k]) == 0) {
                    fprintf(stderr,
                            "cogmaster-run: %s: row %lu: console %s rom %s appears in a second "
                            "block\n",
                            path, line_number, fields[0], fields[1]);
                    status = COGMASTER__EXIT_USAGE;
                    break;
                }
            }
            if (status != COGMASTER__EXIT_OK) {
                break;
            }
            if (!copy_name(b.console, fields[0], path, line_number, "console") ||
                !copy_name(b.rom, fields[1], path, line_number, "rom")) {
                status = COGMASTER__EXIT_USAGE;
                break;
            }
            memset(b.records, 0, sizeof b.records);
            memset(b.seen, 0, sizeof b.seen);
            b.typed_crc = typed_crc;
            b.count = 0;
            in_block = 1;
        }
        if (typed_crc != b.typed_crc) {
            fprintf(stderr,
                    "cogmaster-run: %s: row %lu: record %s crc %s differs from %04X in the same "
                    "block\n",
                    path, line_number, fields[2], fields[11], b.typed_crc);
            status = COGMASTER__EXIT_USAGE;
            break;
        }
        if (b.seen[id] != 0u) {
            fprintf(stderr, "cogmaster-run: %s: row %lu: record %s appears twice\n", path,
                    line_number, fields[2]);
            status = COGMASTER__EXIT_USAGE;
            break;
        }
        b.seen[id] = 1;
        uint8_t *r = b.records + (size_t)id * 4u;
        r[0] = (uint8_t)id;
        r[1] = (uint8_t)(valid != 0 ? 1u : 0u);
        r[2] = (uint8_t)(valid != 0 ? word & 0xFFu : 0u);
        r[3] = (uint8_t)(valid != 0 ? (word >> 8) & 0xFFu : 0u);
        b.count++;
    }
    if (status == COGMASTER__EXIT_OK) {
        if (!have_header) {
            fprintf(stderr, "cogmaster-run: %s: no header row\n", path);
            status = COGMASTER__EXIT_USAGE;
        } else if (!in_block) {
            fprintf(stderr, "cogmaster-run: %s: no session rows\n", path);
            status = COGMASTER__EXIT_USAGE;
        } else {
            status = finish_block(path, &b, &blocks, &records);
        }
    }
    if (fclose(f) != 0 && status == COGMASTER__EXIT_OK) {
        fprintf(stderr, "cogmaster-run: %s: cannot close the file\n", path);
        status = COGMASTER__EXIT_FAILURE;
    }
    if (status == COGMASTER__EXIT_OK) {
        printf("session=%u consoles records=%u crc=ok\n", blocks, records);
    }
    return status;
}
