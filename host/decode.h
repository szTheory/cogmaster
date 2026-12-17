/* Host cheat decoder, outside the core's determinism boundary: nothing here is
   hashed or saved. The adapter and the runner decode a typed code with it. This
   is the one host header that includes a core-internal header (../src/cheat.h)
   on purpose, so those two callers get the closed reason vocabulary and the
   bounds without reaching into src/ themselves. */
#ifndef COGMASTER_HOST_DECODE_H
#define COGMASTER_HOST_DECODE_H

#include <stdint.h>

#include "../src/cheat.h"

/* Provenance for the X-Terminator arm. The form is "xt:" (case-insensitive,
   three characters) followed by the same eight hex digits a Pro Action Replay
   code uses, read PP DD LL HH: the first pair is ignored, DD is the data byte,
   and LL HH is the work-RAM address stored little-endian. The SMS Power forum
   states the conversion in post 18074 - a PAR code 00ABCDEF converts to
   00EFCDAB, the last three byte pairs reversed - and that the first byte does
   nothing. The same thread's worked pair, post 18246, is PAR 00D24009 -> XT
   000940D2. Computed from the two rules, 00C123C4 is valid in both and names
   different patches: PAR $C123/$C4 and XT $C423/$C1. That is why the kind is
   explicit and a bare eight-digit string stays Pro Action Replay. The
   published vector 000940D2 decodes to $D240/$09, and its PAR spelling
   00D24009 decodes to the same $D240/$09. Two documented codes carry a
   non-zero first pair, 06062ACB -> $CB2A/$06 and 043F60C7 -> $C760/$3F
   (vendor manual p.7); the documented worked set is 06 and 04, so no 05
   vector is invented or required. The vendor manual's 37-code list and its
   scans are a copyrighted compilation and are not reproduced here, and a
   community disassembly of the device's cartridge was not opened and none of
   its text is used. */

/* Decodes a Game Gear Game Genie, Pro Action Replay or X-Terminator code into *out and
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

   An X-Terminator code is written "xt:" (case-insensitive) followed by eight
   digits, PP DD LL HH: the first pair is ignored, DD is the data byte, and
   LL HH is the work-RAM address stored little-endian. The kind is
   COGMASTER__CHEAT_KIND_X_TERMINATOR and no compare is carried; an address
   outside $C000-$DFFF is refused, and a prefixed form of any other length is a
   length refusal. A bare eight-digit string stays Pro Action Replay. The
   prefix is detected before the digit scan and selects the rule; it is not
   itself a gate, so a malformed prefixed code reports its digit, length or
   address reason.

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
