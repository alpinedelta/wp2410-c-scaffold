#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>

/*
 * Poll the Brother WP-2450DS 9x8 keyboard matrix once.
 * Returns an ASCII character (or 0 if no new keydown event occurred).
 */
char kbd_poll(void);

/*
 * Block until a key is pressed and return its ASCII character.
 */
char kbd_getc(void);

#endif /* KEYBOARD_H */
