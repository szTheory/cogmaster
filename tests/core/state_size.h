/* The exact size of a saved state for a fresh test-card instance, in state
   format 20. Measured after the last blob-size change (the three key words of
   each input record); re-derived only if the format changes, never from a
   derived arithmetic value. */
#ifndef COGMASTER_STATE_SIZE_H
#define COGMASTER_STATE_SIZE_H

/* Master System 2: 8 KiB of work RAM. Measured 2026-12-22 from
   build/ci/libcogmaster.a on a fresh test-card instance. */
#define STATE_TESTCARD_SMS2_SIZE 293604u

/* SG-1000: 1 KiB of work RAM. Measured 2026-12-22 from build/ci/libcogmaster.a
   on a fresh test-card instance. */
#define STATE_TESTCARD_SG1000_SIZE 286436u

/* SC-3000: 2 KiB of work RAM, so exactly 1,024 bytes longer than the SG-1000.
   Measured 2026-12-22 from build/ci/libcogmaster.a on a fresh test-card
   instance. */
#define STATE_TESTCARD_SC3000_SIZE 287460u

/* Megacart: the SC-3000 base plus the board's 32 KiB of cartridge RAM.
   Measured 2026-12-23 from build/ci/libcogmaster.a on a fresh 4 MiB Megacart
   instance. */
#define STATE_MEGACART_SIZE 320228u

/* MkII Multicart: the SC-3000 base plus the board's 32 KiB of cartridge RAM.
   The layout is identical to the Megacart's, so the value is the same; measured
   2026-12-24 from build/ci/libcogmaster.a on a fresh 2 MiB Multicart instance. */
#define STATE_MULTICART_SIZE 320228u

/* Card Catcher: the SG-1000 base, because the board maps no RAM and adds no state field.
   Measured 2026-12-24 from build/ci/libcogmaster.a on a fresh 64 KiB Card Catcher
   instance. */
#define STATE_CARDCATCHER_SG1000_SIZE 286436u

/* BASIC Level 3: the machine base plus the board's 32 KiB of cartridge RAM. The same board has
   two sizes, because the base is the machine's work RAM (1 KiB SG-1000, 2 KiB SC-3000).
   Measured 2026-12-24 from build/ci/libcogmaster.a on a fresh 32 KiB BASIC Level 3 instance. */
#define STATE_BASIC3_SC3000_SIZE 320228u
#define STATE_BASIC3_SG1000_SIZE 319204u

/* Music Editor: the SC-3000 base plus the board's 8 KiB window. Measured 2026-12-24 from
   build/ci/libcogmaster.a on a fresh 32 KiB Music Editor instance. */
#define STATE_MUSIC_EDITOR_SC3000_SIZE 295652u

/* Terebi Oekaki: the SG-1000 base, because the board maps no RAM and keeps its one-byte latch in
   mapper.ctrl, which the SG-1000 base already saves. Measured 2026-12-24 from
   build/ci/libcogmaster.a on a fresh 8 KiB Terebi instance. */
#define STATE_TEREBI_SG1000_SIZE 286436u

#endif /* COGMASTER_STATE_SIZE_H */
