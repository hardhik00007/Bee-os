#ifndef BEE_CONSOLE_H
#define BEE_CONSOLE_H
#include <stdint.h>
#include <limine.h>
#define COLOR_DEFAULT 0
#define COLOR_MUTED   1
#define COLOR_ACCENT  2
#define COLOR_ERROR   3
void console_init(struct limine_framebuffer *fb);
void console_clear(void);
void console_putc(char c);
void console_putc_color(char c, unsigned color);
void console_write(const char *text);
void console_write_color(const char *text, unsigned color);
void console_write_u64(uint64_t value);
uint64_t console_columns(void);
uint64_t console_rows(void);
void console_get_cursor(uint64_t *column, uint64_t *row);
void console_set_cursor(uint64_t column, uint64_t row);
void console_clear_to_eol(void);
#endif
