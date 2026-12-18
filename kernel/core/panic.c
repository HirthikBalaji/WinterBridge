#include "kernel.h"
#include "printk.h"
#include "arch.h"

void kernel_panic(const char *file, uint32_t line, const char *fmt, ...) {
    arch_disable_interrupts();

    printk("\n========================================\n");
    printk("[WinterBridge] KERNEL PANIC!\n");
    printk("Architecture: %s | CPU: %lu\n", arch_get_name(), arch_get_cpu_id());
    printk("Location: %s:%u\n", file ? file : "unknown", line);
    printk("Reason: ");

    va_list args;
    va_start(args, fmt);
    vprintk(fmt, args);
    va_end(args);

    printk("\n========================================\n");
    arch_halt();
}
