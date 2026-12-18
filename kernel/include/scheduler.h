#ifndef WINTERBRIDGE_SCHEDULER_H
#define WINTERBRIDGE_SCHEDULER_H

#include "types.h"

#define WB_MAX_TASK_NAME 32
#define WB_TASK_STACK_SIZE (16 * 1024)

typedef enum {
    WB_TASK_UNUSED  = 0,
    WB_TASK_READY   = 1,
    WB_TASK_RUNNING = 2,
    WB_TASK_BLOCKED = 3,
    WB_TASK_ZOMBIE  = 4
} wb_task_state_t;

/* Architecture-independent CPU context storage (large enough for both x86_64 and AArch64 callee-saved regs) */
struct wb_cpu_context {
    uint64_t regs[16];
    uint64_t sp;
    uint64_t pc;
};

typedef void (*wb_task_entry_t)(void *arg);

typedef struct wb_task {
    uint32_t id;
    char name[WB_MAX_TASK_NAME];
    wb_task_state_t state;
    wb_task_entry_t entry;
    void *arg;
    uint8_t *stack_base;
    uint64_t stack_size;
    struct wb_cpu_context context;
    struct wb_task *next;
} wb_task_t;

void scheduler_init(void);
wb_task_t *task_create(const char *name, wb_task_entry_t entry, void *arg);
void scheduler_enqueue(wb_task_t *task);
wb_task_t *scheduler_dequeue(void);
void scheduler_yield(void);
wb_task_t *scheduler_current(void);
uint32_t scheduler_ready_count(void);
uint32_t scheduler_total_tasks(void);

#endif /* WINTERBRIDGE_SCHEDULER_H */
