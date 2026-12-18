#include "memory.h"
#include "printk.h"
#include "kernel.h"

#define KHEAP_INITIAL_PAGES 16
#define KHEAP_MAGIC 0x57424850U /* "WBHP" */

typedef struct kheap_block {
    uint32_t magic;
    bool free;
    size_t size;
    struct kheap_block *next;
} kheap_block_t;

static kheap_block_t *g_heap_head = NULL;

static bool kheap_expand(size_t min_bytes) {
    size_t pages = (min_bytes + sizeof(kheap_block_t) + WB_PAGE_SIZE - 1) / WB_PAGE_SIZE;
    if (pages == 0) {
        pages = 1;
    }

    /* Allocate contiguous-virtual or single-page chunks; for simplicity in Phase 1,
       allocate 1 page at a time if >1 page isn't contiguous, or allocate contiguous phys pages */
    for (size_t i = 0; i < pages; i++) {
        uint64_t phys = pmm_alloc_page();
        if (phys == 0) {
            return false;
        }
        kheap_block_t *blk = (kheap_block_t *)mm_phys_to_virt(phys);
        blk->magic = KHEAP_MAGIC;
        blk->free = true;
        blk->size = WB_PAGE_SIZE - sizeof(kheap_block_t);
        blk->next = NULL;

        if (!g_heap_head) {
            g_heap_head = blk;
        } else {
            kheap_block_t *cur = g_heap_head;
            while (cur->next) {
                cur = cur->next;
            }
            cur->next = blk;
        }
    }
    return true;
}

void kheap_init(void) {
    g_heap_head = NULL;
    for (size_t i = 0; i < KHEAP_INITIAL_PAGES; i++) {
        if (!kheap_expand(WB_PAGE_SIZE - sizeof(kheap_block_t))) {
            WB_PANIC("Failed to initialize kernel heap");
        }
    }
    printk_log(WB_LOG_INFO, "KHeap: Initialized (%u KiB)\n", (KHEAP_INITIAL_PAGES * WB_PAGE_SIZE) / 1024);
}

void *kmalloc(size_t size) {
    if (size == 0) {
        return NULL;
    }

    /* Align size to 16 bytes for AArch64/x86_64 ABI safety */
    size_t aligned_size = WB_ALIGN_UP(size, 16);

    if (aligned_size > WB_PAGE_SIZE - sizeof(kheap_block_t)) {
        /* Multi-page allocation: allocate contiguous physical pages */
        size_t total = aligned_size + sizeof(kheap_block_t);
        size_t num_pages = (total + WB_PAGE_SIZE - 1) / WB_PAGE_SIZE;
        uint64_t first_phys = pmm_alloc_pages(num_pages);
        if (first_phys == 0) {
            return NULL;
        }
        kheap_block_t *blk = (kheap_block_t *)mm_phys_to_virt(first_phys);
        blk->magic = KHEAP_MAGIC;
        blk->free = false;
        blk->size = num_pages * WB_PAGE_SIZE - sizeof(kheap_block_t);
        blk->next = NULL;
        return (void *)(blk + 1);
    }

    for (int attempt = 0; attempt < 2; attempt++) {
        kheap_block_t *cur = g_heap_head;
        while (cur) {
            WB_ASSERT(cur->magic == KHEAP_MAGIC);
            if (cur->free && cur->size >= aligned_size) {
                if (cur->size >= aligned_size + sizeof(kheap_block_t) + 16) {
                    kheap_block_t *split = (kheap_block_t *)((uint8_t *)(cur + 1) + aligned_size);
                    split->magic = KHEAP_MAGIC;
                    split->free = true;
                    split->size = cur->size - aligned_size - sizeof(kheap_block_t);
                    split->next = cur->next;
                    cur->size = aligned_size;
                    cur->next = split;
                }
                cur->free = false;
                return (void *)(cur + 1);
            }
            cur = cur->next;
        }

        if (!kheap_expand(aligned_size)) {
            return NULL;
        }
    }

    return NULL;
}

void kfree(void *ptr) {
    if (!ptr) {
        return;
    }

    kheap_block_t *blk = ((kheap_block_t *)ptr) - 1;
    WB_ASSERT(blk->magic == KHEAP_MAGIC);
    blk->free = true;

    /* Coalesce adjacent free blocks within the same contiguous page */
    kheap_block_t *cur = g_heap_head;
    while (cur && cur->next) {
        if (cur->free && cur->next->free &&
            ((uint8_t *)(cur + 1) + cur->size == (uint8_t *)cur->next)) {
            cur->size += sizeof(kheap_block_t) + cur->next->size;
            cur->next = cur->next->next;
        } else {
            cur = cur->next;
        }
    }
}
