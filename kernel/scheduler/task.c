#include "scheduler.h"
#include "memory.h"
#include "arch.h"
#include "kernel.h"

static uint32_t g_next_task_id = 1;

static void task_trampoline(void) {
    wb_task_t *cur = scheduler_current();
    WB_ASSERT(cur != NULL);
    if (cur->entry) {
        cur->entry(cur->arg);
    }
    cur->state = WB_TASK_ZOMBIE;
    scheduler_yield();
    for (;;) {
        arch_idle_wait();
    }
}

wb_task_t *task_create(const char *name, wb_task_entry_t entry, void *arg) {
    wb_task_t *task = (wb_task_t *)kmalloc(sizeof(wb_task_t));
    if (!task) {
        return NULL;
    }
    kmemset(task, 0, sizeof(wb_task_t));

    uint8_t *stack = (uint8_t *)kmalloc(WB_TASK_STACK_SIZE);
    if (!stack) {
        kfree(task);
        return NULL;
    }
    kmemset(stack, 0, WB_TASK_STACK_SIZE);

    task->id = g_next_task_id++;
    task->state = WB_TASK_READY;
    task->entry = entry;
    task->arg = arg;
    task->stack_base = stack;
    task->stack_size = WB_TASK_STACK_SIZE;
    task->next = NULL;

    if (name) {
        size_t i = 0;
        while (i < WB_MAX_TASK_NAME - 1 && name[i] != '\0') {
            task->name[i] = name[i];
            i++;
        }
        task->name[i] = '\0';
    }

    uint64_t stack_top = (uint64_t)(uintptr_t)(stack + WB_TASK_STACK_SIZE);
    stack_top = WB_ALIGN_DOWN(stack_top, 16);
    arch_context_init(&task->context, (uint64_t)(uintptr_t)task_trampoline, stack_top);

    return task;
}
