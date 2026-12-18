#include "arch.h"
#include "memory.h"
#include "printk.h"
#include "kernel.h"

#define DESC_VALID      (1ULL << 0)
#define DESC_TABLE      (1ULL << 1)
#define DESC_PAGE       (1ULL << 1)
#define DESC_AF         (1ULL << 10)
#define DESC_SH_INNER   (3ULL << 8)
#define DESC_ATTR_RAM   (0ULL << 2)
#define DESC_ATTR_DEV   (1ULL << 2)
#define DESC_AP_RW_EL1  (0ULL << 6)
#define DESC_AP_RO_EL1  (2ULL << 6)
#define DESC_AP_RW_USER (1ULL << 6)
#define DESC_AP_RO_USER (3ULL << 6)
#define DESC_PXN        (1ULL << 53)
#define DESC_UXN        (1ULL << 54)
#define DESC_ADDR_MASK  0x0000FFFFFFFFF000ULL

static uint64_t g_l0_phys = 0;

static uint64_t *get_or_alloc_table(uint64_t *parent, uint64_t index, bool alloc) {
    uint64_t entry = parent[index];
    if (entry & DESC_VALID) {
        if (!(entry & DESC_TABLE)) {
            return NULL; /* Block descriptor conflict */
        }
        return (uint64_t *)(uintptr_t)(entry & DESC_ADDR_MASK);
    }

    if (!alloc) {
        return NULL;
    }

    uint64_t new_phys = pmm_alloc_page();
    if (new_phys == 0) {
        return NULL;
    }

    parent[index] = new_phys | DESC_VALID | DESC_TABLE;
    return (uint64_t *)(uintptr_t)new_phys;
}

static bool map_2m_block(uint64_t virt, uint64_t phys, bool is_device) {
    uint64_t l0_idx = (virt >> 39) & 0x1FF;
    uint64_t l1_idx = (virt >> 30) & 0x1FF;
    uint64_t l2_idx = (virt >> 21) & 0x1FF;

    uint64_t *l0 = (uint64_t *)(uintptr_t)g_l0_phys;
    uint64_t *l1 = get_or_alloc_table(l0, l0_idx, true);
    if (!l1) return false;

    uint64_t *l2 = get_or_alloc_table(l1, l1_idx, true);
    if (!l2) return false;

    uint64_t attrs = DESC_VALID | DESC_AF | DESC_AP_RW_EL1;
    if (is_device) {
        attrs |= DESC_ATTR_DEV | DESC_PXN | DESC_UXN;
    } else {
        attrs |= DESC_ATTR_RAM | DESC_SH_INNER;
    }

    l2[l2_idx] = (phys & 0x000FFFFFFFE00000ULL) | attrs;
    return true;
}

void arch_memory_init(const wb_boot_info_t *boot_info) {
    g_l0_phys = pmm_alloc_page();
    WB_ASSERT(g_l0_phys != 0);

    /* Identity-map QEMU virt MMIO (GICv2 at 0x08000000, PL011 UART at 0x09000000) */
    for (uint64_t addr = 0x08000000ULL; addr < 0x0A000000ULL; addr += 0x200000ULL) {
        WB_ASSERT(map_2m_block(addr, addr, true));
    }

    /* Identity-map usable RAM regions from DTB */
    for (uint32_t i = 0; i < boot_info->memmap_count; i++) {
        const wb_memmap_entry_t *e = &boot_info->memmap[i];
        if (e->type == WB_MEMMAP_USABLE) {
            uint64_t start = WB_ALIGN_DOWN(e->base, 0x200000ULL);
            uint64_t end = WB_ALIGN_UP(e->base + e->length, 0x200000ULL);
            for (uint64_t addr = start; addr < end; addr += 0x200000ULL) {
                WB_ASSERT(map_2m_block(addr, addr, false));
            }
        }
    }

    /* Configure MAIR_EL1: Attr0 = 0xFF (Normal WB/WA), Attr1 = 0x00 (Device-nGnRnE) */
    uint64_t mair = (0x00ULL << 8) | 0xFFULL;
    __asm__ volatile ("msr mair_el1, %0" : : "r"(mair));

    /* Configure TCR_EL1: 48-bit VA (T0SZ=16, T1SZ=16), 4KiB granule, Inner Shareable */
    uint64_t tcr = (16ULL << 0)  |  /* T0SZ = 16 */
                   (1ULL << 8)   |  /* IRGN0 = WB WA */
                   (1ULL << 10)  |  /* ORGN0 = WB WA */
                   (3ULL << 12)  |  /* SH0 = Inner Shareable */
                   (0ULL << 14)  |  /* TG0 = 4 KiB */
                   (16ULL << 16) |  /* T1SZ = 16 */
                   (2ULL << 30)  |  /* TG1 = 4 KiB */
                   (2ULL << 32);    /* IPS = 40-bit PA */
    __asm__ volatile ("msr tcr_el1, %0" : : "r"(tcr));

    /* Set TTBR0_EL1 and flush TLB */
    __asm__ volatile ("msr ttbr0_el1, %0" : : "r"(g_l0_phys));
    __asm__ volatile ("dsb sy; tlbi vmalle1; dsb sy; isb");

    /* Enable MMU, D-cache, and I-cache in SCTLR_EL1 */
    uint64_t sctlr;
    __asm__ volatile ("mrs %0, sctlr_el1" : "=r"(sctlr));
    sctlr |= (1ULL << 0) | (1ULL << 2) | (1ULL << 12);
    __asm__ volatile ("msr sctlr_el1, %0; isb" : : "r"(sctlr));

    printk_log(WB_LOG_INFO, "AArch64: MMU enabled (4-level TTBR0_EL1=0x%lx)\n", g_l0_phys);
}

bool arch_mmu_map_page(uint64_t virt, uint64_t phys, uint32_t flags) {
    if (g_l0_phys == 0) {
        return false;
    }

    uint64_t l0_idx = (virt >> 39) & 0x1FF;
    uint64_t l1_idx = (virt >> 30) & 0x1FF;
    uint64_t l2_idx = (virt >> 21) & 0x1FF;
    uint64_t l3_idx = (virt >> 12) & 0x1FF;

    uint64_t *l0 = (uint64_t *)(uintptr_t)g_l0_phys;
    uint64_t *l1 = get_or_alloc_table(l0, l0_idx, true);
    if (!l1) return false;

    uint64_t *l2 = get_or_alloc_table(l1, l1_idx, true);
    if (!l2) return false;

    uint64_t *l3 = get_or_alloc_table(l2, l2_idx, true);
    if (!l3) return false;

    uint64_t attrs = DESC_VALID | DESC_PAGE | DESC_AF;
    if (flags & WB_VM_DEVICE) {
        attrs |= DESC_ATTR_DEV;
    } else {
        attrs |= DESC_ATTR_RAM | DESC_SH_INNER;
    }

    if (flags & WB_VM_USER) {
        attrs |= (flags & WB_VM_WRITE) ? DESC_AP_RW_USER : DESC_AP_RO_USER;
    } else {
        attrs |= (flags & WB_VM_WRITE) ? DESC_AP_RW_EL1 : DESC_AP_RO_EL1;
    }

    if (!(flags & WB_VM_EXEC)) {
        attrs |= DESC_PXN | DESC_UXN;
    }

    l3[l3_idx] = (phys & DESC_ADDR_MASK) | attrs;
    __asm__ volatile ("dsb ishst; tlbi vae1is, %0; dsb ish; isb" : : "r"(virt >> 12));
    return true;
}

bool arch_mmu_unmap_page(uint64_t virt) {
    if (g_l0_phys == 0) {
        return false;
    }

    uint64_t l0_idx = (virt >> 39) & 0x1FF;
    uint64_t l1_idx = (virt >> 30) & 0x1FF;
    uint64_t l2_idx = (virt >> 21) & 0x1FF;
    uint64_t l3_idx = (virt >> 12) & 0x1FF;

    uint64_t *l0 = (uint64_t *)(uintptr_t)g_l0_phys;
    uint64_t *l1 = get_or_alloc_table(l0, l0_idx, false);
    if (!l1) return false;

    uint64_t *l2 = get_or_alloc_table(l1, l1_idx, false);
    if (!l2) return false;

    uint64_t *l3 = get_or_alloc_table(l2, l2_idx, false);
    if (!l3) return false;

    if (!(l3[l3_idx] & DESC_VALID)) {
        return false;
    }

    l3[l3_idx] = 0;
    __asm__ volatile ("dsb ishst; tlbi vae1is, %0; dsb ish; isb" : : "r"(virt >> 12));
    return true;
}

bool arch_mmu_virt_to_phys(uint64_t virt, uint64_t *phys_out) {
    if (g_l0_phys == 0 || !phys_out) {
        return false;
    }

    uint64_t l0_idx = (virt >> 39) & 0x1FF;
    uint64_t l1_idx = (virt >> 30) & 0x1FF;
    uint64_t l2_idx = (virt >> 21) & 0x1FF;
    uint64_t l3_idx = (virt >> 12) & 0x1FF;

    uint64_t *l0 = (uint64_t *)(uintptr_t)g_l0_phys;
    uint64_t e0 = l0[l0_idx];
    if (!(e0 & DESC_VALID) || !(e0 & DESC_TABLE)) return false;

    uint64_t *l1 = (uint64_t *)(uintptr_t)(e0 & DESC_ADDR_MASK);
    uint64_t e1 = l1[l1_idx];
    if (!(e1 & DESC_VALID)) return false;
    if (!(e1 & DESC_TABLE)) {
        *phys_out = (e1 & 0x0000FFFFC0000000ULL) | (virt & 0x3FFFFFFFULL);
        return true;
    }

    uint64_t *l2 = (uint64_t *)(uintptr_t)(e1 & DESC_ADDR_MASK);
    uint64_t e2 = l2[l2_idx];
    if (!(e2 & DESC_VALID)) return false;
    if (!(e2 & DESC_TABLE)) {
        *phys_out = (e2 & 0x000FFFFFFFE00000ULL) | (virt & 0x1FFFFFULL);
        return true;
    }

    uint64_t *l3 = (uint64_t *)(uintptr_t)(e2 & DESC_ADDR_MASK);
    uint64_t e3 = l3[l3_idx];
    if (!(e3 & DESC_VALID) || !(e3 & DESC_PAGE)) return false;

    *phys_out = (e3 & DESC_ADDR_MASK) | (virt & 0xFFFULL);
    return true;
}
