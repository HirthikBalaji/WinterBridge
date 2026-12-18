#ifndef WINTERBRIDGE_MEMORY_H
#define WINTERBRIDGE_MEMORY_H

#include "types.h"
#include "kernel.h"

#define WB_VM_READ    (1U << 0)
#define WB_VM_WRITE   (1U << 1)
#define WB_VM_EXEC    (1U << 2)
#define WB_VM_DEVICE  (1U << 3)
#define WB_VM_USER    (1U << 4)

typedef struct {
    uint64_t total_pages;
    uint64_t free_pages;
    uint64_t reserved_pages;
    uint64_t highest_phys_addr;
} wb_pmm_stats_t;

/* Physical Memory Manager (PMM) */
void pmm_init(const wb_boot_info_t *boot_info);
uint64_t pmm_alloc_page(void);
uint64_t pmm_alloc_pages(size_t count);
bool pmm_free_page(uint64_t phys_addr);
void pmm_get_stats(wb_pmm_stats_t *stats_out);

/* Address conversion helpers using HHDM */
void *mm_phys_to_virt(uint64_t phys_addr);
uint64_t mm_virt_to_phys_hhdm(const void *virt_addr);

/* Virtual Memory Manager (VMM) */
void vmm_init(const wb_boot_info_t *boot_info);
bool vmm_map_page(uint64_t virt, uint64_t phys, uint32_t flags);
bool vmm_unmap_page(uint64_t virt);
bool vmm_virt_to_phys(uint64_t virt, uint64_t *phys_out);

/* Kernel Heap Allocator */
void kheap_init(void);
void *kmalloc(size_t size);
void kfree(void *ptr);

/* Freestanding memory utilities */
void *kmemset(void *dst, int c, size_t n);
void *kmemcpy(void *dst, const void *src, size_t n);
int kmemcmp(const void *a, const void *b, size_t n);
size_t kstrlen(const char *s);

#endif /* WINTERBRIDGE_MEMORY_H */
