/* Host cheat decoder, outside the core's determinism boundary: nothing here is
   hashed or saved. The adapter and the runner decode a typed code with it. This
   is the one host header that includes a core-internal header (../src/cheat.h)
   on purpose, so those two callers get the closed reason vocabulary and the
   bounds without reaching into src/ themselves. */
#ifndef COGMASTER_HOST_DECODE_H
#define COGMASTER_HOST_DECODE_H

#include <stdint.h>

#include "../src/cheat.h"

/* Decodes a Game Gear Game Genie or Pro Action Replay code into *out and
   returns COGMASTER__CHEAT_OK, or returns the reason it was refused.

   At most COGMASTER_CHEAT_TEXT_MAX characters are read; '-' and ' ' are the
   only cosmetic characters and are skipped; hex is case-insensitive. The gates
   run in one fixed order: text bound, digit, too-many, length, prefix, cloak,
   address.

   Six and nine digits keep the Game Genie rule. Six decode data and address
   with no compare. Nine also take a cloak from the seventh and eighth digits:
   0x8 turns the compare on, with the reference byte formed from the seventh and
   ninth digits, 0x0 carries no compare, and any other value is refused.

   Eight digits decode as a Pro Action Replay code: the first two digits must be
   zero, the next four are a work-RAM address in $C000-$DFFF, and the last two
   are the data byte. The kind is COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY and no
   compare is carried; anything outside that address range is refused.

   The out struct is written exactly once, on success; a refusal leaves it
   byte-identical to what the caller passed. On success every byte of it is
   determined, padding included, so two decodes of the same text compare equal
   byte for byte and the struct can be hashed or serialized. A NULL text or NULL
   out returns COGMASTER__CHEAT_ERR_NO_CONTENT and writes nothing; the empty
   string returns COGMASTER__CHEAT_ERR_BAD_LENGTH. */
uint32_t cogmaster__cheat_decode(const char *text, struct cogmaster__cheat_code *out);

/* The stable token for a reason: lowercase snake_case, NULL for a value
   outside the closed set. The token, not the enum, is what a host script
   matches. */
const char *cogmaster__cheat_token(uint32_t reason);

#endif /* COGMASTER_HOST_DECODE_H */
