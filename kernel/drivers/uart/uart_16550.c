#include "arch.h"

#define COM1_PORT 0x3F8

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

void arch_serial_init(void) {
    outb(COM1_PORT + 1, 0x00); /* Disable all interrupts */
    outb(COM1_PORT + 3, 0x80); /* Enable DLAB (set baud rate divisor) */
    outb(COM1_PORT + 0, 0x03); /* 38400 baud (divisor = 3) low byte */
    outb(COM1_PORT + 1, 0x00); /* high byte */
    outb(COM1_PORT + 3, 0x03); /* 8 bits, no parity, one stop bit */
    outb(COM1_PORT + 2, 0xC7); /* Enable FIFO, clear them, with 14-byte threshold */
    outb(COM1_PORT + 4, 0x0B); /* IRQs enabled, RTS/DSR set */
}

static bool serial_transmit_empty(void) {
    return (inb(COM1_PORT + 5) & 0x20) != 0;
}

void arch_serial_putc(char c) {
    if (c == '\n') {
        arch_serial_putc('\r');
    }
    while (!serial_transmit_empty()) {
        __asm__ volatile ("pause");
    }
    outb(COM1_PORT, (uint8_t)c);
}

void arch_serial_puts(const char *s) {
    if (!s) {
        return;
    }
    while (*s != '\0') {
        arch_serial_putc(*s++);
    }
}
