#include "scheduler.h"
#include "memory.h"
#include "arch.h"
#include "printk.h"
#include "kernel.h"

static wb_task_t g_idle_task;
static wb_task_t *g_current_task = NULL;
static wb_task_t *g_ready_head = NULL;
static wb_task_t *g_ready_tail = NULL;
static uint32_t g_ready_count = 0;
static uint32_t g_total_tasks = 0;

void scheduler_init(void) {
    kmemset(&g_idle_task, 0, sizeof(g_idle_task));
    g_idle_task.id = 0;
    const char *idle_name = "kernel-idle";
    for (size_t i = 0; idle_name[i] != '\0' && i < WB_MAX_TASK_NAME - 1; i++) {
        g_idle_task.name[i] = idle_name[i];
    }
    g_idle_task.state = WB_TASK_RUNNING;

    g_current_task = &g_idle_task;
    g_ready_head = NULL;
    g_ready_tail = NULL;
    g_ready_count = 0;
    g_total_tasks = 1;

    printk_log(WB_LOG_INFO, "Scheduler: Cooperative round-robin foundation ready\n");
}

void scheduler_enqueue(wb_task_t *task) {
    WB_ASSERT(task != NULL);
    task->state = WB_TASK_READY;
    task->next = NULL;

    if (!g_ready_tail) {
        g_ready_head = task;
        g_ready_tail = task;
    } else {
        g_ready_tail->next = task;
        g_ready_tail = task;
    }
    g_ready_count++;
    if (task->id >= g_total_tasks) {
        g_total_tasks = task->id + 1;
    }
}

wb_task_t *scheduler_dequeue(void) {
    if (!g_ready_head) {
        return NULL;
    }
    wb_task_t *task = g_ready_head;
    g_ready_head = task->next;
    if (!g_ready_head) {
        g_ready_tail = NULL;
    }
    task->next = NULL;
    g_ready_count--;
    return task;
}

void scheduler_yield(void) {
    wb_task_t *next = scheduler_dequeue();
    if (!next) {
        return;
    }

    wb_task_t *prev = g_current_task;
    if (prev && prev->state == WB_TASK_RUNNING) {
        scheduler_enqueue(prev);
    }

    next->state = WB_TASK_RUNNING;
    g_current_task = next;
    arch_context_switch(&prev->context, &next->context);
}

wb_task_t *scheduler_current(void) {
    return g_current_task;
}

uint32_t scheduler_ready_count(void) {
    return g_ready_count;
}

uint32_t scheduler_total_tasks(void) {
    return g_total_tasks;
}
