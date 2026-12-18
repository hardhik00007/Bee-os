#include <stdint.h>
#include <stddef.h>
#include <limine.h>
#include "console.h"
#include "kstring.h"

/* Compact 5x7 bitmap glyphs. Lowercase input is intentionally folded to uppercase. */
static const char glyph_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .:-/_>?!=+()@,$[]<|;\"#*";
static const uint8_t glyphs[][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14},
    {0,0,0,0,0,0,0}, {0,0,0,0,0,4,4},
    {0,4,4,0,4,4,0}, {0,0,0,31,0,0,0},
    {1,2,2,4,8,8,16}, {0,0,0,0,0,0,31},
    {16,8,4,2,4,8,16}, {14,17,1,2,4,0,4},
    {4,4,4,4,4,0,4}, {0,31,0,31,0,0,0},
    {0,4,4,31,4,4,0}, {2,4,8,8,8,4,2},
    {8,4,2,2,2,4,8}, {14,17,23,21,23,16,14},
    {0,0,0,0,0,4,8},
    {4,15,20,14,5,30,4},
    {14,8,8,8,8,8,14},
    {14,2,2,2,2,2,14},
    {2,4,8,16,8,4,2},
    {4,4,4,4,4,4,4},
    {0,4,4,0,4,4,8},
    {10,10,0,0,0,0,0},
    {10,31,10,10,31,10,0},
    {0,17,10,31,10,17,0}
};

static struct limine_framebuffer *screen;
static uint64_t cursor_x, cursor_y;
static uint32_t bg_color, fg_color, muted_color, accent_color, error_color;
static const uint64_t margin_x = 22;
static const uint64_t margin_y = 20;
static const uint64_t cell_w = 8;
static const uint64_t cell_h = 10;

static uint32_t pack_rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << screen->red_mask_shift) |
           ((uint32_t)g << screen->green_mask_shift) |
           ((uint32_t)b << screen->blue_mask_shift);
}

static void pixel(uint64_t x, uint64_t y, uint32_t color) {
    if (!screen || x >= screen->width || y >= screen->height) return;
    volatile uint32_t *row = (volatile uint32_t *)((uintptr_t)screen->address + y * screen->pitch);
    row[x] = color;
}

static void fill(uint64_t x, uint64_t y, uint64_t w, uint64_t h, uint32_t color) {
    if (!screen || x >= screen->width || y >= screen->height) return;
    if (w > screen->width - x) w = screen->width - x;
    if (h > screen->height - y) h = screen->height - y;
    for (uint64_t yy = 0; yy < h; ++yy) {
        volatile uint32_t *row = (volatile uint32_t *)((uintptr_t)screen->address + (y + yy) * screen->pitch);
        for (uint64_t xx = 0; xx < w; ++xx) row[x + xx] = color;
    }
}

static int glyph_index(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (int i = 0; glyph_chars[i]; ++i) if (glyph_chars[i] == c) return i;
    return 43; /* question mark */
}

static void draw_glyph(uint64_t x, uint64_t y, char c, uint32_t color) {
    const uint8_t *rows = glyphs[glyph_index(c)];
    for (uint32_t ry = 0; ry < 7; ++ry)
        for (uint32_t rx = 0; rx < 5; ++rx)
            if (rows[ry] & (1u << (4u - rx))) pixel(x + rx, y + ry, color);
}

static void scroll(void) {
    uint64_t usable_h = screen->height - margin_y - 12;
    for (uint64_t y = margin_y + 2; y + cell_h < usable_h; ++y) {
        volatile uint32_t *dst = (volatile uint32_t *)((uintptr_t)screen->address + y * screen->pitch);
        volatile uint32_t *src = (volatile uint32_t *)((uintptr_t)screen->address + (y + cell_h) * screen->pitch);
        for (uint64_t x = 0; x < screen->width; ++x) dst[x] = src[x];
    }
    fill(0, usable_h - cell_h + 2, screen->width, cell_h, bg_color);
    cursor_y = usable_h - cell_h + 2;
}

void console_init(struct limine_framebuffer *fb) {
    screen = fb;
    bg_color = pack_rgb(18, 19, 21);
    fg_color = pack_rgb(224, 224, 220);
    muted_color = pack_rgb(142, 145, 149);
    accent_color = pack_rgb(190, 163, 112);
    error_color = pack_rgb(194, 116, 108);
    cursor_x = margin_x;
    cursor_y = margin_y + 42;
    fill(0, 0, screen->width, screen->height, bg_color);
    draw_glyph(margin_x, margin_y, 'B', fg_color);
    draw_glyph(margin_x + 8, margin_y, 'E', fg_color);
    draw_glyph(margin_x + 16, margin_y, 'E', fg_color);
    draw_glyph(margin_x + 32, margin_y, 'O', muted_color);
    draw_glyph(margin_x + 40, margin_y, 'S', muted_color);
    fill(margin_x, margin_y + 18, screen->width - margin_x * 2, 1, pack_rgb(57, 58, 60));
}

void console_clear(void) {
    fill(0, 0, screen->width, screen->height, bg_color);
    cursor_x = margin_x;
    cursor_y = margin_y + 24;
}

void console_putc_color(char c, unsigned color_kind) {
    uint32_t color = fg_color;
    if (color_kind == COLOR_MUTED) color = muted_color;
    else if (color_kind == COLOR_ACCENT) color = accent_color;
    else if (color_kind == COLOR_ERROR) color = error_color;
    if (!screen) return;
    if (c == '\r') { cursor_x = margin_x; return; }
    if (c == '\n') {
        cursor_x = margin_x;
        cursor_y += cell_h;
        if (cursor_y + cell_h >= screen->height - 8) scroll();
        return;
    }
    if (c == '\b') {
        if (cursor_x >= margin_x + cell_w) cursor_x -= cell_w;
        fill(cursor_x, cursor_y - 1, cell_w, cell_h, bg_color);
        return;
    }
    if (c == '\t') { for (int i = 0; i < 4; ++i) console_putc_color(' ', color_kind); return; }
    if (cursor_x + cell_w >= screen->width - margin_x) {
        cursor_x = margin_x;
        cursor_y += cell_h;
    }
    if (cursor_y + cell_h >= screen->height - 8) scroll();
    fill(cursor_x, cursor_y - 1, cell_w, cell_h, bg_color);
    draw_glyph(cursor_x, cursor_y, c, color);
    cursor_x += cell_w;
}

void console_putc(char c) { console_putc_color(c, COLOR_DEFAULT); }
void console_write(const char *text) { if (text) while (*text) console_putc(*text++); }
void console_write_color(const char *text, unsigned color) { if (text) while (*text) console_putc_color(*text++, color); }
void console_write_u64(uint64_t value) { char buffer[24]; ku64toa(value, buffer, 10); console_write(buffer); }
uint64_t console_columns(void) { return screen ? (screen->width - margin_x * 2) / cell_w : 0; }
uint64_t console_rows(void) { return screen ? (screen->height - margin_y * 2) / cell_h : 0; }

void console_get_cursor(uint64_t *column, uint64_t *row) {
    if (column) *column = cursor_x >= margin_x ? (cursor_x - margin_x) / cell_w : 0;
    if (row) *row = cursor_y >= margin_y ? (cursor_y - margin_y) / cell_h : 0;
}

void console_set_cursor(uint64_t column, uint64_t row) {
    if (!screen) return;
    uint64_t max_columns = console_columns();
    uint64_t max_rows = console_rows();
    if (column > max_columns) column = max_columns;
    if (row >= max_rows) row = max_rows ? max_rows - 1 : 0;
    cursor_x = margin_x + column * cell_w;
    cursor_y = margin_y + row * cell_h;
}

void console_clear_to_eol(void) {
    if (!screen || cursor_x >= screen->width - margin_x) return;
    uint64_t width = screen->width - margin_x - cursor_x;
    fill(cursor_x, cursor_y > 0 ? cursor_y - 1 : 0, width, cell_h, bg_color);
}

_Static_assert(sizeof(glyphs) / sizeof(glyphs[0]) == sizeof(glyph_chars) - 1,
               "bitmap font character and glyph counts must match");
