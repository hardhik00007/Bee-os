#ifndef BEE_KEYBOARD_H
#define BEE_KEYBOARD_H

#include <stdint.h>

#define KEY_UP     0x100u
#define KEY_DOWN   0x101u
#define KEY_LEFT   0x102u
#define KEY_RIGHT  0x103u
#define KEY_HOME   0x104u
#define KEY_END    0x105u
#define KEY_DELETE 0x106u

void keyboard_init(void);
void keyboard_handle_scancode(unsigned char scancode);
int keyboard_getkey(uint16_t *out);
int keyboard_getchar(char *out);

#endif
