#include "arch.h"
#include "kernel.h"
#include "printk.h"
#include "memory.h"
#include "limine.h"

extern uint8_t __kernel_start[];
extern uint8_t __kernel_end[];

__attribute__((used, section(".limine_requests_start")))
static volatile LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests")))
static volatile LIMINE_BASE_REVISION(2);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request g_memmap_req = {
    .id = LIMINE_MEMMAP_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request g_hhdm_req = {
    .id = LIMINE_HHDM_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_kernel_address_request g_kaddr_req = {
    .id = LIMINE_KERNEL_ADDRESS_REQUEST,
    .revision = 0
};

__attribute__((used, section(".limine_requests_end")))
static volatile LIMINE_REQUESTS_END_MARKER;

typedef struct __attribute__((packed)) {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} gdt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} gdtr_t;

static gdt_entry_t g_gdt[3];
static gdtr_t g_gdtr;
static wb_boot_info_t g_boot_info;

static void gdt_set_entry(int idx, uint8_t access, uint8_t gran) {
    g_gdt[idx].limit_low = 0xFFFF;
    g_gdt[idx].base_low = 0;
    g_gdt[idx].base_mid = 0;
    g_gdt[idx].access = access;
    g_gdt[idx].granularity = gran;
    g_gdt[idx].base_high = 0;
}

static void gdt_init(void) {
    /* Null descriptor */
    gdt_set_entry(0, 0, 0);
    /* Kernel 64-bit code segment (selector 0x08) */
    gdt_set_entry(1, 0x9A, 0x20);
    /* Kernel 64-bit data segment (selector 0x10) */
    gdt_set_entry(2, 0x92, 0x00);

    g_gdtr.limit = sizeof(g_gdt) - 1;
    g_gdtr.base = (uint64_t)(uintptr_t)&g_gdt;

    __asm__ volatile (
        "lgdt %0\n\t"
        "pushq $0x08\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        "movw $0x10, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        "movw %%ax, %%ss\n\t"
        :
        : "m"(g_gdtr)
        : "rax", "memory"
    );
}

void x86_64_boot_entry(void) {
    if (!LIMINE_BASE_REVISION_SUPPORTED ||
        !g_memmap_req.response ||
        !g_hhdm_req.response ||
        !g_kaddr_req.response) {
        arch_serial_init();
        arch_serial_puts("[WinterBridge] FATAL: Invalid or incomplete Limine boot response!\n");
        arch_halt();
    }

    kmemset(&g_boot_info, 0, sizeof(g_boot_info));
    g_boot_info.arch_name = "x86_64";
    g_boot_info.boot_protocol = "Limine";
    g_boot_info.hhdm_offset = g_hhdm_req.response->offset;
    g_boot_info.kernel_phys_base = g_kaddr_req.response->physical_base;
    g_boot_info.kernel_virt_base = g_kaddr_req.response->virtual_base;
    g_boot_info.kernel_size = (uint64_t)(uintptr_t)__kernel_end - (uint64_t)(uintptr_t)__kernel_start;

    struct limine_memmap_response *mm = g_memmap_req.response;
    uint32_t count = 0;
    for (uint64_t i = 0; i < mm->entry_count && count < WB_MAX_MEMMAP_ENTRIES; i++) {
        struct limine_memmap_entry *le = mm->entries[i];
        wb_memmap_type_t type = WB_MEMMAP_RESERVED;

        switch (le->type) {
            case LIMINE_MEMMAP_USABLE:
                type = WB_MEMMAP_USABLE;
                break;
            case LIMINE_MEMMAP_KERNEL_AND_MODULES:
                type = WB_MEMMAP_KERNEL;
                break;
            case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE:
                type = WB_MEMMAP_BOOTLOADER;
                break;
            default:
                type = WB_MEMMAP_RESERVED;
                break;
        }

        g_boot_info.memmap[count].base = le->base;
        g_boot_info.memmap[count].length = le->length;
        g_boot_info.memmap[count].type = type;
        count++;
    }
    g_boot_info.memmap_count = count;

    kernel_main(&g_boot_info);
}

void arch_init(const wb_boot_info_t *boot_info) {
    WB_UNUSED(boot_info);
}

void arch_cpu_init(void) {
    gdt_init();
    printk_log(WB_LOG_INFO, "x86_64: GDT initialized (CS=0x08, DS=0x10)\n");
}

void arch_halt(void) {
    arch_disable_interrupts();
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void arch_idle_wait(void) {
    __asm__ volatile ("hlt");
}

uint64_t arch_get_cpu_id(void) {
    uint32_t eax = 1, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile ("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    return (uint64_t)((ebx >> 24) & 0xFF);
}

const char *arch_get_name(void) {
    return "x86_64";
}

void arch_enable_interrupts(void) {
    __asm__ volatile ("sti");
}

void arch_disable_interrupts(void) {
    __asm__ volatile ("cli");
}
