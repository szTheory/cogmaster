/* The exact size of a saved state for a fresh test-card Master System 2, in
   state format 19. Measured after the last blob-size change (the u16 ram_length
   before the work RAM and the 64-byte reserved tail); re-derived only if the
   format changes, never from a derived arithmetic value. */
#ifndef COGMASTER_STATE_SIZE_H
#define COGMASTER_STATE_SIZE_H

#define STATE_TESTCARD_SMS2_SIZE 293576u

#endif /* COGMASTER_STATE_SIZE_H */
