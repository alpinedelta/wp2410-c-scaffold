/*
 * Brother WP-2450DS keyboard matrix scanner and keymap.
 * Matrix layout and scancode table derived from davidgiven/cpmish
 * (arch/brother/wp2450/keyboard.z80 and utils/mkkeytab.c, BSD 2-clause license).
 */

#include "keyboard.h"
#include "wp2410.h"

#define MOD_SHIFT 0x01
#define MOD_CTRL  0x02
#define MOD_CAPS  0x04

#define SCANCODE_CTRL   0x30
#define SCANCODE_SHIFT  0x38
#define SCANCODE_CODE   0x43
#define NO_EVENT        0xFF

static uint8_t kb_bitmap[9];
static uint8_t kb_modifiers;

static const uint8_t kb_normal[72] = {
    0,   'm', ',', 0,   'o', '0', '-', 'p', /* 0x00..0x07 */
    12,  'b', 'n', 0,   'u', 'j', '9', 'i', /* 0x08..0x0F */
    0,   'g', 'v', 0,   'h', '7', '8', 'y', /* 0x10..0x17 */
    11,  'c', 'f', 0,   't', '6', '5', 'r', /* 0x18..0x1F */
    '\t','d', 'x', 0,   'e', '3', '4', 'w', /* 0x20..0x27 */
    0,   '.', '/','\'', 'k', 'l', '=', 0,   /* 0x28..0x2F */
    0,   'a', 's', 0,   'z', '2', '1', 'q', /* 0x30..0x37 */
    0,   0,   0,   ' ', 127, '\b', 0,  '\r',/* 0x38..0x3F */
    0,   '\b','\n', 0,  '[', ';', 0,   ']'  /* 0x40..0x47 */
};

static const uint8_t kb_shifted[72] = {
    0,   'M', '<', 0,   'O', ')', '_', 'P', /* 0x00..0x07 */
    12,  'B', 'N', 0,   'U', 'J', '(', 'I', /* 0x08..0x0F */
    0,   'G', 'V', 0,   'H', '&', '*', 'Y', /* 0x10..0x17 */
    11,  'C', 'F', 0,   'T', '^', '%', 'R', /* 0x18..0x1F */
    '\t','D', 'X', 0,   'E', '#', '$', 'W', /* 0x20..0x27 */
    0,   '>', '?', '@', 'K', 'L', '+', 0,   /* 0x28..0x2F */
    0,   'A', 'S', 0,   'Z', '"', '!', 'Q', /* 0x30..0x37 */
    0,   0,   0,   ' ', 127, '\b', 0,  '\r',/* 0x38..0x3F */
    0,   '\b','\n', 0,  '{', ':', 0,   '}'  /* 0x40..0x47 */
};

static uint8_t kbd_scan_raw(void)
{
    uint8_t row;

    for (row = 0; row < 9; row++) {
        volatile uint8_t settle;
        uint8_t state;
        uint8_t changed;
        uint8_t bit;
        uint8_t mask;

        PORT_KB = row;

        /* Hardware settling delay (~130-200 T-states, matching cpmish) */
        for (settle = 0; settle < 4; settle++) {
        }

        /* Keys are active-low; invert so 1 = pressed */
        state = (uint8_t)~PORT_KB;
        changed = state ^ kb_bitmap[row];
        if (!changed) {
            continue;
        }

        mask = 1;
        for (bit = 0; bit < 8; bit++) {
            if (changed & mask) {
                uint8_t keyup = (kb_bitmap[row] & mask) ? 0x80 : 0x00;
                kb_bitmap[row] ^= mask;
                return (uint8_t)((row << 3) | bit | keyup);
            }
            mask <<= 1;
        }
    }

    return NO_EVENT;
}

char kbd_poll(void)
{
    uint8_t raw = kbd_scan_raw();
    uint8_t code;
    uint8_t keyup;
    uint8_t ch;

    if (raw == NO_EVENT) {
        return 0;
    }

    code = raw & 0x7F;
    keyup = raw & 0x80;

    if (code == SCANCODE_SHIFT) {
        if (keyup) {
            kb_modifiers &= (uint8_t)~MOD_SHIFT;
        } else {
            kb_modifiers |= MOD_SHIFT;
        }
        return 0;
    }

    if (code == SCANCODE_CTRL) {
        if (keyup) {
            kb_modifiers &= (uint8_t)~MOD_CTRL;
        } else {
            kb_modifiers |= MOD_CTRL;
        }
        return 0;
    }

    if (keyup) {
        return 0;
    }

    if (code == SCANCODE_CODE) {
        kb_modifiers ^= MOD_CAPS;
        return 0;
    }

    if (code >= 72) {
        return 0;
    }

    ch = (kb_modifiers & MOD_SHIFT) ? kb_shifted[code] : kb_normal[code];
    if (!ch) {
        return 0;
    }

    if (kb_modifiers & MOD_CTRL) {
        ch &= 0x1F;
    } else if (kb_modifiers & MOD_CAPS) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
            ch ^= 0x20;
        }
    }

    return (char)ch;
}

char kbd_getc(void)
{
    char c;
    while ((c = kbd_poll()) == 0) {
    }
    return c;
}
