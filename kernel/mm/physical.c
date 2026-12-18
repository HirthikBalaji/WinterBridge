#include "memory.h"
#include "printk.h"
#include "kernel.h"

static uint8_t *g_pmm_bitmap = NULL;
static uint64_t g_bitmap_size_bytes = 0;
static uint64_t g_total_pages = 0;
static uint64_t g_free_pages = 0;
static uint64_t g_highest_phys = 0;
static uint64_t g_hhdm_offset = 0;
static uint64_t g_search_hint = 0;

/* Freestanding memory primitives */
void *kmemset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    uint8_t val = (uint8_t)c;
    for (size_t i = 0; i < n; i++) {
        d[i] = val;
    }
    return dst;
}

void *kmemcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
    return dst;
}

int kmemcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) {
            return (pa[i] < pb[i]) ? -1 : 1;
        }
    }
    return 0;
}

size_t kstrlen(const char *s) {
    size_t len = 0;
    if (!s) {
        return 0;
    }
    while (s[len] != '\0') {
        len++;
    }
    return len;
}

/* Compiler-emitted freestanding symbols */
void *memset(void *dst, int c, size_t n) {
    return kmemset(dst, c, n);
}

void *memcpy(void *dst, const void *src, size_t n) {
    return kmemcpy(dst, src, n);
}

int memcmp(const void *a, const void *b, size_t n) {
    return kmemcmp(a, b, n);
}

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        for (size_t i = 0; i < n; i++) {
            d[i] = s[i];
        }
    } else if (d > s) {
        for (size_t i = n; i > 0; i--) {
            d[i - 1] = s[i - 1];
        }
    }
    return dst;
}

void *mm_phys_to_virt(uint64_t phys_addr) {
    return (void *)(uintptr_t)(phys_addr + g_hhdm_offset);
}

uint64_t mm_virt_to_phys_hhdm(const void *virt_addr) {
    uint64_t v = (uint64_t)(uintptr_t)virt_addr;
    WB_ASSERT(v >= g_hhdm_offset);
    return v - g_hhdm_offset;
}

static inline void bitmap_set(uint64_t frame) {
    g_pmm_bitmap[frame / 8] |= (uint8_t)(1U << (frame % 8));
}

static inline void bitmap_clear(uint64_t frame) {
    g_pmm_bitmap[frame / 8] &= (uint8_t)~(1U << (frame % 8));
}

static inline bool bitmap_test(uint64_t frame) {
    return (g_pmm_bitmap[frame / 8] & (uint8_t)(1U << (frame % 8))) != 0;
}

static void pmm_reserve_range(uint64_t phys_start, uint64_t length) {
    uint64_t start_frame = WB_ALIGN_DOWN(phys_start, WB_PAGE_SIZE) / WB_PAGE_SIZE;
    uint64_t end_frame = WB_ALIGN_UP(phys_start + length, WB_PAGE_SIZE) / WB_PAGE_SIZE;

    if (end_frame > g_total_pages) {
        end_frame = g_total_pages;
    }

    for (uint64_t f = start_frame; f < end_frame; f++) {
        if (!bitmap_test(f)) {
            bitmap_set(f);
            if (g_free_pages > 0) {
                g_free_pages--;
            }
        }
    }
}

static void pmm_free_range(uint64_t phys_start, uint64_t length) {
    uint64_t start_frame = WB_ALIGN_UP(phys_start, WB_PAGE_SIZE) / WB_PAGE_SIZE;
    uint64_t end_frame = WB_ALIGN_DOWN(phys_start + length, WB_PAGE_SIZE) / WB_PAGE_SIZE;

    if (end_frame > g_total_pages) {
        end_frame = g_total_pages;
    }

    for (uint64_t f = start_frame; f < end_frame; f++) {
        if (bitmap_test(f)) {
            bitmap_clear(f);
            g_free_pages++;
        }
    }
}

void pmm_init(const wb_boot_info_t *boot_info) {
    WB_ASSERT(boot_info != NULL);
    WB_ASSERT(boot_info->memmap_count > 0);

    g_hhdm_offset = boot_info->hhdm_offset;
    g_highest_phys = 0;

    for (uint32_t i = 0; i < boot_info->memmap_count; i++) {
        const wb_memmap_entry_t *e = &boot_info->memmap[i];
        if (e->type == WB_MEMMAP_USABLE) {
            uint64_t top = e->base + e->length;
            if (top > g_highest_phys) {
                g_highest_phys = top;
            }
        }
    }

    WB_ASSERT(g_highest_phys > WB_PAGE_SIZE);

    g_total_pages = g_highest_phys / WB_PAGE_SIZE;
    g_bitmap_size_bytes = WB_ALIGN_UP((g_total_pages + 7) / 8, WB_PAGE_SIZE);

    uint64_t bitmap_phys = 0;
    uint64_t k_start = boot_info->kernel_phys_base;
    uint64_t k_end = boot_info->kernel_phys_base + boot_info->kernel_size;

    /* Find a usable region for the bitmap that doesn't overlap frame 0 or the kernel */
    for (uint32_t i = 0; i < boot_info->memmap_count; i++) {
        const wb_memmap_entry_t *e = &boot_info->memmap[i];
        if (e->type != WB_MEMMAP_USABLE) {
            continue;
        }

        uint64_t cand_start = WB_ALIGN_UP(e->base, WB_PAGE_SIZE);
        if (cand_start == 0) {
            cand_start = WB_PAGE_SIZE;
        }
        uint64_t reg_end = WB_ALIGN_DOWN(e->base + e->length, WB_PAGE_SIZE);

        /* Skip past kernel if it overlaps this region */
        if (cand_start < k_end && (cand_start + g_bitmap_size_bytes) > k_start) {
            cand_start = WB_ALIGN_UP(k_end, WB_PAGE_SIZE);
        }

        if (cand_start + g_bitmap_size_bytes <= reg_end) {
            bitmap_phys = cand_start;
            break;
        }
    }

    WB_ASSERT(bitmap_phys != 0);

    g_pmm_bitmap = (uint8_t *)mm_phys_to_virt(bitmap_phys);
    kmemset(g_pmm_bitmap, 0xFF, g_bitmap_size_bytes);
    g_free_pages = 0;

    /* Mark usable regions as free */
    for (uint32_t i = 0; i < boot_info->memmap_count; i++) {
        const wb_memmap_entry_t *e = &boot_info->memmap[i];
        if (e->type == WB_MEMMAP_USABLE) {
            pmm_free_range(e->base, e->length);
        }
    }

    /* Re-reserve frame 0, kernel image, and bitmap */
    pmm_reserve_range(0, WB_PAGE_SIZE);
    if (boot_info->kernel_size > 0) {
        pmm_reserve_range(boot_info->kernel_phys_base, boot_info->kernel_size);
    }
    pmm_reserve_range(bitmap_phys, g_bitmap_size_bytes);

    if (boot_info->dtb_phys_addr != 0) {
        pmm_reserve_range(boot_info->dtb_phys_addr, 64 * 1024);
    }

    g_search_hint = 1;

    printk_log(WB_LOG_INFO, "PMM: %lu total pages (%lu MiB), %lu free pages, bitmap at 0x%lx\n",
               g_total_pages, (g_total_pages * WB_PAGE_SIZE) / (1024 * 1024),
               g_free_pages, bitmap_phys);
}

uint64_t pmm_alloc_page(void) {
    if (g_free_pages == 0 || !g_pmm_bitmap) {
        return 0;
    }

    for (uint64_t pass = 0; pass < 2; pass++) {
        uint64_t start = (pass == 0) ? g_search_hint : 1;
        uint64_t end = (pass == 0) ? g_total_pages : g_search_hint;

        for (uint64_t f = start; f < end; f++) {
            if (!bitmap_test(f)) {
                bitmap_set(f);
                g_free_pages--;
                g_search_hint = f + 1;
                if (g_search_hint >= g_total_pages) {
                    g_search_hint = 1;
                }
                uint64_t phys = f * WB_PAGE_SIZE;
                kmemset(mm_phys_to_virt(phys), 0, WB_PAGE_SIZE);
                return phys;
            }
        }
    }

    return 0;
}

uint64_t pmm_alloc_pages(size_t count) {
    if (count == 0) {
        return 0;
    }
    if (count == 1) {
        return pmm_alloc_page();
    }
    if (g_free_pages < count || !g_pmm_bitmap) {
        return 0;
    }

    uint64_t run = 0;
    uint64_t start_frame = 1;
    for (uint64_t f = 1; f < g_total_pages; f++) {
        if (!bitmap_test(f)) {
            if (run == 0) {
                start_frame = f;
            }
            run++;
            if (run == count) {
                for (uint64_t k = 0; k < count; k++) {
                    bitmap_set(start_frame + k);
                }
                g_free_pages -= count;
                uint64_t phys = start_frame * WB_PAGE_SIZE;
                kmemset(mm_phys_to_virt(phys), 0, count * WB_PAGE_SIZE);
                return phys;
            }
        } else {
            run = 0;
        }
    }

    return 0;
}

bool pmm_free_page(uint64_t phys_addr) {
    if ((phys_addr & (WB_PAGE_SIZE - 1)) != 0) {
        return false;
    }

    uint64_t frame = phys_addr / WB_PAGE_SIZE;
    if (frame == 0 || frame >= g_total_pages) {
        return false;
    }

    if (!bitmap_test(frame)) {
        /* Double free detected */
        return false;
    }

    bitmap_clear(frame);
    g_free_pages++;
    if (frame < g_search_hint) {
        g_search_hint = frame;
    }
    return true;
}

void pmm_get_stats(wb_pmm_stats_t *stats_out) {
    if (!stats_out) {
        return;
    }
    stats_out->total_pages = g_total_pages;
    stats_out->free_pages = g_free_pages;
    stats_out->reserved_pages = g_total_pages - g_free_pages;
    stats_out->highest_phys_addr = g_highest_phys;
}
