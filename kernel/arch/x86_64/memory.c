#include "arch.h"
#include "memory.h"
#include "printk.h"
#include "kernel.h"

#define PTE_PRESENT (1ULL << 0)
#define PTE_WRITE   (1ULL << 1)
#define PTE_USER    (1ULL << 2)
#define PTE_PCD     (1ULL << 4)
#define PTE_PS      (1ULL << 7)
#define PTE_NX      (1ULL << 63)
#define PTE_ADDR_MASK 0x000FFFFFFFFFF000ULL

static uint64_t g_pml4_phys = 0;

static inline uint64_t read_cr3(void) {
    uint64_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}

static inline void invlpg(uint64_t virt) {
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
}

void arch_memory_init(const wb_boot_info_t *boot_info) {
    WB_UNUSED(boot_info);
    g_pml4_phys = read_cr3() & PTE_ADDR_MASK;
    WB_ASSERT(g_pml4_phys != 0);
    printk_log(WB_LOG_INFO, "x86_64: 4-level paging active (PML4 phys=0x%lx)\n", g_pml4_phys);
}

static uint64_t *get_or_alloc_table(uint64_t *parent_table, uint64_t index, bool alloc) {
    uint64_t entry = parent_table[index];
    if (entry & PTE_PRESENT) {
        if (entry & PTE_PS) {
            return NULL; /* Huge page conflict */
        }
        return (uint64_t *)mm_phys_to_virt(entry & PTE_ADDR_MASK);
    }

    if (!alloc) {
        return NULL;
    }

    uint64_t new_table_phys = pmm_alloc_page();
    if (new_table_phys == 0) {
        return NULL;
    }

    parent_table[index] = new_table_phys | PTE_PRESENT | PTE_WRITE;
    return (uint64_t *)mm_phys_to_virt(new_table_phys);
}

bool arch_mmu_map_page(uint64_t virt, uint64_t phys, uint32_t flags) {
    if (g_pml4_phys == 0) {
        return false;
    }

    uint64_t pml4_idx = (virt >> 39) & 0x1FF;
    uint64_t pdpt_idx = (virt >> 30) & 0x1FF;
    uint64_t pd_idx   = (virt >> 21) & 0x1FF;
    uint64_t pt_idx   = (virt >> 12) & 0x1FF;

    uint64_t *pml4 = (uint64_t *)mm_phys_to_virt(g_pml4_phys);
    uint64_t *pdpt = get_or_alloc_table(pml4, pml4_idx, true);
    if (!pdpt) return false;

    uint64_t *pd = get_or_alloc_table(pdpt, pdpt_idx, true);
    if (!pd) return false;

    uint64_t *pt = get_or_alloc_table(pd, pd_idx, true);
    if (!pt) return false;

    uint64_t pte_flags = PTE_PRESENT;
    if (flags & WB_VM_WRITE)  pte_flags |= PTE_WRITE;
    if (flags & WB_VM_USER)   pte_flags |= PTE_USER;
    if (flags & WB_VM_DEVICE) pte_flags |= PTE_PCD;
    if (!(flags & WB_VM_EXEC)) pte_flags |= PTE_NX;

    pt[pt_idx] = (phys & PTE_ADDR_MASK) | pte_flags;
    invlpg(virt);
    return true;
}

bool arch_mmu_unmap_page(uint64_t virt) {
    if (g_pml4_phys == 0) {
        return false;
    }

    uint64_t pml4_idx = (virt >> 39) & 0x1FF;
    uint64_t pdpt_idx = (virt >> 30) & 0x1FF;
    uint64_t pd_idx   = (virt >> 21) & 0x1FF;
    uint64_t pt_idx   = (virt >> 12) & 0x1FF;

    uint64_t *pml4 = (uint64_t *)mm_phys_to_virt(g_pml4_phys);
    uint64_t *pdpt = get_or_alloc_table(pml4, pml4_idx, false);
    if (!pdpt) return false;

    uint64_t *pd = get_or_alloc_table(pdpt, pdpt_idx, false);
    if (!pd) return false;

    uint64_t *pt = get_or_alloc_table(pd, pd_idx, false);
    if (!pt) return false;

    if (!(pt[pt_idx] & PTE_PRESENT)) {
        return false;
    }

    pt[pt_idx] = 0;
    invlpg(virt);
    return true;
}

bool arch_mmu_virt_to_phys(uint64_t virt, uint64_t *phys_out) {
    if (g_pml4_phys == 0 || !phys_out) {
        return false;
    }

    uint64_t pml4_idx = (virt >> 39) & 0x1FF;
    uint64_t pdpt_idx = (virt >> 30) & 0x1FF;
    uint64_t pd_idx   = (virt >> 21) & 0x1FF;
    uint64_t pt_idx   = (virt >> 12) & 0x1FF;

    uint64_t *pml4 = (uint64_t *)mm_phys_to_virt(g_pml4_phys);
    uint64_t pml4e = pml4[pml4_idx];
    if (!(pml4e & PTE_PRESENT)) return false;

    uint64_t *pdpt = (uint64_t *)mm_phys_to_virt(pml4e & PTE_ADDR_MASK);
    uint64_t pdpte = pdpt[pdpt_idx];
    if (!(pdpte & PTE_PRESENT)) return false;
    if (pdpte & PTE_PS) {
        *phys_out = (pdpte & 0x000FFFFFC0000000ULL) | (virt & 0x3FFFFFFFULL);
        return true;
    }

    uint64_t *pd = (uint64_t *)mm_phys_to_virt(pdpte & PTE_ADDR_MASK);
    uint64_t pde = pd[pd_idx];
    if (!(pde & PTE_PRESENT)) return false;
    if (pde & PTE_PS) {
        *phys_out = (pde & 0x000FFFFFFFE00000ULL) | (virt & 0x1FFFFFULL);
        return true;
    }

    uint64_t *pt = (uint64_t *)mm_phys_to_virt(pde & PTE_ADDR_MASK);
    uint64_t pte = pt[pt_idx];
    if (!(pte & PTE_PRESENT)) return false;

    *phys_out = (pte & PTE_ADDR_MASK) | (virt & 0xFFFULL);
    return true;
}
