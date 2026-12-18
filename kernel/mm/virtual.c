#include "memory.h"
#include "arch.h"
#include "printk.h"

void vmm_init(const wb_boot_info_t *boot_info) {
    arch_memory_init(boot_info);
    printk_log(WB_LOG_INFO, "VMM: Virtual memory subsystem initialized\n");
}

bool vmm_map_page(uint64_t virt, uint64_t phys, uint32_t flags) {
    if ((virt & (WB_PAGE_SIZE - 1)) != 0 || (phys & (WB_PAGE_SIZE - 1)) != 0) {
        return false;
    }
    return arch_mmu_map_page(virt, phys, flags);
}

bool vmm_unmap_page(uint64_t virt) {
    if ((virt & (WB_PAGE_SIZE - 1)) != 0) {
        return false;
    }
    return arch_mmu_unmap_page(virt);
}

bool vmm_virt_to_phys(uint64_t virt, uint64_t *phys_out) {
    if (!phys_out) {
        return false;
    }
    return arch_mmu_virt_to_phys(virt, phys_out);
}
