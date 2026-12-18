#ifndef BEE_SERIAL_H
#define BEE_SERIAL_H
void serial_init(void);
void serial_write(const char *text);
void serial_putc(char c);
#endif
