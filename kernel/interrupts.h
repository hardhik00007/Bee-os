#ifndef BEE_INTERRUPTS_H
#define BEE_INTERRUPTS_H
#include <stdint.h>
void interrupts_init(void);
void timer_irq_handler(void);
void keyboard_irq_handler(void);
uint64_t timer_ticks(void);
#endif
