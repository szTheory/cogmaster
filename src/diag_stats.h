#ifndef COGMASTER_DIAG_STATS_H
#define COGMASTER_DIAG_STATS_H

/* Private diagnosis accessors for the runner. They read values the public API does not expose,
   so this header includes only the public type and never the instance's layout. */

#include <stdint.h>

#include "cogmaster.h"

uint32_t cogmaster__open_bus_reads(const cogmaster *m);
uint32_t cogmaster__unmapped_writes(const cogmaster *m);
uint32_t cogmaster__vdp_mode_nibble(const cogmaster *m);
uint32_t cogmaster__vdp_display_on(const cogmaster *m);

#endif /* COGMASTER_DIAG_STATS_H */
