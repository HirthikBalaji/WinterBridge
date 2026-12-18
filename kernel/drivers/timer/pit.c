#include "arch.h"
#include "printk.h"

#define PIT_CHANNEL0_DATA 0x40
#define PIT_COMMAND_PORT  0x43
#define PIT_BASE_FREQ     1193182U

static volatile uint64_t g_pit_ticks = 0;

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

void arch_timer_init(uint32_t frequency_hz) {
    if (frequency_hz == 0) {
        frequency_hz = 100;
    }

    uint32_t divisor = PIT_BASE_FREQ / frequency_hz;
    if (divisor > 65535U) {
        divisor = 65535U;
    } else if (divisor < 1U) {
        divisor = 1U;
    }

    g_pit_ticks = 0;
    /* Channel 0, lobyte/hibyte, mode 2 (rate generator), binary */
    outb(PIT_COMMAND_PORT, 0x34);
    outb(PIT_CHANNEL0_DATA, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0_DATA, (uint8_t)((divisor >> 8) & 0xFF));

    printk_log(WB_LOG_INFO, "Timer (x86_64 PIT): Configured at %u Hz (divisor=%u)\n",
               frequency_hz, divisor);
}

void arch_timer_tick_handler(void) {
    g_pit_ticks++;
}

uint64_t arch_timer_get_ticks(void) {
    return g_pit_ticks;
}
