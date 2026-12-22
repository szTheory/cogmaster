/* The exact size of a saved state for a fresh test-card instance, in state
   format 19. Measured after the last blob-size change (the u16 ram_length
   before the work RAM and the 64-byte reserved tail); re-derived only if the
   format changes, never from a derived arithmetic value. */
#ifndef COGMASTER_STATE_SIZE_H
#define COGMASTER_STATE_SIZE_H

/* Master System 2: 8 KiB of work RAM. */
#define STATE_TESTCARD_SMS2_SIZE 293576u

/* SG-1000: 1 KiB of work RAM. Measured 2026-12-22 from build/ci/libcogmaster.a
   on a fresh test-card instance. */
#define STATE_TESTCARD_SG1000_SIZE 286408u

/* SC-3000: 2 KiB of work RAM, so exactly 1,024 bytes longer than the SG-1000.
   Measured 2026-12-22 from build/ci/libcogmaster.a on a fresh test-card
   instance. */
#define STATE_TESTCARD_SC3000_SIZE 287432u

#endif /* COGMASTER_STATE_SIZE_H */
