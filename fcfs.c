/*
 * fcfs.c
 *
 * Implementation of a first-come first-served scheduler.
 * Becomes round-robin once preemption is enabled.
 */

#include "ut369.h"
#include "queue.h"
#include "thread.h"
#include "schedule.h"
#include <stdlib.h>
#include <assert.h>

static fifo_queue_t * ready_queue = NULL;

int 
fcfs_init(void)
{
    ready_queue = queue_create(THREAD_MAX_THREADS - 1);
    if (ready_queue != NULL) {
        return 0;
    }
    else {
        return THREAD_NOMEMORY;
    }
}

int
fcfs_enqueue(struct thread * thread)
{
    int result = queue_push(ready_queue, thread);
    if (result == -1){
        return THREAD_NOMORE;
    }
    return 0;
}

struct thread *
fcfs_dequeue(void)
{
    struct thread * result = queue_pop(ready_queue);
    if (!result){
        return NULL;
    }
    return result;
}

struct thread *
fcfs_remove(Tid tid)
{
    struct thread * result = queue_remove(ready_queue, tid);
    if (!result){
        return NULL;
    }
    return result;
}

void
fcfs_destroy(void)
{
    queue_destroy(ready_queue);
    ready_queue = NULL;
}