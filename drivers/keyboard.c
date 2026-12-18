#include <stdint.h>
#include "keyboard.h"

#define QUEUE_SIZE 128
static volatile uint16_t queue[QUEUE_SIZE];
static volatile uint32_t head;
static volatile uint32_t tail;
static int shift_down;
static int caps_lock;
static int extended;

static const char keymap[128] = {
    [0x02]='1',[0x03]='2',[0x04]='3',[0x05]='4',[0x06]='5',
    [0x07]='6',[0x08]='7',[0x09]='8',[0x0A]='9',[0x0B]='0',
    [0x0C]='-',[0x0D]='=',[0x0E]='\b',[0x0F]='\t',
    [0x10]='q',[0x11]='w',[0x12]='e',[0x13]='r',[0x14]='t',
    [0x15]='y',[0x16]='u',[0x17]='i',[0x18]='o',[0x19]='p',
    [0x1A]='[',[0x1B]=']',[0x1C]='\n',
    [0x1E]='a',[0x1F]='s',[0x20]='d',[0x21]='f',[0x22]='g',
    [0x23]='h',[0x24]='j',[0x25]='k',[0x26]='l',
    [0x27]=';',[0x28]='\'',[0x29]='`',[0x2B]='\\',
    [0x2C]='z',[0x2D]='x',[0x2E]='c',[0x2F]='v',[0x30]='b',
    [0x31]='n',[0x32]='m',[0x33]=',',[0x34]='.',[0x35]='/',
    [0x39]=' '
};

static const char shiftmap[128] = {
    [0x02]='!',[0x03]='@',[0x04]='#',[0x05]='$',[0x06]='%',
    [0x07]='^',[0x08]='&',[0x09]='*',[0x0A]='(',[0x0B]=')',
    [0x0C]='_',[0x0D]='+',[0x0E]='\b',[0x0F]='\t',
    [0x10]='Q',[0x11]='W',[0x12]='E',[0x13]='R',[0x14]='T',
    [0x15]='Y',[0x16]='U',[0x17]='I',[0x18]='O',[0x19]='P',
    [0x1A]='{',[0x1B]='}',[0x1C]='\n',
    [0x1E]='A',[0x1F]='S',[0x20]='D',[0x21]='F',[0x22]='G',
    [0x23]='H',[0x24]='J',[0x25]='K',[0x26]='L',
    [0x27]=':',[0x28]='"',[0x29]='~',[0x2B]='|',
    [0x2C]='Z',[0x2D]='X',[0x2E]='C',[0x2F]='V',[0x30]='B',
    [0x31]='N',[0x32]='M',[0x33]='<',[0x34]='>',[0x35]='?',
    [0x39]=' '
};

void keyboard_init(void) {
    head = tail = 0;
    shift_down = caps_lock = extended = 0;
}

static void enqueue(uint16_t key) {
    uint32_t next = (head + 1) % QUEUE_SIZE;
    if (next == tail) return;
    queue[head] = key;
    head = next;
}

void keyboard_handle_scancode(unsigned char code) {
    if (code == 0xE0) {
        extended = 1;
        return;
    }

    if (extended) {
        extended = 0;
        if (code & 0x80) return;
        switch (code) {
            case 0x48: enqueue(KEY_UP); return;
            case 0x50: enqueue(KEY_DOWN); return;
            case 0x4B: enqueue(KEY_LEFT); return;
            case 0x4D: enqueue(KEY_RIGHT); return;
            case 0x47: enqueue(KEY_HOME); return;
            case 0x4F: enqueue(KEY_END); return;
            case 0x53: enqueue(KEY_DELETE); return;
            default: return;
        }
    }

    if (code == 0x2A || code == 0x36) { shift_down = 1; return; }
    if (code == 0xAA || code == 0xB6) { shift_down = 0; return; }
    if (code & 0x80) return;
    if (code == 0x3A) { caps_lock = !caps_lock; return; }
    if (code >= sizeof(keymap)) return;

    char c = shift_down ? shiftmap[code] : keymap[code];
    if (!c) return;
    if (c >= 'a' && c <= 'z' && caps_lock) c = (char)(c - 'a' + 'A');
    else if (c >= 'A' && c <= 'Z' && caps_lock && shift_down) c = (char)(c - 'A' + 'a');
    enqueue((uint8_t)c);
}

int keyboard_getkey(uint16_t *out) {
    if (!out || tail == head) return 0;
    *out = queue[tail];
    tail = (tail + 1) % QUEUE_SIZE;
    return 1;
}

int keyboard_getchar(char *out) {
    uint16_t key;
    if (!out || !keyboard_getkey(&key) || key > 0xFF) return 0;
    *out = (char)key;
    return 1;
}
