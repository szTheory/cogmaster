/* Closed-form oracle for the owned SK-1100 keyboard fixture (tests/roms/src/sc3000_keyboard.asm).

   The record values are a function of the documented hardware: the 62-cell 8 by 12 matrix, the
   8255 PPI rules and the bipartite ghosting model for the SC-3000, and the two controller ports for
   the SG-1000 control. Nothing here includes internal.h or links src/ppi.c; this is a second
   expression of the model in docs/hardware/keyboard.md, so a wrong core cannot pass itself.

   Modes (argv[4]):
     literals <csv>   compute every record for both machines from the canonical script and compare
                      each sc3000_keyboard CSV row against the model; exits 1 on a mismatch
     compare <image> <input>
                      run the image through the public API with the input script and compare every
                      mailbox record against the model
   argv: image profile mode [csv | input]. literals ignores the first three but the tests pass them.
   The script is the same 62-cell order the fixture presses one key per frame: rows 0-3 columns 0-8,
   row 4 columns 0-3 and 5-8, row 5 columns 0-3, 5, 6, 8 and 11, row 6 columns 0-3, 5, 6, 8, 9, 10
   and 11, for 62 cells. Frames 63 and 64 hold the ghosting pattern and its one-key control. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cogmaster.h"
#include "../check.h"

#define ROM_ID 26
#define MAX_ID 0x2Cu
#define CANON_FRAMES 68
#define WORK_FRAMES 64

/* The 62 matrix cells in row-major order (docs/hardware/keyboard.md). Row 3 column 8 is the minus
   key; the unused cells (row 4 column 4, row 5 columns 4 and 7, row 6 columns 4 and 7) are absent.
 */
static const struct {
    unsigned row, col;
} cells[62] = {
    {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5},  {0, 6},  {0, 7},  {0, 8}, {1, 0}, {1, 1},
    {1, 2}, {1, 3}, {1, 4}, {1, 5}, {1, 6}, {1, 7},  {1, 8},  {2, 0},  {2, 1}, {2, 2}, {2, 3},
    {2, 4}, {2, 5}, {2, 6}, {2, 7}, {2, 8}, {3, 0},  {3, 1},  {3, 2},  {3, 3}, {3, 4}, {3, 5},
    {3, 6}, {3, 7}, {3, 8}, {4, 0}, {4, 1}, {4, 2},  {4, 3},  {4, 5},  {4, 6}, {4, 7}, {4, 8},
    {5, 0}, {5, 1}, {5, 2}, {5, 3}, {5, 5}, {5, 6},  {5, 8},  {5, 11}, {6, 0}, {6, 1}, {6, 2},
    {6, 3}, {6, 5}, {6, 6}, {6, 8}, {6, 9}, {6, 10}, {6, 11},
};

struct frame {
    unsigned p1, p2, reset;
    uint32_t keys[3];
};

struct expected {
    unsigned value[MAX_ID + 1];
    int present[MAX_ID + 1];
};

static void set_key(uint32_t keys[3], unsigned bit)
{
    keys[bit >> 5] |= 1u << (bit & 31u);
}

static unsigned key_bit(const uint32_t keys[3], unsigned row, unsigned col)
{
    unsigned b = row * 12u + col;
    return (keys[b >> 5] >> (b & 31u)) & 1u;
}

/* The ghost column mask for a row (rows 0-6 only): rows and columns are the 19 nodes of a bipartite
   graph and each pressed key an edge, so with row R driven low every column in R's component reads
   low. This is the model, not a measurement; neither ares nor MAME models ghosting. */
static unsigned ghost_columns(const uint32_t keys[3], unsigned row)
{
    unsigned rmask[7] = {0}, cmask[12] = {0};
    for (unsigned r = 0; r < 7u; r++) {
        for (unsigned c = 0; c < 12u; c++) {
            if (key_bit(keys, r, c)) {
                rmask[r] |= 1u << c;
                cmask[c] |= 1u << r;
            }
        }
    }
    unsigned rows = 1u << row, cols = 0u;
    unsigned queue[19];
    unsigned head = 0u, tail = 0u;
    queue[tail++] = row;
    while (head < tail) {
        unsigned node = queue[head++];
        if (node < 7u) {
            unsigned add = rmask[node], fresh = add & ~cols;
            cols |= add;
            for (unsigned c = 0; c < 12u; c++) {
                if (fresh & (1u << c)) {
                    queue[tail++] = 7u + c;
                }
            }
        } else {
            unsigned add = cmask[node - 7u], fresh = add & ~rows;
            rows |= add;
            for (unsigned r = 0; r < 7u; r++) {
                if (fresh & (1u << r)) {
                    queue[tail++] = r;
                }
            }
        }
    }
    return cols;
}

/* SC-3000 port A/B pin bytes for a row. Row 7 bypasses the matrix and is the two pad bytes, so a
   held matrix key never reaches it. */
static unsigned port_a(const uint32_t keys[3], unsigned row, unsigned p1, unsigned p2)
{
    if (row == 7u) {
        return (~p1 & 0x3Fu) | (((~p2) & 3u) << 6);
    }
    return (~ghost_columns(keys, row)) & 0xFFu;
}

static unsigned port_b(const uint32_t keys[3], unsigned row, unsigned p1, unsigned p2)
{
    (void)p1;
    if (row == 7u) {
        return (((~p2) >> 2) & 0x0Fu) | 0x70u;
    }
    return (((~ghost_columns(keys, row)) >> 8) & 0x0Fu) | 0x70u;
}

/* One PPI port read: a port returns its latch in output mode and the pin function in input mode;
   port C is nibble-wise and the control register always reads $FF. */
static unsigned ppi_read_sc(unsigned control, unsigned a, unsigned b, unsigned c, unsigned port,
                            const uint32_t keys[3], unsigned p1, unsigned p2)
{
    unsigned row = c & 7u;
    switch (port & 0xFFu) {
    case 0xDCu:
        return (control & 0x10u) != 0u ? port_a(keys, row, p1, p2) : a;
    case 0xDDu:
        return (control & 0x02u) != 0u ? port_b(keys, row, p1, p2) : b;
    case 0xDEu: {
        unsigned lower = (control & 0x01u) != 0u ? 0x0Fu : (c & 0x0Fu);
        unsigned upper = (control & 0x08u) != 0u ? 0xF0u : (c & 0xF0u);
        return lower | upper;
    }
    default:
        return 0xFFu;
    }
}

/* The SG-1000 answers $DC/$DD from the pads with TH pulled high ($DD sets bit 7) and $DE/$DF with
   the $DC/$DD port bytes. Writes to $DC-$DF latch nothing. */
static unsigned sg_dc(unsigned p1, unsigned p2)
{
    return (~p1 & 0x3Fu) | (((~p2) & 3u) << 6);
}

static unsigned sg_dd(unsigned p2)
{
    return (((~p2) >> 2) & 0x0Fu) | 0xF0u;
}

static unsigned sg_read(unsigned port, unsigned p1, unsigned p2)
{
    switch (port & 0xFFu) {
    case 0xDCu:
        return sg_dc(p1, p2);
    case 0xDDu:
        return sg_dd(p2);
    case 0xDEu:
        return sg_dc(p1, p2);
    default:
        return sg_dd(p2);
    }
}

/* The fixture scans rows 0-6 and finds the unique low cell across the 84 cells; zero or two or more
   low cells records $FF. On the SG-1000 every row reads the same pad bytes, so a single low bit
   repeats seven times and the scan always records $FF. */
static unsigned scan_cell(int sc3000, const struct frame *f)
{
    unsigned found = 0xFFu, count = 0u;
    for (unsigned r = 0; r < 7u; r++) {
        unsigned dc, dd;
        if (sc3000) {
            dc = port_a(f->keys, r, f->p1, f->p2);
            dd = port_b(f->keys, r, f->p1, f->p2);
        } else {
            dc = sg_read(0xDCu, f->p1, f->p2);
            dd = sg_read(0xDDu, f->p1, f->p2);
        }
        for (unsigned c = 0; c < 8u; c++) {
            if ((dc & (1u << c)) == 0u) {
                count++;
                found = (r << 4) | c;
            }
        }
        for (unsigned c = 0; c < 4u; c++) {
            if ((dd & (1u << c)) == 0u) {
                count++;
                found = (r << 4) | (8u + c);
            }
        }
    }
    return count == 1u ? found : 0xFFu;
}

/* The $DC/$DD pair after writing a row: low byte $DC, high byte $DD. */
static unsigned pair_read(int sc3000, const struct frame *f, unsigned row)
{
    unsigned dc, dd;
    if (sc3000) {
        dc = port_a(f->keys, row, f->p1, f->p2);
        dd = port_b(f->keys, row, f->p1, f->p2);
    } else {
        dc = sg_read(0xDCu, f->p1, f->p2);
        dd = sg_read(0xDDu, f->p1, f->p2);
    }
    return (dd << 8) | dc;
}

/* Every record the fixture writes, from the script and the machine model. */
static void compute(const struct frame *script, int sc3000, struct expected *ex)
{
    memset(ex, 0, sizeof *ex);
    unsigned obs[62];
    for (unsigned i = 0; i < 62u; i++) {
        obs[i] = scan_cell(sc3000, &script[i]);
    }
    for (unsigned k = 1; k <= 31u; k++) {
        ex->value[k] = (obs[2u * k - 1u] << 8) | obs[2u * k - 2u];
        ex->present[k] = 1;
    }
    /* Records 20-24: the PPI rules on frame 1 with the C latch at $05. */
    const struct frame *f1 = &script[0];
    if (sc3000) {
        ex->value[0x20] = ppi_read_sc(0x92u, 0xFFu, 0xFFu, 0x05u, 0xDFu, f1->keys, f1->p1, f1->p2);
        ex->value[0x21] = ppi_read_sc(0x92u, 0xFFu, 0xFFu, 0x05u, 0xDEu, f1->keys, f1->p1, f1->p2);
        ex->value[0x22] = ppi_read_sc(0x93u, 0xFFu, 0xFFu, 0x05u, 0xDEu, f1->keys, f1->p1, f1->p2);
        ex->value[0x23] = ppi_read_sc(0x98u, 0xFFu, 0xFFu, 0x05u, 0xDEu, f1->keys, f1->p1, f1->p2);
        ex->value[0x24] = ppi_read_sc(0x9Bu, 0xFFu, 0xFFu, 0x05u, 0xDEu, f1->keys, f1->p1, f1->p2);
    } else {
        ex->value[0x20] = sg_read(0xDFu, f1->p1, f1->p2);
        ex->value[0x21] = sg_read(0xDEu, f1->p1, f1->p2);
        ex->value[0x22] = sg_read(0xDEu, f1->p1, f1->p2);
        ex->value[0x23] = sg_read(0xDEu, f1->p1, f1->p2);
        ex->value[0x24] = sg_read(0xDEu, f1->p1, f1->p2);
    }
    for (unsigned id = 0x20u; id <= 0x24u; id++) {
        ex->present[id] = 1;
    }
    /* Records 25-28: row 7 pads, row 7 ignoring a held key, the ghosting pattern and its control.
     */
    ex->value[0x25] = pair_read(sc3000, &script[0], 7u);
    ex->value[0x26] = pair_read(sc3000, &script[1], 7u);
    ex->value[0x27] = pair_read(sc3000, &script[62], 1u);
    ex->value[0x28] = pair_read(sc3000, &script[63], 1u);
    /* Records 29-2B: the $0066 count at frames 12, 16 and 36. The reset bit is ignored on the
       SG-1000, so the count stays 0 there. */
    unsigned count = 0u, at12 = 0u, at16 = 0u, at36 = 0u;
    for (unsigned f = 1; f <= 36u; f++) {
        if (sc3000) {
            unsigned cur = script[f - 1u].reset;
            unsigned prev = f >= 2u ? script[f - 2u].reset : 0u;
            if (cur && !prev) {
                count++;
            }
        }
        if (f == 12u) {
            at12 = count;
        } else if (f == 16u) {
            at16 = count;
        } else if (f == 36u) {
            at36 = count;
        }
    }
    ex->value[0x29] = at12;
    ex->value[0x2A] = at16;
    ex->value[0x2B] = at36;
    /* Record 2C: the four port reads XOR-folded with the latches set on frame 10. */
    if (sc3000) {
        unsigned dc = 0x12u, dd = 0x34u, de = 0x56u, df = 0xFFu;
        ex->value[0x2C] = ((dc << 8) | dd) ^ ((de << 8) | df);
    } else {
        ex->value[0x2C] = 0u;
    }
    for (unsigned id = 0x25u; id <= 0x2Cu; id++) {
        ex->present[id] = 1;
    }
}

static void build_canonical(struct frame *script)
{
    for (unsigned f = 1; f <= CANON_FRAMES; f++) {
        struct frame *fr = &script[f - 1u];
        memset(fr, 0, sizeof *fr);
        if (f == 1u) {
            fr->p1 = 0x21u;
            fr->p2 = 0x0Cu;
        }
        if ((f >= 11u && f <= 16u) || (f >= 35u && f <= 40u)) {
            fr->reset = 1u;
        }
        if (f <= 62u) {
            set_key(fr->keys, cells[f - 1u].row * 12u + cells[f - 1u].col);
        } else if (f == 63u) {
            set_key(fr->keys, 0u);
            set_key(fr->keys, 12u);
            set_key(fr->keys, 1u);
        } else if (f == 64u) {
            set_key(fr->keys, 12u);
        }
    }
}

/* Splits a comma-separated line into at most max fields; returns the count. */
static int split(char *line, char sep, char **fields, int max)
{
    int n = 0;
    char *p = line;
    while (n < max) {
        fields[n++] = p;
        char *comma = strchr(p, sep);
        if (comma == NULL) {
            break;
        }
        *comma = '\0';
        p = comma + 1;
    }
    if (n > 0) {
        char *e = fields[n - 1];
        size_t len = strlen(e);
        while (len > 0u && (e[len - 1] == '\n' || e[len - 1] == '\r')) {
            e[--len] = '\0';
        }
    }
    return n;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int decode_keys(const char *hex, uint32_t keys[3])
{
    uint32_t word[3] = {0u, 0u, 0u};
    if (strlen(hex) != 21u) {
        return 0;
    }
    for (unsigned i = 0; i < 21u; i++) {
        int v = hexval(hex[i]);
        if (v < 0) {
            return 0;
        }
        unsigned w = i < 5u ? 2u : (i < 13u ? 1u : 0u);
        word[w] = word[w] << 4 | (uint32_t)v;
    }
    keys[0] = word[0];
    keys[1] = word[1];
    keys[2] = word[2];
    return 1;
}

static int parse_input(const char *path, struct frame *script, int max)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return -1;
    }
    char line[256];
    int n = 0;
    while (n < max && fgets(line, sizeof line, f) != NULL) {
        unsigned p1, p2, pause, reset, start;
        char keys[64];
        if (sscanf(line, "p1=%2x p2=%2x pause=%1u reset=%1u start=%1u keys=%21s", &p1, &p2, &pause,
                   &reset, &start, keys) != 6) {
            fclose(f);
            return -1;
        }
        struct frame *fr = &script[n];
        memset(fr, 0, sizeof *fr);
        fr->p1 = p1;
        fr->p2 = p2;
        fr->reset = reset;
        if (!decode_keys(keys, fr->keys)) {
            fclose(f);
            return -1;
        }
        n++;
    }
    fclose(f);
    return n;
}

/* Compares one expected field (hex, an inclusive lo-hi range, or either with a trailing '!') to a
   value. Returns 1 when the value lies inside. */
static int expected_ok(const char *field, unsigned value)
{
    char buf[32];
    size_t len = strlen(field);
    if (len == 0u || len >= sizeof buf) {
        return 0;
    }
    memcpy(buf, field, len + 1u);
    if (len > 0u && buf[len - 1u] == '!') {
        buf[len - 1u] = '\0';
    }
    char *dash = strchr(buf, '-');
    if (dash != NULL) {
        *dash = '\0';
        unsigned lo = (unsigned)strtoul(buf, NULL, 16);
        unsigned hi = (unsigned)strtoul(dash + 1, NULL, 16);
        return value >= lo && value <= hi;
    }
    return value == (unsigned)strtoul(buf, NULL, 16);
}

static void literals(const char *csv)
{
    struct frame script[CANON_FRAMES];
    build_canonical(script);
    struct expected sc, sg;
    compute(script, 1, &sc);
    compute(script, 0, &sg);
    FILE *f = fopen(csv, "r");
    if (f == NULL) {
        fprintf(stderr, "literals: cannot open %s\n", csv);
        check_failures++;
        return;
    }
    char line[1024];
    if (fgets(line, sizeof line, f) == NULL) {
        fprintf(stderr, "literals: empty csv\n");
        check_failures++;
        fclose(f);
        return;
    }
    int sc_rows = 0, sg_rows = 0;
    int sc_seen[MAX_ID + 1] = {0}, sg_seen[MAX_ID + 1] = {0};
    while (fgets(line, sizeof line, f) != NULL) {
        char *fields[6];
        if (split(line, ',', fields, 6) < 6) {
            continue;
        }
        if (strcmp(fields[0], "sc3000_keyboard") != 0) {
            continue;
        }
        int is_sc = strcmp(fields[2], "sc3000") == 0;
        int is_sg = strcmp(fields[2], "sg1000-control") == 0;
        if (!is_sc && !is_sg) {
            continue;
        }
        unsigned id = (unsigned)strtoul(fields[1], NULL, 16);
        struct expected *ex = is_sc ? &sc : &sg;
        int *seen = is_sc ? sc_seen : sg_seen;
        if (is_sc) {
            sc_rows++;
        } else {
            sg_rows++;
        }
        if (id > MAX_ID || !ex->present[id]) {
            fprintf(stderr, "literals: %s row %s has no record\n", is_sc ? "sc3000" : "sg1000",
                    fields[1]);
            check_failures++;
            continue;
        }
        if (seen[id]) {
            fprintf(stderr, "literals: %s row %s is duplicated\n", is_sc ? "sc3000" : "sg1000",
                    fields[1]);
            check_failures++;
        }
        seen[id] = 1;
        if (!expected_ok(fields[3], ex->value[id])) {
            fprintf(stderr, "literals: %s record %02X expected %s, model %04X\n",
                    is_sc ? "sc3000" : "sg1000", id, fields[3], ex->value[id]);
            check_failures++;
        }
    }
    fclose(f);
    CHECK_EQ_U64(sc_rows, 44u);
    CHECK_EQ_U64(sg_rows, 44u);
    for (unsigned id = 1; id <= MAX_ID; id++) {
        if (sc.present[id] && !sc_seen[id]) {
            fprintf(stderr, "literals: sc3000 record %02X has no row\n", id);
            check_failures++;
        }
        if (sg.present[id] && !sg_seen[id]) {
            fprintf(stderr, "literals: sg1000 record %02X has no row\n", id);
            check_failures++;
        }
    }
}

static void *alloc(void *u, size_t n)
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

static int compare(const char *image_path, const char *input_path)
{
    struct frame script[256];
    int n = parse_input(input_path, script, 256);
    if (n < (int)WORK_FRAMES) {
        fprintf(stderr, "compare: %s has %d frames, need at least %d\n", input_path, n,
                WORK_FRAMES);
        return 1;
    }
    struct expected ex;
    compute(script, 1, &ex);
    static uint8_t image[32768];
    FILE *file = fopen(image_path, "rb");
    if (file == NULL) {
        fprintf(stderr, "compare: cannot open %s\n", image_path);
        return 1;
    }
    if (fread(image, 1u, sizeof image, file) != sizeof image) {
        fprintf(stderr, "compare: %s is not 32 KiB\n", image_path);
        fclose(file);
        return 1;
    }
    fclose(file);
    cogmaster_config cfg = {0};
    cfg.size = sizeof cfg;
    cfg.allocator.alloc = alloc;
    cfg.allocator.free = release;
    cogmaster *m = NULL;
    CHECK_EQ_U64(cogmaster_create(&cfg, &m), COGMASTER_STATUS_OK);
    cogmaster_media media = {0};
    media.size = sizeof media;
    media.image = image;
    media.image_size = sizeof image;
    media.machine = COGMASTER_MACHINE_SC3000;
    media.region = COGMASTER_REGION_EXPORT;
    media.tv = COGMASTER_TV_NTSC;
    media.video_mode = COGMASTER_VIDEO_SMS;
    CHECK_EQ_U64(cogmaster_load(m, &media), COGMASTER_STATUS_OK);
    for (int i = 0; i < n; i++) {
        cogmaster_input in = {0};
        in.size = sizeof in;
        in.p1 = script[i].p1;
        in.p2 = script[i].p2;
        in.reset = script[i].reset;
        memcpy(in.keys, script[i].keys, sizeof in.keys);
        CHECK_EQ_U64(cogmaster_set_input(m, &in), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
    }
    uint8_t mb[256];
    for (unsigned i = 0; i < 256u; i++) {
        mb[i] = (uint8_t)cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xC100u + i);
    }
    CHECK(memcmp(mb, "CMDG", 4u) == 0);
    CHECK_EQ_U64(mb[7], ROM_ID);
    CHECK_EQ_HEX(mb[5], 0x00u);
    unsigned count = mb[6];
    CHECK_EQ_U64(count, 44u);
    for (unsigned r = 0; r < count && r < 60u; r++) {
        const uint8_t *rec = &mb[0x10u + 4u * r];
        unsigned id = rec[0];
        unsigned value = rec[2] | (unsigned)rec[3] << 8;
        if ((rec[1] & 1u) == 0u) {
            fprintf(stderr, "compare: record %02X is invalid\n", id);
            check_failures++;
        }
        if (id > MAX_ID || !ex.present[id]) {
            fprintf(stderr, "compare: record %02X has no model value\n", id);
            check_failures++;
            continue;
        }
        if (value != ex.value[id]) {
            fprintf(stderr, "compare: record %02X=%04X expected %04X\n", id, value, ex.value[id]);
            check_failures++;
        }
    }
    cogmaster_destroy(m);
    return check_failures == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc < 5) {
        return 2;
    }
    const char *mode = argv[4];
    if (strcmp(mode, "rows") == 0) {
        struct frame script[CANON_FRAMES];
        build_canonical(script);
        struct expected sc, sg;
        compute(script, 1, &sc);
        compute(script, 0, &sg);
        for (unsigned id = 1; id <= MAX_ID; id++) {
            if (sc.present[id]) {
                printf("sc3000 %02X %04X\n", id, sc.value[id]);
            }
            if (sg.present[id]) {
                printf("sg1000-control %02X %04X\n", id, sg.value[id]);
            }
        }
        return 0;
    }
    if (strcmp(mode, "literals") == 0) {
        literals(argc > 5 ? argv[5] : NULL);
        CHECK_DONE();
    }
    if (strcmp(mode, "compare") == 0 && argc > 5) {
        return compare(argv[1], argv[5]);
    }
    return 2;
}
