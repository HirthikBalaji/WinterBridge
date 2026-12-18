#include "arch.h"
#include "kernel.h"
#include "printk.h"
#include "memory.h"

extern uint8_t __kernel_start[];
extern uint8_t __kernel_end[];

static wb_boot_info_t g_boot_info;

#define FDT_MAGIC      0xD00DFEEDU
#define FDT_BEGIN_NODE 1U
#define FDT_END_NODE   2U
#define FDT_PROP       3U
#define FDT_NOP        4U
#define FDT_END        9U

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t totalsize;
    uint32_t off_dt_struct;
    uint32_t off_dt_strings;
    uint32_t off_mem_rsvmap;
    uint32_t version;
    uint32_t last_comp_version;
    uint32_t boot_cpuid_phys;
    uint32_t size_dt_strings;
    uint32_t size_dt_struct;
} fdt_header_t;

static inline uint32_t be32_to_cpu(uint32_t v) {
    return ((v & 0x000000FFU) << 24) |
           ((v & 0x0000FF00U) << 8)  |
           ((v & 0x00FF0000U) >> 8)  |
           ((v & 0xFF000000U) >> 24);
}

static inline uint64_t be64_to_cpu(uint64_t v) {
    return ((uint64_t)be32_to_cpu((uint32_t)(v & 0xFFFFFFFFULL)) << 32) |
           ((uint64_t)be32_to_cpu((uint32_t)(v >> 32)));
}

static bool str_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (*a != *b) return false;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

static bool str_starts_with(const char *s, const char *prefix) {
    while (*prefix) {
        if (*s != *prefix) return false;
        s++;
        prefix++;
    }
    return true;
}

static bool parse_dtb_memmap(uint64_t dtb_addr, wb_boot_info_t *info) {
    if (dtb_addr == 0) {
        /* QEMU virt places DTB at 0x40000000 when booting ELF via -kernel */
        dtb_addr = 0x40000000ULL;
        info->dtb_phys_addr = dtb_addr;
    }

    const fdt_header_t *hdr = (const fdt_header_t *)(uintptr_t)dtb_addr;
    if (be32_to_cpu(hdr->magic) != FDT_MAGIC) {
        return false;
    }

    const uint8_t *base = (const uint8_t *)(uintptr_t)dtb_addr;
    const uint32_t *p = (const uint32_t *)(base + be32_to_cpu(hdr->off_dt_struct));
    const char *strings = (const char *)(base + be32_to_cpu(hdr->off_dt_strings));

    int depth = 0;
    bool in_memory_node = false;
    int memory_depth = -1;

    while (1) {
        uint32_t token = be32_to_cpu(*p++);
        if (token == FDT_END) {
            break;
        } else if (token == FDT_NOP) {
            continue;
        } else if (token == FDT_BEGIN_NODE) {
            const char *name = (const char *)p;
            size_t len = kstrlen(name) + 1;
            p += (len + 3) / 4;
            depth++;
            if (str_eq(name, "memory") || str_starts_with(name, "memory@")) {
                in_memory_node = true;
                memory_depth = depth;
            }
        } else if (token == FDT_END_NODE) {
            if (in_memory_node && depth == memory_depth) {
                in_memory_node = false;
                memory_depth = -1;
            }
            depth--;
        } else if (token == FDT_PROP) {
            uint32_t len = be32_to_cpu(*p++);
            uint32_t nameoff = be32_to_cpu(*p++);
            const char *prop_name = strings + nameoff;
            const uint8_t *prop_val = (const uint8_t *)p;
            p += (len + 3) / 4;

            if (in_memory_node && str_eq(prop_name, "reg") && len >= 16) {
                uint32_t num_entries = len / 16;
                for (uint32_t i = 0; i < num_entries && info->memmap_count < WB_MAX_MEMMAP_ENTRIES; i++) {
                    uint64_t raw_base, raw_size;
                    kmemcpy(&raw_base, prop_val + i * 16, 8);
                    kmemcpy(&raw_size, prop_val + i * 16 + 8, 8);
                    uint64_t reg_base = be64_to_cpu(raw_base);
                    uint64_t reg_size = be64_to_cpu(raw_size);

                    if (reg_size > 0) {
                        uint32_t idx = info->memmap_count++;
                        info->memmap[idx].base = reg_base;
                        info->memmap[idx].length = reg_size;
                        info->memmap[idx].type = WB_MEMMAP_USABLE;
                    }
                }
            }
        } else {
            return false;
        }
    }

    return info->memmap_count > 0;
}

void aarch64_boot_entry(uint64_t dtb_addr) {
    kmemset(&g_boot_info, 0, sizeof(g_boot_info));
    g_boot_info.arch_name = "aarch64";
    g_boot_info.boot_protocol = "QEMU-virt-FDT";
    g_boot_info.hhdm_offset = 0; /* Identity-mapped in Phase 1 */
    g_boot_info.kernel_phys_base = (uint64_t)(uintptr_t)__kernel_start;
    g_boot_info.kernel_virt_base = (uint64_t)(uintptr_t)__kernel_start;
    g_boot_info.kernel_size = (uint64_t)(uintptr_t)__kernel_end - (uint64_t)(uintptr_t)__kernel_start;
    g_boot_info.dtb_phys_addr = dtb_addr;

    if (!parse_dtb_memmap(dtb_addr, &g_boot_info)) {
        arch_serial_init();
        printk("[WinterBridge] FATAL: Invalid or missing DTB memory map! (dtb=0x%lx, magic0=0x%x)\n",
               dtb_addr, dtb_addr ? be32_to_cpu(*(volatile uint32_t *)(uintptr_t)dtb_addr) : 0);
        arch_halt();
    }

    kernel_main(&g_boot_info);
}

void arch_init(const wb_boot_info_t *boot_info) {
    WB_UNUSED(boot_info);
}

void arch_cpu_init(void) {
    uint64_t current_el = 0;
    __asm__ volatile ("mrs %0, CurrentEL" : "=r"(current_el));
    printk_log(WB_LOG_INFO, "AArch64: Running at EL%lu\n", (current_el >> 2) & 0x3);
}

void arch_halt(void) {
    arch_disable_interrupts();
    for (;;) {
        __asm__ volatile ("wfi");
    }
}

void arch_idle_wait(void) {
    __asm__ volatile ("wfi");
}

uint64_t arch_get_cpu_id(void) {
    uint64_t mpidr;
    __asm__ volatile ("mrs %0, mpidr_el1" : "=r"(mpidr));
    return mpidr & 0xFFULL;
}

const char *arch_get_name(void) {
    return "aarch64";
}

void arch_enable_interrupts(void) {
    __asm__ volatile ("msr daifclr, #2" ::: "memory");
}

void arch_disable_interrupts(void) {
    __asm__ volatile ("msr daifset, #2" ::: "memory");
}
