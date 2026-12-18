#include "arch.h"

/* QEMU AArch64 'virt' machine PL011 UART0 base address */
#define PL011_BASE 0x09000000ULL

#define PL011_DR   (*(volatile uint32_t *)(PL011_BASE + 0x00))
#define PL011_FR   (*(volatile uint32_t *)(PL011_BASE + 0x18))
#define PL011_IBRD (*(volatile uint32_t *)(PL011_BASE + 0x24))
#define PL011_FBRD (*(volatile uint32_t *)(PL011_BASE + 0x28))
#define PL011_LCRH (*(volatile uint32_t *)(PL011_BASE + 0x2C))
#define PL011_CR   (*(volatile uint32_t *)(PL011_BASE + 0x30))
#define PL011_IMSC (*(volatile uint32_t *)(PL011_BASE + 0x38))

#define PL011_FR_TXFF (1U << 5)

void arch_serial_init(void) {
    /* Disable UART before configuration */
    PL011_CR = 0x0;
    /* Mask all interrupts */
    PL011_IMSC = 0x0;
    /* 115200 baud with 24 MHz reference clock (QEMU virt) */
    PL011_IBRD = 13;
    PL011_FBRD = 1;
    /* 8N1, enable FIFOs */
    PL011_LCRH = (3U << 5) | (1U << 4);
    /* Enable UART, TX, and RX */
    PL011_CR = (1U << 0) | (1U << 8) | (1U << 9);
}

void arch_serial_putc(char c) {
    if (c == '\n') {
        arch_serial_putc('\r');
    }
    while ((PL011_FR & PL011_FR_TXFF) != 0) {
        __asm__ volatile ("nop");
    }
    PL011_DR = (uint32_t)(uint8_t)c;
}

void arch_serial_puts(const char *s) {
    if (!s) {
        return;
    }
    while (*s != '\0') {
        arch_serial_putc(*s++);
    }
}
