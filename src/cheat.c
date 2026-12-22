/* Game Genie, Pro Action Replay and X-Terminator cheats: the model the library
   stores. A Game Genie code names a cartridge address, the byte to substitute
   and, optionally, a compare byte the circuit gates the substitution on (SMS
   Power Game Genie facts page; US Patent 5,112,051). The model here substitutes
   the value a cartridge read returns and touches no other state: it writes no
   guest memory, no cartridge RAM and not the ROM image.
   A Pro Action Replay code names a work-RAM address in $C000-$DFFF and the byte
   to write there. The frame path writes the stored byte to work RAM once per
   frame at the frame origin, and a state load re-applies it immediately, so the
   patch is present without waiting a frame. An X-Terminator code names the same
   interval and writes at a different moment: when the CPU accepts the $0038
   interrupt vector (IM 0 or IM 1), the write runs before the guest handler's
   first instruction. The trailing kind byte decides which admission rule runs:
   a Game Genie entry is bounded to the cartridge read the substitution hooks,
   the two work-RAM kinds to $C000-$DFFF. The 64-entry capacity and the
   first-match-in-slot-order tie-break are model choices pinned by tests, not
   facts about the device, whose own list is undocumented. There is no
   file-scope state: the table lives in the instance and the apply path
   allocates nothing. */
#include "internal.h"

#include <string.h>

#include "cheat.h"

void cogmaster__cheat_reset(cogmaster *m)
{
    m->cheats.count = 0u;
    m->cheats.par_count = 0u;
    m->cheats.xt_count = 0u;
}

/* Append a code of any of the three kinds, or refuse without changing
   anything: every check runs before the first write. The order is NULL/loaded,
   the SG-1000 family profile, capacity, kind validation, then the kind's own
   argument and address rules, then the single write. The public wrapper never
   validates kind; this entry point is where an unknown kind or a work-RAM
   compare becomes ERR_ARGUMENT. */
uint32_t cogmaster__cheat_add_kind(cogmaster *m, const struct cogmaster__cheat_code *c,
                                   uint32_t kind)
{
    struct cogmaster__cheat_code stored;

    if (m == NULL || m->loaded == 0u || c == NULL) {
        return COGMASTER__CHEAT_ERR_NO_CONTENT;
    }
    if (cogmaster__tms(m)) {
        return COGMASTER__CHEAT_ERR_PROFILE_REFUSED;
    }
    if (m->cheats.count >= COGMASTER_CHEAT_MAX) {
        return COGMASTER__CHEAT_ERR_TABLE_FULL;
    }
    if (kind > COGMASTER__CHEAT_KIND_X_TERMINATOR) {
        return COGMASTER__CHEAT_ERR_ARGUMENT;
    }
    /* A closed switch keeps the shipped check order and refuses to treat a new
       kind as a Game Genie: the old two-arm if/else did exactly that. */
    switch (kind) {
    case COGMASTER__CHEAT_KIND_GAME_GENIE:
        if (m->cart.sg_window != COGMASTER__SG_WINDOW_NONE ||
            c->address >= COGMASTER_CHEAT_APPLY_MAX ||
            (m->cart.board == COGMASTER__BOARD_ROM_ONLY && c->address >= m->cart.size)) {
            /* A Game Genie add refuses the SG RAM window (its base varies by
               board: $8000-$9FFF on Castle and Othello, $2000-$3FFF on Dahjee A
               and, on Dahjee B, the whole $C000-$FFFF interval), an address at
               or above $C000 (work RAM answers before the mapper read) and, on a
               board that cannot bank, an address past the image size (ROM_ONLY
               pads above the image with $FF). The work-RAM kinds are not
               refused by a window: the write answers the window first, so the
               byte lands in the window's own buffer rather than being shadowed,
               while the public load path can produce a window only on an
               SG-1000 family profile, which the profile check above already
               refuses.
               This window branch therefore defends the injected-test state
               rather than distinguishing a public load path. */
            return COGMASTER__CHEAT_ERR_ADDRESS;
        }
        break;
    case COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY:
    case COGMASTER__CHEAT_KIND_X_TERMINATOR:
        /* Both work-RAM kinds write the closed $C000-$DFFF interval and carry
           no compare; only the moment of the write differs. */
        if (c->has_compare != 0u) {
            return COGMASTER__CHEAT_ERR_ARGUMENT;
        }
        if (c->address < COGMASTER_CHEAT_APPLY_MAX || c->address > COGMASTER_CHEAT_ADDR_MAX) {
            return COGMASTER__CHEAT_ERR_ADDRESS;
        }
        break;
    default:
        return COGMASTER__CHEAT_ERR_ARGUMENT;
    }
    stored = *c;
    stored.kind = (uint8_t)kind;
    m->cheats.code[m->cheats.count] = stored;
    m->cheats.count++;
    if (kind == COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY) {
        m->cheats.par_count++;
    } else if (kind == COGMASTER__CHEAT_KIND_X_TERMINATOR) {
        m->cheats.xt_count++;
    }
    return COGMASTER__CHEAT_OK;
}

/* The internal callers already carry a kind byte; this thin delegate names it
   so they need not repeat it. */
uint32_t cogmaster__cheat_add(cogmaster *m, const struct cogmaster__cheat_code *c)
{
    uint32_t kind = c == NULL ? COGMASTER__CHEAT_KIND_GAME_GENIE : (uint32_t)c->kind;
    return cogmaster__cheat_add_kind(m, c, kind);
}

/* The internal reason as the public status: an address or profile refusal is a
   range refusal, a full table its own status, an argument refusal its own, and
   any reason the public path never produces is a malformed argument. */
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
    case COGMASTER__CHEAT_ERR_ARGUMENT:
        return COGMASTER_STATUS_ERR_ARGUMENT;
    default:
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
}

cogmaster_status cogmaster_cheat_add(cogmaster *m, const cogmaster_cheat *c)
{
    uint32_t kind = COGMASTER_CHEAT_KIND_GAME_GENIE;
    uint32_t tag = 0u;
    struct cogmaster__cheat_code code = {0};

    if (m == NULL || c == NULL) {
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
    cogmaster_status st =
        cogmaster__check_size(c, COGMASTER__FIRST_SIZE_CHEAT, (uint32_t)sizeof *c);
    if (st != COGMASTER_STATUS_OK) {
        return st;
    }
    /* A compare value is either a byte or COGMASTER_CHEAT_ANY; anything else is
       neither and is a malformed argument. */
    if (c->compare != COGMASTER_CHEAT_ANY && c->compare > 0xFFu) {
        return COGMASTER_STATUS_ERR_ARGUMENT;
    }
    /* Read kind only when the caller's size tag covers all four bytes at offset
       12; a 12-byte caller reads it as Game Genie, the field's zero default.
       Reading c->kind directly from a 12-byte object would be an out-of-bounds
       read the size check does not prevent. */
    memcpy(&tag, c, sizeof tag);
    if (tag > COGMASTER__FIRST_SIZE_CHEAT && offsetof(cogmaster_cheat, kind) + sizeof kind <= tag) {
        memcpy(&kind, (const uint8_t *)c + offsetof(cogmaster_cheat, kind), sizeof kind);
    }
    code.address = c->address;
    code.data = c->data;
    code.has_compare = (uint8_t)(c->compare != COGMASTER_CHEAT_ANY);
    code.compare = code.has_compare != 0u ? (uint8_t)c->compare : 0u;
    return cheat_status(cogmaster__cheat_add_kind(m, &code, kind));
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
   address matches and whose compare byte is absent or equal, else v. A
   work-RAM entry (Pro Action Replay or X-Terminator) cannot reach this funnel:
   the bus answers $C000 and up as work RAM before the mapper read this
   substitution hooks, so its address never arrives here. That is why the loop
   carries no kind filter. */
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

/* The once-per-frame write: every Pro Action Replay entry writes its byte,
   in slot order, so two entries naming one address leave the later slot's
   byte. The cached count makes the common frame one compare; the walk is
   bounded by the fixed table, allocates nothing and touches no beam, fault
   or bus last-data byte. */
void cogmaster__cheat_write_ram(cogmaster *m)
{
    if (m->cheats.par_count == 0u) {
        return;
    }
    for (uint32_t i = 0u; i < m->cheats.count; i++) {
        const struct cogmaster__cheat_code *c = &m->cheats.code[i];
        if (c->kind == COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY) {
            cogmaster__bus_poke_ram(m, c->address, c->data);
        }
    }
}

/* The interrupt-apply write: every X-Terminator entry writes its byte, in slot
   order, when the CPU accepts the $0038 vector. The cached count makes an
   interrupt with no X-Terminator code one compare; the walk is bounded by the
   fixed table, allocates nothing and touches no beam, fault or bus last-data
   byte. The Pro Action Replay writer above never writes these entries, and
   this writer never writes a Pro Action Replay one. */
void cogmaster__cheat_write_ram_interrupt(cogmaster *m)
{
    if (m->cheats.xt_count == 0u) {
        return;
    }
    for (uint32_t i = 0u; i < m->cheats.count; i++) {
        const struct cogmaster__cheat_code *c = &m->cheats.code[i];
        if (c->kind == COGMASTER__CHEAT_KIND_X_TERMINATOR) {
            cogmaster__bus_poke_ram(m, c->address, c->data);
        }
    }
}
