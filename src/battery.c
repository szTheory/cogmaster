/* Classified persistence is independent of mapper enable registers and RAM
   decoding. See docs/hardware/cartridges.md and docs/saves.md. */
#include <string.h>
#include "internal.h"

uint32_t cogmaster__battery_length(const cogmaster *m)
{
    const struct cogmaster__cart *c = &m->cart;
    if (c->persistence != COGMASTER_PERSISTENCE_BATTERY ||
        c->persistence_geometry != COGMASTER_GEOMETRY_SUPPORTED || c->ram == NULL ||
        c->persistent_size > c->ram_size)
        return 0u;
    return c->persistent_size;
}

/* What a cartridge the table does not know saves is unknown, so the span a host asks for here is a
   guess: 32 KiB, all the cartridge RAM the core decodes on the Sega board. */
int cogmaster__battery_assume(cogmaster_cart_info *probe, uint32_t machine)
{
    if (probe->identified != 0u || probe->board != COGMASTER__BOARD_SEGA ||
        (machine != COGMASTER_MACHINE_SMS1 && machine != COGMASTER_MACHINE_SMS2 &&
         machine != COGMASTER_MACHINE_GG))
        return 0;
    probe->persistence = COGMASTER_PERSISTENCE_BATTERY;
    probe->persistent_size = 32768u;
    probe->persistence_geometry = COGMASTER_GEOMETRY_SUPPORTED;
    return 1;
}

void cogmaster__battery_write(cogmaster *m, uint32_t offset, uint8_t value)
{
    m->cart.ram[offset] = value;
    if (offset < cogmaster__battery_length(m))
        m->cart.generation++;
}

cogmaster_status cogmaster_get_battery(const cogmaster *m, cogmaster_battery *out)
{
    if (m == NULL || out == NULL)
        return COGMASTER_STATUS_ERR_ARGUMENT;
    cogmaster_status st = cogmaster__check_out_size(out, (uint32_t)sizeof *out);
    if (st != COGMASTER_STATUS_OK)
        return st;
    if (!m->loaded)
        return COGMASTER_STATUS_ERR_NO_CONTENT;
    cogmaster_battery b;
    memset(&b, 0, sizeof b);
    b.size = out->size;
    b.length = cogmaster__battery_length(m);
    if (b.length != 0u) {
        b.data = m->cart.ram;
        b.knowledge = m->cart.assumed != 0u ? COGMASTER_BATTERY_ASSUMED : COGMASTER_BATTERY_KNOWN;
        b.generation = m->cart.generation;
    } else if (m->cart.rom == NULL || m->cart.persistence == COGMASTER_PERSISTENCE_NONE) {
        b.knowledge = COGMASTER_BATTERY_NONE;
    } else if (m->cart.persistence == COGMASTER_PERSISTENCE_BATTERY) {
        b.knowledge = COGMASTER_BATTERY_UNSUPPORTED;
    }
    cogmaster__write_out(out, &b, (uint32_t)sizeof b);
    return COGMASTER_STATUS_OK;
}

cogmaster_status cogmaster_import_battery(cogmaster *m, const void *data, size_t length)
{
    if (m == NULL)
        return COGMASTER_STATUS_ERR_ARGUMENT;
    if (!m->loaded)
        return COGMASTER_STATUS_ERR_NO_CONTENT;
    uint32_t span = cogmaster__battery_length(m);
    if (span == 0u)
        return m->cart.rom == NULL || m->cart.persistence == COGMASTER_PERSISTENCE_NONE
                   ? COGMASTER_STATUS_ERR_NO_CONTENT
                   : COGMASTER_STATUS_ERR_UNSUPPORTED_BOARD;
    /* A 93C46 word is two bytes, so a prefix would split one: the chip takes none or all. */
    if (length > span ||
        (m->cart.board == COGMASTER__BOARD_SEGA_EEPROM && length != 0u && length != span))
        return COGMASTER_STATUS_ERR_SAVE_SIZE;
    if (data == NULL && length != 0u)
        return COGMASTER_STATUS_ERR_ARGUMENT;
    /* Validate everything before applying; memmove also permits a host to
       import from a view into the exposed memory. Import is generation-neutral. */
    if (length != 0u)
        memmove(m->cart.ram, data, length);
    memset(m->cart.ram + length, 0xff, span - length);
    return COGMASTER_STATUS_OK;
}
