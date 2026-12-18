#include "kernel.h"
#include "printk.h"
#include "arch.h"
#include "memory.h"
#include "scheduler.h"

extern bool kernel_run_self_tests(const wb_boot_info_t *boot_info);

void kernel_main(const wb_boot_info_t *boot_info) {
    WB_ASSERT(boot_info != NULL);

    /* 1. Initialize serial output */
    printk_init();
    printk("[WinterBridge] Kernel starting...\n");

    /* 2. Print kernel identification and architecture information */
    printk("[WinterBridge] Version: %s\n", WB_VERSION_STRING);
    printk("[WinterBridge] Architecture: %s (boot: %s)\n",
           boot_info->arch_name ? boot_info->arch_name : arch_get_name(),
           boot_info->boot_protocol ? boot_info->boot_protocol : "unknown");

    /* 3. Initialize architecture-specific CPU functionality */
    arch_init(boot_info);
    arch_cpu_init();
    printk("[WinterBridge] CPU initialization complete (CPU ID: %lu)\n", arch_get_cpu_id());

    /* 4. Initialize memory management */
    pmm_init(boot_info);
    vmm_init(boot_info);
    kheap_init();
    printk("[WinterBridge] Memory subsystem initialized\n");

    /* 5. Initialize interrupt infrastructure */
    arch_interrupt_init();
    printk("[WinterBridge] Interrupt subsystem initialized\n");

    /* 6. Initialize the timer (100 Hz) */
    arch_timer_init(100);
    arch_enable_interrupts();
    printk("[WinterBridge] Timer initialized\n");

    /* 7. Initialize scheduler foundations */
    scheduler_init();
    printk("[WinterBridge] Scheduler initialized\n");

    /* 8. Run basic kernel self-tests */
    if (!kernel_run_self_tests(boot_info)) {
        WB_PANIC("One or more kernel self-tests failed!");
    }
    printk("[WinterBridge] Kernel self-tests passed\n");

    /* 9. Enter a safe idle loop */
    printk("[WinterBridge] System ready\n");

    for (;;) {
        arch_idle_wait();
    }
}
