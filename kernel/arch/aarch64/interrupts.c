#include "arch.h"
#include "kernel.h"
#include "printk.h"
#include "memory.h"
#include "scheduler.h"

/* QEMU 'virt' GICv2 MMIO bases */
#define GICD_BASE 0x08000000ULL
#define GICC_BASE 0x08010000ULL

#define GICD_CTLR      (*(volatile uint32_t *)(GICD_BASE + 0x000))
#define GICD_ISENABLER ((volatile uint32_t *)(GICD_BASE + 0x100))

#define GICC_CTLR      (*(volatile uint32_t *)(GICC_BASE + 0x000))
#define GICC_PMR       (*(volatile uint32_t *)(GICC_BASE + 0x004))
#define GICC_IAR       (*(volatile uint32_t *)(GICC_BASE + 0x00C))
#define GICC_EOIR      (*(volatile uint32_t *)(GICC_BASE + 0x010))

#define ARM_TIMER_PPI_IRQ 30U

extern void aarch64_vector_table(void);

void arch_interrupt_init(void) {
    /* Install EL1 exception vector table */
    __asm__ volatile ("msr vbar_el1, %0" : : "r"((uint64_t)(uintptr_t)aarch64_vector_table));
    __asm__ volatile ("isb");

    /* Initialize GICv2 Distributor and CPU Interface */
    GICD_CTLR = 0x0;
    GICD_ISENABLER[0] = (1U << ARM_TIMER_PPI_IRQ); /* Enable PPI 30 (Non-Secure Physical Timer) */
    GICD_CTLR = 0x1;

    GICC_PMR = 0xFF; /* Allow all interrupt priorities */
    GICC_CTLR = 0x1;

    printk_log(WB_LOG_INFO, "AArch64: VBAR_EL1 and GICv2 initialized (Timer PPI=%u)\n",
               ARM_TIMER_PPI_IRQ);
}

void aarch64_exception_handler(uint64_t slot, uint64_t esr, uint64_t elr, uint64_t far) {
    uint64_t ec = (esr >> 26) & 0x3F;
    printk_log(WB_LOG_ERROR,
               "AArch64 Exception slot=%lu EC=0x%lx ESR=0x%lx ELR=0x%lx FAR=0x%lx\n",
               slot, ec, esr, elr, far);
    WB_PANIC("Unhandled AArch64 exception (EC=0x%lx, ELR=0x%lx)", ec, elr);
}

void aarch64_irq_handler(void) {
    uint32_t iar = GICC_IAR;
    uint32_t irq_id = iar & 0x3FFU;

    if (irq_id < 1020U) {
        if (irq_id == ARM_TIMER_PPI_IRQ) {
            arch_timer_tick_handler();
        }
        GICC_EOIR = iar;
    }
}

void arch_context_init(wb_cpu_context_t *ctx, uint64_t entry_addr, uint64_t stack_top) {
    kmemset(ctx, 0, sizeof(*ctx));
    ctx->sp = stack_top;
    ctx->pc = entry_addr;
}
