/* Pin mixing and input history through the public frame boundary. */
#include "state.h"

static void input_frame(cogmaster *m, const cogmaster_input *in)
{
    CHECK_EQ_U64(cogmaster_set_input(m, in), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(m, NULL), COGMASTER_STATUS_OK);
}

static void test_pad_pins(void)
{
    const uint32_t machines[] = {COGMASTER_MACHINE_SMS1, COGMASTER_MACHINE_SMS2,
                                 COGMASTER_MACHINE_GG};
    for (uint32_t model = 0u; model < 3u; model++) {
        for (uint32_t region = COGMASTER_REGION_EXPORT; region <= COGMASTER_REGION_JAPAN;
             region++) {
            cogmaster *m = load(machines[model], region, COGMASTER_TV_NTSC);
            cogmaster_input in = {0};
            in.size = sizeof in;
            for (uint32_t pad = 0u; pad < 2u; pad++) {
                for (uint32_t bit = 0u; bit < 6u; bit++) {
                    in.p1 = pad == 0u ? 1u << bit : 0u;
                    in.p2 = pad == 1u ? 1u << bit : 0u;
                    input_frame(m, &in);
                    uint32_t dc =
                        pad == 0u ? 1u << bit : (model != 2u && bit < 2u ? 1u << (bit + 6u) : 0u);
                    uint32_t dd = pad == 1u && model != 2u && bit >= 2u ? 1u << (bit - 2u) : 0u;
                    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), 255u ^ dc);
                    CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu), 255u ^ dd);
                }
            }
            in.p1 = 63u;
            in.p2 = 63u;
            in.reset = 1u;
            input_frame(m, &in);
            CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu), model == 2u ? 0xC0u : 0u);
            CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu),
                         model == 2u
                             ? 0xFFu
                             : (model == 0u && region == COGMASTER_REGION_EXPORT ? 0xE0u : 0xF0u));
            if (model != 2u) {
                /* Both TR pins output high override pressed button 2. */
                cogmaster__bus_out(m, 0x3Fu, 0xFAu);
                CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu) & 0x20u,
                             region == COGMASTER_REGION_EXPORT ? 0x20u : 0u);
                CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu) & 8u,
                             region == COGMASTER_REGION_EXPORT ? 8u : 0u);
                in.p1 = in.p2 = 0u;
                input_frame(m, &in);
                cogmaster__bus_out(m, 0x3Fu, 0xAAu);
                CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDCu) & 0x20u, 0u);
                CHECK_EQ_HEX(cogmaster__bus_in(m, 0xDDu) & 8u, 0u);
            }
            cogmaster_destroy(m);
        }
    }
}

static void test_pause_history(void)
{
    cogmaster *a = export_sms(), *b = export_sms();
    /* A guest NMI handler increments work RAM then returns. */
    static const uint8_t handler[] = {0x21u, 0x00u, 0xC1u, 0x34u, 0xEDu, 0x45u};
    for (uint32_t k = 0u; k < sizeof handler; k++) {
        a->cart.rom[0x66u + k] = handler[k];
        b->cart.rom[0x66u + k] = handler[k];
    }
    cogmaster_input in = {0};
    in.size = sizeof in;
    in.pause = 1u;
    input_frame(a, &in);
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 1u);
    CHECK_EQ_U64(b->ram[0x100], 0u);
    in.port1 = COGMASTER_DEVICE_NONE;
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 1u);
    in.pause = 0u;
    input_frame(a, &in);
    in.port1 = COGMASTER_DEVICE_PAD;
    in.pause = 1u;
    input_frame(a, &in);
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 1u);
    /* Interleaving another instance cannot rearm a held edge. */
    input_frame(b, &in);
    CHECK_EQ_U64(b->ram[0x100], 1u);
    in.pause = 0u;
    input_frame(a, &in);
    in.pause = 1u;
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 2u);
    CHECK_EQ_U64(b->ram[0x100], 1u);
    static uint8_t state[400000];
    size_t n = cogmaster__state_size(a);
    CHECK(n <= sizeof state);
    CHECK_EQ_U64(cogmaster__state_save(a, state, sizeof state), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster__state_load(b, state, n), COGMASTER_STATUS_OK);
    input_frame(b, &in);
    CHECK_EQ_U64(b->ram[0x100], 2u);
    /* Corrupt each serialized input/lag field at its most significant byte,
       reseal, and prove refusal does not partially apply any state, including
       pending input. A field whose every value is in range (a key word with
       all 32 matrix cells used) has no corrupt byte to try. */
    size_t count = cogmaster__state_record(b, NULL, 0u);
    struct cogmaster__state_field *fields = malloc(count * sizeof *fields);
    CHECK(fields != NULL);
    if (fields != NULL) {
        cogmaster__state_record(b, fields, count);
        static uint8_t snapshot[sizeof(struct cogmaster)];
        memcpy(snapshot, b, sizeof *b);
        for (size_t k = 0u; k < count; k++) {
            if (strncmp(fields[k].name, "input_", 6u) == 0 &&
                fields[k].max != (uint64_t)UINT32_MAX) {
                size_t off = fields[k].offset + fields[k].width - 1u;
                uint8_t old = state[off];
                state[off] = 255u;
                cogmaster__state_seal(state, n);
                CHECK_EQ_U64(cogmaster__state_load(b, state, n),
                             COGMASTER_STATUS_ERR_STATE_CORRUPT);
                CHECK(memcmp(snapshot, b, sizeof *b) == 0);
                state[off] = old;
            }
        }
        free(fields);
    }
    /* An invalid absolute input leaves pending input and history untouched. */
    in.p2 = 64u;
    CHECK_EQ_U64(cogmaster_set_input(b, &in), COGMASTER_STATUS_ERR_ARGUMENT);
    CHECK_EQ_U64(cogmaster_run_frame(b, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(b->ram[0x100], 2u);
    cogmaster_destroy(a);
    cogmaster_destroy(b);
}

/* The keyboard's RESET key on the SC-3000 is one Z80 /NMI to $0066 per 0->1
   edge, never a CPU reset; pause is ignored on the console. A pending edge
   rides the saved state. */
static void test_reset_history(void)
{
    cogmaster *a = load(COGMASTER_MACHINE_SC3000, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
    /* A guest NMI handler increments work RAM then returns. */
    static const uint8_t handler[] = {0x21u, 0x00u, 0xC1u, 0x34u, 0xEDu, 0x45u};
    for (uint32_t k = 0u; k < sizeof handler; k++) {
        a->cart.rom[0x66u + k] = handler[k];
    }
    cogmaster_input in = {0};
    in.size = sizeof in;
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 0u);

    /* The four PPI bytes are byte-identical across a RESET press: RESET is a
       keyboard key, not a pad. */
    uint8_t ppi[4];
    for (uint32_t p = 0u; p < 4u; p++) {
        ppi[p] = cogmaster__bus_in(a, (uint16_t)(0xDCu + p));
    }

    /* Held for two frames: one edge, one handler run. */
    in.reset = 1u;
    input_frame(a, &in);
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 1u);
    for (uint32_t p = 0u; p < 4u; p++) {
        CHECK_EQ_HEX(cogmaster__bus_in(a, (uint16_t)(0xDCu + p)), ppi[p]);
    }

    /* Held across four frames still counts once. */
    input_frame(a, &in);
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 1u);

    /* Pause is ignored on the SC-3000: the level changes nothing and the VDP
       stays unpaused. */
    in.pause = 1u;
    input_frame(a, &in);
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 1u);
    CHECK_EQ_U64(a->vdp.pause, 0u);
    in.pause = 0u;

    /* Release and press again: a second edge. */
    in.reset = 0u;
    input_frame(a, &in);
    in.reset = 1u;
    input_frame(a, &in);
    CHECK_EQ_U64(a->ram[0x100], 2u);

    /* A pending edge rides the saved state: save with RESET held and not yet
       consumed, load into a second instance, and the handler runs once there. */
    cogmaster *b = load(COGMASTER_MACHINE_SC3000, COGMASTER_REGION_EXPORT, COGMASTER_TV_NTSC);
    for (uint32_t k = 0u; k < sizeof handler; k++) {
        b->cart.rom[0x66u + k] = handler[k];
    }
    in.reset = 0u;
    input_frame(a, &in);
    in.reset = 1u;
    CHECK_EQ_U64(cogmaster_set_input(a, &in), COGMASTER_STATUS_OK);
    static uint8_t state[400000];
    size_t n = cogmaster__state_size(a);
    CHECK(n <= sizeof state);
    CHECK_EQ_U64(cogmaster__state_save(a, state, sizeof state), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster__state_load(b, state, n), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(cogmaster_run_frame(b, NULL), COGMASTER_STATUS_OK);
    CHECK_EQ_U64(b->ram[0x100], 3u);
    cogmaster_destroy(a);
    cogmaster_destroy(b);
}

static void test_lag_decode(void)
{
    for (uint32_t profile = 0u; profile < 4u; profile++) {
        cogmaster *m = profile == 0u   ? export_sms()
                       : profile == 1u ? japan_sms()
                                       : gg(COGMASTER_REGION_EXPORT);
        if (profile == 3u)
            m->video_mode = COGMASTER_VIDEO_SMS;
        for (uint32_t p = 0u; p < 256u; p++) {
            m->input_read = 0u;
            (void)cogmaster__bus_in(m, (uint16_t)(0x1200u | p));
            /* The export mirrors of $F0 to $F2 answer as $DC and $DD but are no input. */
            int decoded = profile == 0u ? p >= 0xC0u && (p < 0xF0u || p > 0xF2u)
                                        : p == 0xDCu || p == 0xDDu ||
                                              (profile >= 2u && (p == 0xC0u || p == 0xC1u)) ||
                                              (profile == 2u && p == 0u);
            CHECK_EQ_U64(m->input_read, decoded ? 1u : 0u);
        }
        m->input_read = 0u;
        (void)cogmaster_peek(m, COGMASTER_SPACE_BUS, 0xDCu);
        CHECK_EQ_U64(m->input_read, 0u);
        if (profile < 2u) {
            cogmaster__bus_out(m, 0x3Eu, 0xAFu);
            (void)cogmaster__bus_in(m, 0xDCu);
            CHECK_EQ_U64(m->input_read, 0u);
        }
        cogmaster_run_result r = {0};
        r.size = sizeof r;
        CHECK_EQ_U64(cogmaster_run_frame(m, &r), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(r.lagged, 1u);
        /* A guest IN loop, rather than host polling, clears the flag. */
        static const uint8_t poll[] = {0xDBu, 0xDCu, 0xC3u, 0u, 0u};
        memcpy(m->cart.rom, poll, sizeof poll);
        CHECK_EQ_U64(cogmaster_reset(m, COGMASTER_RESET_POWER), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(cogmaster_run_frame(m, &r), COGMASTER_STATUS_OK);
        CHECK_EQ_U64(r.lagged, 0u);
        cogmaster_destroy(m);
    }
}
