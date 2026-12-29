/* The internal state visitor. One field list drives five passes over the
   same bytes: SIZE counts them, WRITE stores the fields, VALIDATE reads the
   bytes and range-checks every field without touching the instance, APPLY
   reads them into the fields, and RECORD emits each field's name, offset,
   width and bounds for the tests' rejection sweep. VALIDATE and APPLY walk
   the same list over the same buffer, so once VALIDATE passes, APPLY cannot
   fail (ARCHITECTURE section 7).

   State format 20 writes a u16 ram_length before the work RAM (1 KiB on the
   SG-1000, 2 KiB on the SC-3000, 8 KiB otherwise) and ends the body with a
   64-byte reserved block:
   the three BIOS page registers, one byte each, then 61 zero bytes.

   Every multi-byte value is written one byte at a time, least significant
   first, so the bytes are the same on every platform. The public
   cogmaster_state_size, cogmaster_state_save and cogmaster_state_load
   functions and cogmaster_get_system_ram are thin forwarders over this
   visitor. */
#ifndef COGMASTER_STATE_H
#define COGMASTER_STATE_H

#include <stddef.h>
#include <stdint.h>

#include "internal.h"

/* One field as RECORD reports it: offset from the start of the state, width
   in bytes, the inclusive range VALIDATE accepts, and the field's byte offset
   from the instance base (UINT32_MAX for a header-only byte with no instance
   field). The tests use addr to prove every instance byte is visited or
   reviewed. */
struct cogmaster__state_field {
    const char *name;
    uint32_t offset;
    uint32_t width;
    uint64_t min, max;
    uint32_t addr;
};

/* The size of the instance's state in bytes, or 0 before a successful load.
   Constant from load to unload. */
size_t cogmaster__state_size(const cogmaster *m);

/* Writes the state into buf. ERR_ARGUMENT for NULL, ERR_NO_CONTENT before a
   load, ERR_BUFFER_TOO_SMALL when capacity is below the state size. */
cogmaster_status cogmaster__state_save(const cogmaster *m, void *buf, size_t capacity);

/* Restores a state of exactly cogmaster__state_size bytes. ERR_NO_CONTENT
   before a load; ERR_ARGUMENT for NULL; ERR_STATE_SIZE for a length other
   than the state size; ERR_STATE_VERSION for a format, behaviour, header,
   total-size, profile, ROM CRC-32, boot mode or BIOS CRC-32 mismatch;
   ERR_STATE_CORRUPT for a bad magic, checksum or field. A refused state
   changes nothing. */
cogmaster_status cogmaster__state_load(cogmaster *m, const void *buf, size_t size);

/* cogmaster__state_load with two switches. older also accepts the behaviour
   revisions from COGMASTER_STATE_OLDEST_BEHAVIOUR; apply 0 stops after the
   checks, so it answers what a load would and changes nothing. */
cogmaster_status cogmaster__state_restore(cogmaster *m, const void *buf, size_t size, int older,
                                          int apply);

/* The behaviour revision in a state's header, or 0 when buf is NULL, size is
   below the header or the magic differs. */
uint32_t cogmaster__state_behaviour(const void *buf, size_t size);

/* Writes up to cap field records to out and returns how many fields the
   state has (which may exceed cap); 0 before a load. */
size_t cogmaster__state_record(const cogmaster *m, struct cogmaster__state_field *out, size_t cap);

/* Recomputes the body checksum of a state buffer of size bytes, so a test
   can change one field and still reach the range checks. */
void cogmaster__state_seal(void *buf, size_t size);

enum {
    COGMASTER__SIO_SIZE,
    COGMASTER__SIO_WRITE,
    COGMASTER__SIO_VALIDATE,
    COGMASTER__SIO_APPLY,
    COGMASTER__SIO_RECORD
};

struct cogmaster__sio {
    int mode;
    uint8_t *w;                         /* WRITE cursor */
    const uint8_t *r;                   /* VALIDATE and APPLY cursor */
    size_t n;                           /* SIZE and RECORD: bytes counted so far */
    int bad;                            /* VALIDATE: a range or cross-field rule failed */
    const uint8_t *base;                /* RECORD: the instance base addr is measured from */
    struct cogmaster__state_field *rec; /* RECORD: output, or NULL to only count */
    size_t rec_cap;                     /* RECORD: capacity of rec */
    size_t rec_n;                       /* RECORD: fields seen, which may exceed rec_cap */
    int older;                          /* VALIDATE and APPLY: take older behaviour revisions */
};

/* Moves one field of width bytes, little-endian, bounded to [min, max].
   addr is the field's address in the instance, or NULL for a header-only byte
   that has no instance member; RECORD turns it into the offset from the
   instance base. Returns the field's value: v for SIZE, WRITE and RECORD, the
   decoded value for VALIDATE and APPLY. */
static inline uint64_t cogmaster__sio_field(struct cogmaster__sio *io, const char *name, uint64_t v,
                                            uint32_t width, uint64_t min, uint64_t max,
                                            const void *addr)
{
    switch (io->mode) {
    case COGMASTER__SIO_RECORD:
        if (io->rec != NULL && io->rec_n < io->rec_cap) {
            struct cogmaster__state_field *f = &io->rec[io->rec_n];
            f->name = name;
            f->offset = (uint32_t)io->n;
            f->width = width;
            f->min = min;
            f->max = max;
            f->addr = addr == NULL ? UINT32_MAX : (uint32_t)((const uint8_t *)addr - io->base);
        }
        io->rec_n++;
        io->n += width;
        return v;
    case COGMASTER__SIO_SIZE:
        io->n += width;
        return v;
    case COGMASTER__SIO_WRITE:
        for (uint32_t i = 0; i < width; i++) {
            io->w[i] = (uint8_t)(v >> (8u * i));
        }
        io->w += width;
        return v;
    default:
        v = 0u;
        for (uint32_t i = 0; i < width; i++) {
            v |= (uint64_t)io->r[i] << (8u * i);
        }
        io->r += width;
        if (io->mode == COGMASTER__SIO_VALIDATE && (v < min || v > max)) {
            io->bad = 1;
        }
        return v;
    }
}

/* A cross-field rule: in VALIDATE, a false ok marks the state invalid. */
static inline void cogmaster__sio_check(struct cogmaster__sio *io, int ok)
{
    if (io->mode == COGMASTER__SIO_VALIDATE && !ok) {
        io->bad = 1;
    }
}

static inline uint8_t cogmaster__sio_u8(struct cogmaster__sio *io, const char *name, uint8_t *v,
                                        uint8_t min, uint8_t max)
{
    uint8_t x = (uint8_t)cogmaster__sio_field(io, name, *v, 1u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

static inline uint16_t cogmaster__sio_u16(struct cogmaster__sio *io, const char *name, uint16_t *v,
                                          uint16_t min, uint16_t max)
{
    uint16_t x = (uint16_t)cogmaster__sio_field(io, name, *v, 2u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

/* A run of count little-endian 16-bit elements, one RECORD entry with the
   aggregate width. WRITE stores every element least significant byte first,
   VALIDATE range-checks every element, and APPLY writes every element back.
   No run is ever memcpy'd into or out of the blob: the bytes stay the same on
   every platform. */
static inline void cogmaster__sio_u16_block(struct cogmaster__sio *io, const char *name,
                                            uint16_t *v, size_t count, uint16_t min, uint16_t max)
{
    uint32_t width = (uint32_t)(count * 2u);
    switch (io->mode) {
    case COGMASTER__SIO_RECORD:
        if (io->rec != NULL && io->rec_n < io->rec_cap) {
            struct cogmaster__state_field *f = &io->rec[io->rec_n];
            f->name = name;
            f->offset = (uint32_t)io->n;
            f->width = width;
            f->min = min;
            f->max = max;
            f->addr = (uint32_t)((const uint8_t *)v - io->base);
        }
        io->rec_n++;
        io->n += width;
        return;
    case COGMASTER__SIO_SIZE:
        io->n += width;
        return;
    case COGMASTER__SIO_WRITE:
        for (size_t i = 0u; i < count; i++) {
            io->w[0] = (uint8_t)v[i];
            io->w[1] = (uint8_t)(v[i] >> 8);
            io->w += 2;
        }
        return;
    default:
        for (size_t i = 0u; i < count; i++) {
            uint16_t x = (uint16_t)(io->r[0] | (uint16_t)((uint16_t)io->r[1] << 8));
            io->r += 2;
            if (io->mode == COGMASTER__SIO_VALIDATE && (x < min || x > max)) {
                io->bad = 1;
            }
            if (io->mode == COGMASTER__SIO_APPLY) {
                v[i] = x;
            }
        }
        return;
    }
}

/* A run of count 8-bit bytes as one RECORD entry with the aggregate width.
   WRITE stores every byte, zero-filled when the pointer is NULL; VALIDATE
   range-checks every byte; APPLY writes every byte back. addr follows the
   u16 block: UINT32_MAX for a run with no instance member. */
static inline void cogmaster__sio_u8_block(struct cogmaster__sio *io, const char *name, uint8_t *v,
                                           size_t count, uint8_t min, uint8_t max)
{
    uint32_t width = (uint32_t)count;
    switch (io->mode) {
    case COGMASTER__SIO_RECORD:
        if (io->rec != NULL && io->rec_n < io->rec_cap) {
            struct cogmaster__state_field *f = &io->rec[io->rec_n];
            f->name = name;
            f->offset = (uint32_t)io->n;
            f->width = width;
            f->min = min;
            f->max = max;
            f->addr = v == NULL ? UINT32_MAX : (uint32_t)((const uint8_t *)v - io->base);
        }
        io->rec_n++;
        io->n += width;
        return;
    case COGMASTER__SIO_SIZE:
        io->n += width;
        return;
    case COGMASTER__SIO_WRITE:
        for (size_t i = 0u; i < count; i++) {
            io->w[i] = v == NULL ? 0u : v[i];
        }
        io->w += width;
        return;
    default:
        for (size_t i = 0u; i < count; i++) {
            uint8_t x = io->r[0];
            io->r += 1;
            if (io->mode == COGMASTER__SIO_VALIDATE && (x < min || x > max)) {
                io->bad = 1;
            }
            if (io->mode == COGMASTER__SIO_APPLY && v != NULL) {
                v[i] = x;
            }
        }
        return;
    }
}

static inline uint32_t cogmaster__sio_u32(struct cogmaster__sio *io, const char *name, uint32_t *v,
                                          uint32_t min, uint32_t max)
{
    uint32_t x = (uint32_t)cogmaster__sio_field(io, name, *v, 4u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

static inline uint64_t cogmaster__sio_u64(struct cogmaster__sio *io, const char *name, uint64_t *v,
                                          uint64_t min, uint64_t max)
{
    uint64_t x = cogmaster__sio_field(io, name, *v, 8u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

/* A signed field, for the audio levels and accumulators that go below zero.
   It rides the unsigned machinery with a bias of 2^63: x is stored as
   x + 2^63 modulo 2^64, which keeps the order, so the stored value and its
   bounds compare as unsigned. Written as an exclusive or with the top bit,
   so no signed shift or signed overflow is involved. */
#define COGMASTER__SIO_BIAS (UINT64_C(1) << 63)

static inline uint64_t cogmaster__sio_bias(int64_t x)
{
    return (uint64_t)x ^ COGMASTER__SIO_BIAS;
}

static inline int64_t cogmaster__sio_unbias(uint64_t u)
{
    uint64_t x = u ^ COGMASTER__SIO_BIAS;
    /* Two's complement without an out-of-range conversion: a set top bit is
       the negative value -(~x) - 1. */
    return x <= (uint64_t)INT64_MAX ? (int64_t)x : -(int64_t)(~x) - 1;
}

static inline int64_t cogmaster__sio_i64(struct cogmaster__sio *io, const char *name, int64_t *v,
                                         int64_t min, int64_t max)
{
    int64_t x = cogmaster__sio_unbias(cogmaster__sio_field(io, name, cogmaster__sio_bias(*v), 8u,
                                                           cogmaster__sio_bias(min),
                                                           cogmaster__sio_bias(max), v));
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

/* The same trick at 8, 16 and 32 bits: x is stored as x with its top bit flipped, so zero is
   the top bit set (00 00 00 80 for 32 bits) and the stored value and its bounds compare as
   unsigned in the width. The value returned is the decoded one. */
static inline uint64_t cogmaster__sio_bias_w(int64_t x, uint32_t width)
{
    uint64_t top = UINT64_C(1) << (8u * width - 1u);
    return ((uint64_t)x ^ top) & ((top << 1) - 1u);
}

static inline int64_t cogmaster__sio_unbias_w(uint64_t u, uint32_t width)
{
    uint64_t top = UINT64_C(1) << (8u * width - 1u);
    uint64_t x = u ^ top;
    return x >= top ? (int64_t)x - (int64_t)(top << 1) : (int64_t)x;
}

static inline int64_t cogmaster__sio_signed(struct cogmaster__sio *io, const char *name, int64_t v,
                                            uint32_t width, int64_t min, int64_t max,
                                            const void *addr)
{
    return cogmaster__sio_unbias_w(cogmaster__sio_field(io, name, cogmaster__sio_bias_w(v, width),
                                                        width, cogmaster__sio_bias_w(min, width),
                                                        cogmaster__sio_bias_w(max, width), addr),
                                   width);
}

static inline int32_t cogmaster__sio_i32(struct cogmaster__sio *io, const char *name, int32_t *v,
                                         int32_t min, int32_t max)
{
    int32_t x = (int32_t)cogmaster__sio_signed(io, name, *v, 4u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

static inline int16_t cogmaster__sio_i16(struct cogmaster__sio *io, const char *name, int16_t *v,
                                         int16_t min, int16_t max)
{
    int16_t x = (int16_t)cogmaster__sio_signed(io, name, *v, 2u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

static inline int8_t cogmaster__sio_i8(struct cogmaster__sio *io, const char *name, int8_t *v,
                                       int8_t min, int8_t max)
{
    int8_t x = (int8_t)cogmaster__sio_signed(io, name, *v, 1u, min, max, v);
    if (io->mode == COGMASTER__SIO_APPLY) {
        *v = x;
    }
    return x;
}

#endif /* COGMASTER_STATE_H */
