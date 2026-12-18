#ifndef BEE_TASK_H
#define BEE_TASK_H
#include <stdint.h>
#define TASK_MAX 16
#define TASK_READY 1
#define TASK_RUNNING 2
#define TASK_DONE 3
#define TASK_KILLED 4

typedef struct {
    uint32_t id;
    uint8_t state;
    uint64_t progress;
    uint64_t limit;
    char name[24];
} task_info_t;

void task_init(void);
int task_spawn_counter(const char *name, uint64_t steps);
int task_kill(uint32_t id);
void task_yield(void);
int task_snapshot(task_info_t *out, int capacity);
#endif
