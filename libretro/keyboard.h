/* The SK-1100 matrix as a frontend keyboard reports it. One row per key cell: the RETROK_* code
   to poll and the matrix cell the key presses. Only the primary column is mapped, so the
   fallback column's double-mapped keys (a second Shift, Insert, Backslash) are left out and no
   cell carries two host keys. Rows are 0-6 only, so a pressed cell's bit is always below 84.
   Sources: preparation SK1100-KEYBOARD section 5.1 (MAME's PORT_CODE assignments) and
   docs/hardware/keyboard.md. */
#ifndef COGMASTER_LR_KEYBOARD_H
#define COGMASTER_LR_KEYBOARD_H

struct lr_key {
    unsigned row, col;
    unsigned retrok;
};

static const struct lr_key lr_keyboard[] = {
    {0u, 0u, RETROK_1},           {0u, 1u, RETROK_q},        {0u, 2u, RETROK_a},
    {0u, 3u, RETROK_z},           {0u, 4u, RETROK_RALT},     {0u, 5u, RETROK_COMMA},
    {0u, 6u, RETROK_k},           {0u, 7u, RETROK_i},        {0u, 8u, RETROK_8},
    {1u, 0u, RETROK_2},           {1u, 1u, RETROK_w},        {1u, 2u, RETROK_s},
    {1u, 3u, RETROK_x},           {1u, 4u, RETROK_SPACE},    {1u, 5u, RETROK_PERIOD},
    {1u, 6u, RETROK_l},           {1u, 7u, RETROK_o},        {1u, 8u, RETROK_9},
    {2u, 0u, RETROK_3},           {2u, 1u, RETROK_e},        {2u, 2u, RETROK_d},
    {2u, 3u, RETROK_c},           {2u, 4u, RETROK_HOME},     {2u, 5u, RETROK_SLASH},
    {2u, 6u, RETROK_SEMICOLON},   {2u, 7u, RETROK_p},        {2u, 8u, RETROK_0},
    {3u, 0u, RETROK_4},           {3u, 1u, RETROK_r},        {3u, 2u, RETROK_f},
    {3u, 3u, RETROK_v},           {3u, 4u, RETROK_DELETE},   {3u, 5u, RETROK_BACKQUOTE},
    {3u, 6u, RETROK_COLON},       {3u, 7u, RETROK_AT},       {3u, 8u, RETROK_MINUS},
    {4u, 0u, RETROK_5},           {4u, 1u, RETROK_t},        {4u, 2u, RETROK_g},
    {4u, 3u, RETROK_b},           {4u, 5u, RETROK_DOWN},     {4u, 6u, RETROK_RIGHTBRACKET},
    {4u, 7u, RETROK_LEFTBRACKET}, {4u, 8u, RETROK_EQUALS},   {5u, 0u, RETROK_6},
    {5u, 1u, RETROK_y},           {5u, 2u, RETROK_h},        {5u, 3u, RETROK_n},
    {5u, 5u, RETROK_LEFT},        {5u, 6u, RETROK_RETURN},   {5u, 8u, RETROK_BACKSPACE},
    {5u, 11u, RETROK_TAB},        {6u, 0u, RETROK_7},        {6u, 1u, RETROK_u},
    {6u, 2u, RETROK_j},           {6u, 3u, RETROK_m},        {6u, 5u, RETROK_RIGHT},
    {6u, 6u, RETROK_UP},          {6u, 8u, RETROK_ESCAPE},   {6u, 9u, RETROK_LALT},
    {6u, 10u, RETROK_LCTRL},      {6u, 11u, RETROK_LSHIFT},
};

#endif
