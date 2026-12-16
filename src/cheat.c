/* Read-substitution cheats: the model the library applies.
   A Game Genie code names a cartridge address, the byte to substitute and,
   optionally, a compare byte the circuit gates the substitution on (SMS Power
   Game Genie facts page; US Patent 5,112,051). The model here substitutes the
   value a cartridge read returns and touches no other state: it writes no
   guest memory, no cartridge RAM and not the ROM image.
   The 64-entry capacity and the first-match-in-slot-order tie-break are model
   choices pinned by tests, not facts about the device, whose own list is
   undocumented. There is no file-scope state: the table lives in the instance
   and the apply path allocates nothing. */
#include "internal.h"

#include "cheat.h"

void cogmaster__cheat_reset(cogmaster *m)
{
    m->cheats.count = 0u;
}

/* Append a code, or refuse without changing anything: every check runs before
   the first write. An address at or above $C000, at or above the image size on
   a board that cannot bank, an SG-1000 profile and an SG RAM-window image can
   never be patched by the cartridge-read funnel, so a code there is refused
   rather than accepted inert. */
uint32_t cogmaster__cheat_add(cogmaster *m, const struct cogmaster__cheat_code *c)
{
    if (m == NULL || m->loaded == 0u) {
        return COGMASTER__CHEAT_ERR_NO_CONTENT;
    }
    if (m->machine == COGMASTER_MACHINE_SG1000 || m->cart.sg_window != COGMASTER__SG_WINDOW_NONE) {
        return COGMASTER__CHEAT_ERR_PROFILE_REFUSED;
    }
    if (m->cheats.count >= COGMASTER_CHEAT_MAX) {
        return COGMASTER__CHEAT_ERR_TABLE_FULL;
    }
    /* A banked board still answers real ROM across $0000-$BFFF through its bank
       table even when the image is only 32 KiB, so only a board that cannot
       bank (ROM_ONLY, which pads above the image with $FF) is bounded by the
       image size. */
    if (c->address >= COGMASTER_CHEAT_APPLY_MAX ||
        (m->cart.board == COGMASTER__BOARD_ROM_ONLY && c->address >= m->cart.size)) {
        return COGMASTER__CHEAT_ERR_ADDRESS;
    }
    m->cheats.code[m->cheats.count] = *c;
    m->cheats.count++;
    return COGMASTER__CHEAT_OK;
}

/* The internal reason as the public status: an address or profile refusal is a
   range refusal, a full table its own status, and any reason the public path
   never produces is a malformed argument. */
static cogmaster_status cheat_status(uint32_t reason)
{
    switch (reason) {
    case COGMASTER__CHEAT_OK:
        return COGMASTER_STATUS_OK;
    case COGMASTER__CHEAT_ERR_NO_CONTENT:
        return COGMASTER_STATUS_ERR_NO_CONTENT;
    case COGMASTER__CHEAT_ERR_TABLE_FULL:
        return COGMASTER_STATUS_ERR_CHEAT_FULL;
    case COGMASTER__CHEAT_ERR_ADDRESS:
    case COGMASTER__CHEAT_ERR_PROFILE_REFUSED:
        return COGMASTER_STATUS_ERR_CHEAT_RANGE;
    default:
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
}

cogmaster_status cogmaster_cheat_add(cogmaster *m, const cogmaster_cheat *c)
{
    if (m == NULL || c == NULL) {
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
    cogmaster_status st =
        cogmaster__check_size(c, COGMASTER__FIRST_SIZE_CHEAT, COGMASTER__FIRST_SIZE_CHEAT);
    if (st != COGMASTER_STATUS_OK) {
        return st;
    }
    /* A compare value is either a byte or COGMASTER_CHEAT_ANY; anything else is
       neither and is a malformed argument. */
    if (c->compare != COGMASTER_CHEAT_ANY && c->compare > 0xFFu) {
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
    struct cogmaster__cheat_code code = {0};
    code.address = c->address;
    code.data = c->data;
    code.has_compare = (uint8_t)(c->compare != COGMASTER_CHEAT_ANY);
    code.compare = code.has_compare != 0u ? (uint8_t)c->compare : 0u;
    return cheat_status(cogmaster__cheat_add(m, &code));
}

cogmaster_status cogmaster_cheat_clear(cogmaster *m)
{
    if (m == NULL) {
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
    cogmaster__cheat_reset(m);
    return COGMASTER_STATUS_OK;
}

/* The byte a read at addr returns: the first entry in slot order whose
   address matches and whose compare byte is absent or equal, else v. */
uint8_t cogmaster__cheat_apply(const cogmaster *m, uint16_t addr, uint8_t v)
{
    for (uint32_t i = 0u; i < m->cheats.count; i++) {
        const struct cogmaster__cheat_code *c = &m->cheats.code[i];
        if (c->address == addr && (c->has_compare == 0u || c->compare == v)) {
            return c->data;
        }
    }
    return v;
}
