#ifndef WINTERBRIDGE_KERNEL_H
#define WINTERBRIDGE_KERNEL_H

#include "types.h"

#define WB_VERSION_STRING "0.1.0-phase1"
#define WB_MAX_MEMMAP_ENTRIES 64

typedef enum {
    WB_MEMMAP_RESERVED = 0,
    WB_MEMMAP_USABLE   = 1,
    WB_MEMMAP_KERNEL   = 2,
    WB_MEMMAP_BOOTLOADER = 3,
    WB_MEMMAP_MMIO     = 4
} wb_memmap_type_t;

typedef struct {
    uint64_t base;
    uint64_t length;
    wb_memmap_type_t type;
} wb_memmap_entry_t;

typedef struct {
    const char *arch_name;
    const char *boot_protocol;
    uint64_t hhdm_offset;
    uint64_t kernel_phys_base;
    uint64_t kernel_virt_base;
    uint64_t kernel_size;
    uint64_t dtb_phys_addr;
    uint32_t memmap_count;
    wb_memmap_entry_t memmap[WB_MAX_MEMMAP_ENTRIES];
} wb_boot_info_t;

void kernel_main(const wb_boot_info_t *boot_info);
void kernel_panic(const char *file, uint32_t line, const char *fmt, ...) __attribute__((noreturn));

#define WB_PANIC(fmt, ...) kernel_panic(__FILE__, __LINE__, fmt, ##__VA_ARGS__)

#define WB_ASSERT(cond)                                                        \
    do {                                                                       \
        if (!(cond)) {                                                         \
            kernel_panic(__FILE__, __LINE__, "Assertion failed: %s", #cond);   \
        }                                                                      \
    } while (0)

#endif /* WINTERBRIDGE_KERNEL_H */
