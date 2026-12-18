#include <stdio.h>
#include <stdint.h>
#include "keyboard.h"

static int check(int condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 0;
    }
    printf("PASS: %s\n", message);
    return 1;
}

static int expect_key(uint16_t expected, const char *message) {
    uint16_t actual = 0;
    return check(keyboard_getkey(&actual) && actual == expected, message);
}

int main(void) {
    int ok = 1;
    keyboard_init();

    keyboard_handle_scancode(0x1E); /* a */
    ok &= expect_key('a', "ordinary key produces lowercase character");

    keyboard_handle_scancode(0x2A); /* left shift down */
    keyboard_handle_scancode(0x1E);
    keyboard_handle_scancode(0xAA); /* left shift up */
    ok &= expect_key('A', "shift produces uppercase character");

    keyboard_handle_scancode(0x3A); /* caps lock */
    keyboard_handle_scancode(0x1E);
    ok &= expect_key('A', "caps lock produces uppercase character");

    keyboard_handle_scancode(0x2A);
    keyboard_handle_scancode(0x1E);
    keyboard_handle_scancode(0xAA);
    ok &= expect_key('a', "shift and caps lock cancel for letters");

    keyboard_handle_scancode(0xE0);
    keyboard_handle_scancode(0x48);
    ok &= expect_key(KEY_UP, "extended up-arrow scan code is recognised");
    keyboard_handle_scancode(0xE0);
    keyboard_handle_scancode(0x4B);
    ok &= expect_key(KEY_LEFT, "extended left-arrow scan code is recognised");
    keyboard_handle_scancode(0xE0);
    keyboard_handle_scancode(0x53);
    ok &= expect_key(KEY_DELETE, "extended delete scan code is recognised");

    if (!ok) return 1;
    puts("All keyboard translation tests passed.");
    return 0;
}
