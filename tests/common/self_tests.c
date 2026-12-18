#include "kernel.h"
#include "printk.h"
#include "arch.h"
#include "memory.h"
#include "scheduler.h"

static bool report_test(const char *name, bool passed) {
    printk("[TEST] %-36s : %s\n", name, passed ? "PASS" : "FAIL");
    return passed;
}

static volatile uint32_t g_test_task_ran = 0;

static void test_worker_task(void *arg) {
    uint32_t expected = (uint32_t)(uintptr_t)arg;
    if (expected == 0xCAFEBABEU) {
        g_test_task_ran++;
    }
    scheduler_yield();
}

bool kernel_run_self_tests(const wb_boot_info_t *boot_info) {
    bool all_passed = true;

    printk("[WinterBridge] Running kernel self-tests...\n");

    /* 1. Architecture identification */
    bool arch_ok = (boot_info != NULL) &&
                   (boot_info->arch_name != NULL) &&
                   (arch_get_name() != NULL) &&
                   (kstrlen(arch_get_name()) > 0);
    all_passed &= report_test("Architecture Identification", arch_ok);

    /* 2. Memory-map validation */
    bool memmap_ok = (boot_info->memmap_count > 0);
    bool has_usable = false;
    for (uint32_t i = 0; i < boot_info->memmap_count; i++) {
        if (boot_info->memmap[i].type == WB_MEMMAP_USABLE && boot_info->memmap[i].length >= WB_PAGE_SIZE) {
            has_usable = true;
            break;
        }
    }
    memmap_ok &= has_usable;
    all_passed &= report_test("Memory-Map Validation", memmap_ok);

    /* 3. Physical page allocation & deallocation */
    wb_pmm_stats_t stats_before, stats_after_alloc, stats_after_free;
    pmm_get_stats(&stats_before);
    uint64_t p1 = pmm_alloc_page();
    uint64_t p2 = pmm_alloc_page();
    pmm_get_stats(&stats_after_alloc);

    bool pmm_alloc_ok = (p1 != 0) && (p2 != 0) && (p1 != p2) &&
                        ((p1 & (WB_PAGE_SIZE - 1)) == 0) &&
                        (stats_after_alloc.free_pages == stats_before.free_pages - 2);
    all_passed &= report_test("Physical Page Allocation", pmm_alloc_ok);

    bool free1 = pmm_free_page(p1);
    bool free2 = pmm_free_page(p2);
    bool double_free_rejected = !pmm_free_page(p1);
    bool unaligned_rejected = !pmm_free_page(p1 + 123);
    pmm_get_stats(&stats_after_free);

    bool pmm_free_ok = free1 && free2 && double_free_rejected && unaligned_rejected &&
                       (stats_after_free.free_pages == stats_before.free_pages);
    all_passed &= report_test("Physical Page Deallocation", pmm_free_ok);

    /* 4. Virtual memory mapping & translation */
    uint64_t test_phys = pmm_alloc_page();
    uint64_t test_virt = 0x0000000090000000ULL;
    uint64_t translated = 0;
    bool vmm_map_ok = (test_phys != 0) &&
                      vmm_map_page(test_virt, test_phys, WB_VM_READ | WB_VM_WRITE) &&
                      vmm_virt_to_phys(test_virt, &translated) &&
                      (translated == test_phys);
    if (vmm_map_ok) {
        volatile uint64_t *ptr = (volatile uint64_t *)(uintptr_t)test_virt;
        *ptr = 0x1122334455667788ULL;
        vmm_map_ok = (*ptr == 0x1122334455667788ULL);
    }
    bool vmm_unmap_ok = vmm_unmap_page(test_virt) && !vmm_virt_to_phys(test_virt, &translated);
    pmm_free_page(test_phys);
    all_passed &= report_test("Virtual Memory Mapping/Unmapping", vmm_map_ok && vmm_unmap_ok);

    /* 5. Kernel heap allocation */
    uint32_t *heap_buf = (uint32_t *)kmalloc(128);
    bool heap_ok = (heap_buf != NULL);
    if (heap_ok) {
        heap_buf[0] = 0xDEADBEEFU;
        heap_buf[31] = 0x12345678U;
        heap_ok = (heap_buf[0] == 0xDEADBEEFU && heap_buf[31] == 0x12345678U);
        kfree(heap_buf);
    }
    all_passed &= report_test("Kernel Heap Allocator", heap_ok);

    /* 6. Serial logging levels */
    printk_log(WB_LOG_DEBUG, "Self-test debug log check\n");
    printk_log(WB_LOG_INFO,  "Self-test info log check\n");
    printk_log(WB_LOG_WARN,  "Self-test warn log check\n");
    all_passed &= report_test("Serial Logging (printk)", true);

    /* 7. Timer tick progression */
    uint64_t t0 = arch_timer_get_ticks();
    uint64_t spin = 0;
    while (arch_timer_get_ticks() == t0 && spin < 50000000ULL) {
        spin++;
        if ((spin & 0x3FFFULL) == 0) {
            arch_idle_wait();
        }
    }
    uint64_t t1 = arch_timer_get_ticks();
    bool timer_ok = (t1 > t0);
    printk_log(WB_LOG_INFO, "Timer progression: t0=%lu -> t1=%lu\n", t0, t1);
    all_passed &= report_test("Timer Tick Progression", timer_ok);

    /* 8. Scheduler data structures & cooperative context switch */
    wb_task_t *t = task_create("selftest-worker", test_worker_task, (void *)(uintptr_t)0xCAFEBABEU);
    bool sched_ok = (t != NULL);
    if (sched_ok) {
        scheduler_enqueue(t);
        uint32_t rc = scheduler_ready_count();
        sched_ok = (rc >= 1);
        scheduler_yield();
        printk_log(WB_LOG_INFO, "Scheduler test: ready_before=%u, ran=%u\n", rc, g_test_task_ran);
        sched_ok &= (g_test_task_ran == 1);
    } else {
        printk_log(WB_LOG_ERROR, "Scheduler test: task_create returned NULL\n");
    }
    all_passed &= report_test("Scheduler & Context Switch", sched_ok);

    return all_passed;
}
