#include <stdint.h>
#include "interrupts.h"
#include "keyboard.h"

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
} __attribute__((packed));

struct idt_register {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_entry idt[256];
static volatile uint64_t ticks;
extern void irq0_stub(void);
extern void irq1_stub(void);
extern void *exception_stub_table[32];

static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}
static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void idt_set_gate(uint8_t vector, void (*handler)(void), uint16_t selector) {
    uint64_t address = (uint64_t)(uintptr_t)handler;
    idt[vector].offset_low = (uint16_t)(address & 0xFFFF);
    idt[vector].selector = selector;
    idt[vector].ist = 0;
    idt[vector].attributes = 0x8E;
    idt[vector].offset_middle = (uint16_t)((address >> 16) & 0xFFFF);
    idt[vector].offset_high = (uint32_t)(address >> 32);
    idt[vector].reserved = 0;
}

static void io_wait(void) { outb(0x80, 0); }

static void pic_remap(void) {
    outb(0x20, 0x11); io_wait(); outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); outb(0xA1, 0x28); io_wait();
    outb(0x21, 0x04); io_wait(); outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait(); outb(0xA1, 0x01); io_wait();
    outb(0x21, 0xFC); /* Unmask IRQ0 (timer) and IRQ1 (keyboard). */
    outb(0xA1, 0xFF);
}

static void pit_init(uint32_t frequency) {
    if (frequency < 19) frequency = 19;
    if (frequency > 1000) frequency = 1000;
    uint16_t divisor = (uint16_t)(1193182 / frequency);
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)(divisor >> 8));
}

void interrupts_init(void) {
    __asm__ volatile ("cli");
    for (unsigned i = 0; i < 256; ++i) {
        idt[i].offset_low = 0; idt[i].selector = 0; idt[i].ist = 0;
        idt[i].attributes = 0; idt[i].offset_middle = 0;
        idt[i].offset_high = 0; idt[i].reserved = 0;
    }
    uint16_t cs;
    __asm__ volatile ("mov %%cs, %0" : "=r"(cs));
    for (unsigned i = 0; i < 32; ++i)
        idt_set_gate((uint8_t)i, (void (*)(void))exception_stub_table[i], cs);
    idt_set_gate(32, irq0_stub, cs);
    idt_set_gate(33, irq1_stub, cs);
    struct idt_register idtr = { (uint16_t)(sizeof(idt) - 1), (uint64_t)(uintptr_t)idt };
    __asm__ volatile ("lidt %0" : : "m"(idtr));
    pic_remap();
    pit_init(100);
    keyboard_init();
    ticks = 0;
    __asm__ volatile ("sti");
}

void timer_irq_handler(void) {
    ++ticks;
    outb(0x20, 0x20);
}

void keyboard_irq_handler(void) {
    keyboard_handle_scancode(inb(0x60));
    outb(0x20, 0x20);
}

uint64_t timer_ticks(void) { return ticks; }

__attribute__((noreturn))
void exception_handler(uint64_t vector, uint64_t error_code) {
    extern void serial_write(const char *text);
    extern void console_write(const char *text);
    extern void console_write_u64(uint64_t value);
    extern void console_write_color(const char *text, unsigned color);
    serial_write("BEE OS CPU exception, vector ");
    char digits[24];
    extern void ku64toa(uint64_t value, char *out, unsigned base);
    ku64toa(vector, digits, 10); serial_write(digits);
    serial_write("; error code "); ku64toa(error_code, digits, 16); serial_write(digits); serial_write("\r\n");
    console_write_color("\nCPU exception: ", 3);
    console_write_u64(vector);
    console_write("  error code: ");
    console_write_u64(error_code);
    console_write("\nThe kernel has halted. Check the serial log.\n");
    for (;;) __asm__ volatile ("cli; hlt");
}
