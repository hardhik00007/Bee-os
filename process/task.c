#include <stdint.h>
#include <stddef.h>
#include "task.h"
#include "kstring.h"
#include "pmm.h"

#define TASK_STACK_SIZE (16 * 1024)
#define TASK_STACK_MAGIC 0xBEE57ACCA11ULL

typedef void (*task_entry_t)(void *argument);
typedef struct {
    task_info_t info;
    uint64_t saved_rsp;
    void *stack_allocation;
    task_entry_t entry;
    void *argument;
    uint8_t used;
} task_t;

static task_t tasks[TASK_MAX];
static uint32_t next_id = 1;
static int current_index;
static int schedule_cursor;

extern void arch_context_switch(uint64_t *old_rsp, uint64_t new_rsp);
static void task_bootstrap(void) __attribute__((noreturn));
static void task_exit(void) __attribute__((noreturn));

static void counter_entry(void *argument) {
    task_t *task = (task_t *)argument;
    while (task->info.progress < task->info.limit) {
        ++task->info.progress;
        task_yield();
    }
}

void task_init(void) {
    kmemset(tasks, 0, sizeof(tasks));
    next_id = 2;
    current_index = 0;
    schedule_cursor = 0;
    tasks[0].used = 1;
    tasks[0].info.id = 1;
    tasks[0].info.state = TASK_RUNNING;
    kstrcpy(tasks[0].info.name, "shell");
}

static void reap_finished_tasks(void) {
    for (int i = 1; i < TASK_MAX; ++i) {
        if (i != current_index && tasks[i].used &&
            (tasks[i].info.state == TASK_DONE || tasks[i].info.state == TASK_KILLED) &&
            tasks[i].stack_allocation) {
            kfree(tasks[i].stack_allocation);
            tasks[i].stack_allocation = 0;
            tasks[i].saved_rsp = 0;
        }
    }
}

int task_spawn_counter(const char *name, uint64_t steps) {
    if (!name || !*name || steps == 0) return -1;
    int slot = -1;
    for (int i = 1; i < TASK_MAX; ++i) {
        if (!tasks[i].used ||
            ((tasks[i].info.state == TASK_DONE || tasks[i].info.state == TASK_KILLED) && !tasks[i].stack_allocation)) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return -1;

    void *stack = kmalloc(TASK_STACK_SIZE);
    if (!stack) return -1;

    task_t *task = &tasks[slot];
    kmemset(task, 0, sizeof(*task));
    task->used = 1;
    task->info.id = next_id++;
    task->info.state = TASK_READY;
    task->info.limit = steps;
    size_t length = kstrlen(name);
    if (length >= sizeof(task->info.name)) length = sizeof(task->info.name) - 1;
    kmemcpy(task->info.name, name, length);
    task->info.name[length] = '\0';
    task->stack_allocation = stack;
    task->entry = counter_entry;
    task->argument = task;

    uintptr_t top = (uintptr_t)stack + TASK_STACK_SIZE;
    top = (top & ~(uintptr_t)0xF) - 8;
    uint64_t *frame = (uint64_t *)(top - 7 * sizeof(uint64_t));
    frame[0] = 0; /* r15 */
    frame[1] = 0; /* r14 */
    frame[2] = 0; /* r13 */
    frame[3] = 0; /* r12 */
    frame[4] = 0; /* rbx */
    frame[5] = 0; /* rbp */
    frame[6] = (uint64_t)(uintptr_t)task_bootstrap;
    task->saved_rsp = (uint64_t)(uintptr_t)frame;
    return (int)task->info.id;
}

int task_kill(uint32_t id) {
    for (int i = 1; i < TASK_MAX; ++i) {
        if (tasks[i].used && tasks[i].info.id == id && tasks[i].info.state == TASK_READY) {
            /* A READY task is not executing on this single-core scheduler. */
            tasks[i].info.state = TASK_KILLED;
            if (tasks[i].stack_allocation) {
                kfree(tasks[i].stack_allocation);
                tasks[i].stack_allocation = 0;
                tasks[i].saved_rsp = 0;
            }
            return 1;
        }
    }
    return 0;
}

void task_yield(void) {
    int previous = current_index;
    if (tasks[previous].info.state == TASK_RUNNING) tasks[previous].info.state = TASK_READY;

    int next = -1;
    for (int step = 1; step <= TASK_MAX; ++step) {
        int candidate = (schedule_cursor + step) % TASK_MAX;
        if (tasks[candidate].used && tasks[candidate].info.state == TASK_READY) {
            next = candidate;
            break;
        }
    }

    if (next < 0 || next == previous) {
        if (tasks[previous].info.state == TASK_READY)
            tasks[previous].info.state = TASK_RUNNING;
        schedule_cursor = previous;
        reap_finished_tasks();
        if (tasks[previous].info.state != TASK_RUNNING) {
            /* A completed task must never resurrect itself. */
            for (;;) __asm__ volatile ("hlt");
        }
        return;
    }

    tasks[next].info.state = TASK_RUNNING;
    schedule_cursor = next;
    current_index = next;
    arch_context_switch(&tasks[previous].saved_rsp, tasks[next].saved_rsp);
    /* This point is reached when this task is scheduled again. */
    reap_finished_tasks();
}

static void task_bootstrap(void) {
    task_t *task = &tasks[current_index];
    task->entry(task->argument);
    task_exit();
}

static void task_exit(void) {
    tasks[current_index].info.state = TASK_DONE;
    for (;;) task_yield();
}

int task_snapshot(task_info_t *out, int capacity) {
    int count = 0;
    for (int i = 0; i < TASK_MAX; ++i) {
        if (tasks[i].used) {
            if (out && count < capacity) out[count] = tasks[i].info;
            ++count;
        }
    }
    return count;
}
