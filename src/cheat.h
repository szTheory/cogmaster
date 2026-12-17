/* Cheat vocabulary and bounds. Not installed: this header is for the core and
   the in-tree host code, never for an embedder (the public header carries the
   API). The decoder accepts $0000-$DFFF and refuses $E000-$FFFF (the RAM
   mirror and the mapper registers) as a model choice: the format can encode
   those addresses, but the model treats $DFFF as the top of the valid range.
   A Game Genie add refuses $C000-$DFFF at the apply site; a Pro Action
   Replay add is admitted only inside it and written to work RAM once per
   frame, and an X-Terminator add shares that interval and is written when the
   CPU accepts the $0038 interrupt vector. The apply site for a Game Genie code
   is stricter still: only an
   address below $C000 and, on a board that cannot bank, below the image size,
   because work RAM and the SG-1000 RAM window are answered before the mapper
   read the patch would hook, so a code there would be silently inert. The
   decoder never sees a cogmaster instance and touches no global; it is a pure
   function of its arguments. The decode rule itself is described in
   host/decode.h. */
#ifndef COGMASTER_SRC_CHEAT_H
#define COGMASTER_SRC_CHEAT_H

#include <stdint.h>

/* The most codes a single instance holds. The bound is the host's list, not a
   claim about the device's own capacity, which is undocumented. */
#define COGMASTER_CHEAT_MAX 64u

/* The most characters the decoder reads from a code string. The longest
   printed form, six digits in three groups, is 15 characters; the bound is one
   past it so a NUL-terminated string of that form reads its terminator. */
#define COGMASTER_CHEAT_TEXT_MAX 16u

/* The decoder's address bound, inclusive. */
#define COGMASTER_CHEAT_ADDR_MAX 0xDFFFu

/* The apply site's exclusive address bound (the add path also checks the image
   size on a board that cannot bank). Work RAM also starts here, so
   cogmaster__cheat_decode uses it as the work-RAM kinds' lower bound. */
#define COGMASTER_CHEAT_APPLY_MAX 0xC000u

/* The closed reason set. Append-only; 0 is accepted. The decode-side members
   are produced by cogmaster__cheat_decode today; the rest belong to the add
   path and are fixed here so the vocabulary never migrates. */
enum {
    COGMASTER__CHEAT_OK = 0,
    COGMASTER__CHEAT_ERR_BAD_LENGTH,
    COGMASTER__CHEAT_ERR_BAD_DIGIT,
    COGMASTER__CHEAT_ERR_BAD_CLOAK,
    COGMASTER__CHEAT_ERR_ADDRESS,
    COGMASTER__CHEAT_ERR_PRO_ACTION_REPLAY,
    COGMASTER__CHEAT_ERR_TABLE_FULL,
    COGMASTER__CHEAT_ERR_PROFILE_REFUSED,
    COGMASTER__CHEAT_ERR_NO_CONTENT,
    COGMASTER__CHEAT_ERR_BAD_PREFIX,
    /* A public-path argument refusal (an unknown kind, or a Pro Action Replay
       compare) with no decoder producer, so it has no token in the table. */
    COGMASTER__CHEAT_ERR_ARGUMENT
};

/* The kind of a stored code. Game Genie is a read substitution and is zero, the
   default of every input field. Pro Action Replay and X-Terminator are both
   work-RAM writes and differ only in the moment the write runs: once per frame,
   or when the CPU accepts the $0038 interrupt vector. The first two values
   match the public COGMASTER_CHEAT_KIND_* constants; the third stays internal
   until its public constant is published. */
enum {
    COGMASTER__CHEAT_KIND_GAME_GENIE = 0,
    COGMASTER__CHEAT_KIND_PRO_ACTION_REPLAY = 1,
    COGMASTER__CHEAT_KIND_X_TERMINATOR = 2
};

/* A decoded code: the address to match or write, the byte to substitute or
   write, the optional compare byte a Game Genie substitution is gated on, and
   the kind. The trailing kind lives in the struct's existing tail padding, so
   the size stays six bytes and every positional initialiser keeps its meaning. */
struct cogmaster__cheat_code {
    uint16_t address;
    uint8_t data, compare, has_compare, kind;
};

#endif /* COGMASTER_SRC_CHEAT_H */
