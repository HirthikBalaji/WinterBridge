#include "arch.h"
#include "printk.h"

static volatile uint64_t g_arm_ticks = 0;
static uint64_t g_timer_interval = 0;

static inline uint64_t read_cntfrq(void) {
    uint64_t val;
    __asm__ volatile ("mrs %0, cntfrq_el0" : "=r"(val));
    return val;
}

static inline void write_cntp_tval(uint64_t val) {
    __asm__ volatile ("msr cntp_tval_el0, %0" : : "r"(val));
}

static inline void write_cntp_ctl(uint64_t val) {
    __asm__ volatile ("msr cntp_ctl_el0, %0" : : "r"(val));
}

void arch_timer_init(uint32_t frequency_hz) {
    if (frequency_hz == 0) {
        frequency_hz = 100;
    }

    uint64_t cntfrq = read_cntfrq();
    if (cntfrq == 0) {
        cntfrq = 62500000ULL; /* Fallback 62.5 MHz */
    }

    g_timer_interval = cntfrq / frequency_hz;
    if (g_timer_interval == 0) {
        g_timer_interval = 1;
    }

    g_arm_ticks = 0;
    write_cntp_tval(g_timer_interval);
    /* Enable timer (bit 0 = ENABLE, bit 1 = IMASK = 0) */
    write_cntp_ctl(1ULL);
    __asm__ volatile ("isb");

    printk_log(WB_LOG_INFO, "Timer (AArch64 Generic): CNTFRQ=%lu Hz, interval=%lu (%u Hz)\n",
               cntfrq, g_timer_interval, frequency_hz);
}

void arch_timer_tick_handler(void) {
    g_arm_ticks++;
    write_cntp_tval(g_timer_interval);
}

uint64_t arch_timer_get_ticks(void) {
    return g_arm_ticks;
}
