#ifndef WINTERBRIDGE_ARCH_H
#define WINTERBRIDGE_ARCH_H

#include "types.h"
#include "kernel.h"

/* Core architecture lifecycle */
void arch_init(const wb_boot_info_t *boot_info);
void arch_cpu_init(void);
void arch_memory_init(const wb_boot_info_t *boot_info);
void arch_interrupt_init(void);
void arch_timer_init(uint32_t frequency_hz);

/* CPU control and identification */
void arch_halt(void) __attribute__((noreturn));
void arch_idle_wait(void);
uint64_t arch_get_cpu_id(void);
const char *arch_get_name(void);
void arch_enable_interrupts(void);
void arch_disable_interrupts(void);

/* Serial backend */
void arch_serial_init(void);
void arch_serial_putc(char c);
void arch_serial_puts(const char *s);

/* Timer backend */
uint64_t arch_timer_get_ticks(void);
void arch_timer_tick_handler(void);

/* MMU / Virtual memory backend */
bool arch_mmu_map_page(uint64_t virt, uint64_t phys, uint32_t flags);
bool arch_mmu_unmap_page(uint64_t virt);
bool arch_mmu_virt_to_phys(uint64_t virt, uint64_t *phys_out);

/* Context switch (arch/<arch>/context.S) */
typedef struct wb_cpu_context wb_cpu_context_t;
void arch_context_init(wb_cpu_context_t *ctx, uint64_t entry_addr, uint64_t stack_top);
void arch_context_switch(wb_cpu_context_t *old_ctx, wb_cpu_context_t *new_ctx);

#endif /* WINTERBRIDGE_ARCH_H */
