/*
 * thread.c
 *
 * Implementation of the threading library.
 */

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "ut369.h"
#include "queue.h"
#include "thread.h"
#include "schedule.h"
#include "interrupt.h"

/* TODO: put your global variables here */
enum {
	THREAD_READY = 0,
	THREAD_RUNNING = 1,
	THREAD_DEAD = 2,
	THREAD_ZOMBIE = 3,
	THREAD_BLOCKED = 4,
};

static struct thread * running_thread;
static struct thread * caller_thread;
static struct thread * threads[THREAD_MAX_THREADS];


/**************************************************************************
 * Cooperative threads: Refer to ut369.h and this file for the detailed 
 *                      descriptions of the functions you need to implement. 
 **************************************************************************/

/* Initialize the thread subsystem */
void
thread_init(void)
{
	//set all values of threads to null
	for (int i = 0; i < THREAD_MAX_THREADS; i++){
		threads[i] = NULL;
	}
	//make initial thread
	struct thread * initial_thread = malloc(sizeof(struct thread));
	
	initial_thread->state = THREAD_RUNNING;
	initial_thread->id = 0;
	ucontext_t context = { 0 };
	int err = getcontext(&context);
	assert(!err);
	initial_thread->context = context;
	initial_thread->inQueue = false;
	initial_thread->queue = NULL;
	initial_thread->wait_queue = queue_create(THREAD_MAX_THREADS);
	initial_thread->next = NULL;
	initial_thread->exit_code = 0;
	initial_thread->stack_pointer = NULL;
	running_thread = initial_thread;
	threads[0] = initial_thread;
	queue_set_owner(initial_thread->wait_queue, &threads[0]);
	
	interrupt_on();

}

/* Returns the tid of the current running thread. */
Tid
thread_id(void)
{
	return running_thread->id;
}

/* Return the thread structure of the thread with identifier tid, or NULL if 
 * does not exist. Used by thread_yield and thread_wait's placeholder 
 * implementation.
 */
static struct thread * 
thread_get(Tid tid)
{	

	if (tid < 0 || tid >= THREAD_MAX_THREADS){
		return false;
	}
	return threads[tid];
}

/* Return whether the thread with identifier tid is runnable.
 * Used by thread_yield and thread_wait's placeholder implementation
 */
static bool
thread_runnable(Tid tid)
{
	struct thread * result = thread_get(tid);
	if (!result){
		return false;
	}
	int state = result->state;
	return (state == THREAD_READY || state == THREAD_RUNNING || state == THREAD_DEAD);
}

/* Context switch to the next thread. Used by thread_yield. */
static void
thread_switch(struct thread * next)
{
	volatile int first_time = 1;
	//save the current context
	ucontext_t context = { 0 };
	int enabled = interrupt_off();
	int err = getcontext(&context);
	assert(!err);
	
	if (first_time){
		first_time = 0;
		if (running_thread->state == THREAD_RUNNING)
			running_thread->state = THREAD_READY;
	
		running_thread->context = context;
		caller_thread = running_thread;

		//change running thread 
		struct thread * next_thread = threads[next->id];
		if (next_thread->state == THREAD_READY){
			next_thread->state = THREAD_RUNNING;
		}
		running_thread = next_thread;
		interrupt_set(enabled);
		setcontext(&(next_thread->context));
	}
	else{
		//first check if the last thread needs cleanup
		if (caller_thread->state == THREAD_ZOMBIE){
			free(caller_thread->stack_pointer);
			caller_thread->stack_pointer = NULL;

		}
		//A killed thread calls exit on itself
		if (running_thread->state == THREAD_DEAD){
			
			thread_exit(THREAD_KILLED);
		}
		interrupt_set(enabled);
	}
}

/* Voluntarily pauses the execution of current thread and invokes scheduler
 * to switch to another thread.
 */
Tid
thread_yield(Tid want_tid)
{
	struct thread * next_thread = NULL;
	int enabled = interrupt_off();
	if (want_tid == thread_id()){
		interrupt_set(enabled);
		return running_thread->id;
	}
	else if (want_tid == THREAD_ANY){
		next_thread = scheduler->dequeue();
		if (next_thread == NULL){
			interrupt_set(enabled);
			return THREAD_NONE;
		}
		want_tid = next_thread->id;
	}
	else{
		next_thread = scheduler->remove(want_tid);
	}
	
	if (next_thread == NULL){
		interrupt_set(enabled);
		return THREAD_INVALID;
	}
	if (thread_runnable(thread_id())) {
		/* current thread is still runnable, add it to ready queue */
		scheduler->enqueue(thread_get(thread_id()));
	}
	thread_switch(next_thread);
	interrupt_set(enabled);
	return want_tid;
}

/* Fully clean up a thread structure and make its tid available for reuse.
 * Used by thread_wait's placeholder implementation
 */
static void
thread_destroy(struct thread * dead)
{
	threads[dead->id] = NULL;
	if (dead != NULL){
		if (dead->wait_queue) {
        	queue_destroy(dead->wait_queue);
        	dead->wait_queue = NULL;
    	}
		free(dead);
	}
}

/* New thread starts by calling thread_stub. The arguments to thread_stub are
 * the thread_main() function, and one argument to the thread_main() function. 
 */
static void
thread_stub(int (*thread_main)(void *), void *arg)
{
	int enabled = interrupt_off();
	//first check if the last thread needs cleanup
	if (caller_thread->state == THREAD_ZOMBIE){
		free(caller_thread->stack_pointer);
		caller_thread->stack_pointer = NULL;

	}
	//A killed thread calls exit on itself
	if (running_thread->state == THREAD_DEAD){
		thread_exit(THREAD_KILLED);
	}
	interrupt_on();
	int ret = thread_main(arg); // call thread_main() function with arg
	interrupt_set(enabled);
	thread_exit(ret);
}

Tid
thread_create(int (*fn)(void *), void *parg)
{
	volatile int first_time = 1;
	
	//initialise its context
	ucontext_t context = {0};
	
	int enabled = interrupt_off();
	int err = getcontext(&context);
	assert(!err);
	//interrupt_set(enabled);
	if (first_time){
		first_time = 0;
		// allocate memory for the new thread
		struct thread * new_thread = malloc(sizeof(struct thread));
		
		//modify its context//
		//allocate a per thread stack and get the pointers to its top
		void * new_stack;
		int ret = posix_memalign(&new_stack, 16, THREAD_MIN_STACK);
		if (ret != 0){
			free(new_stack);
			free(new_thread);
			return THREAD_NOMEMORY;
		}
		// change argument registers to fn and parg
		context.uc_mcontext.gregs[REG_RDI] = (long long int)fn;
		context.uc_mcontext.gregs[REG_RSI] = (long long int)parg;

		

		void * sp = (char*)new_stack + THREAD_MIN_STACK;
		sp = (char*)sp - sizeof(void*);
		//set the top of the stack to contain the old instruction pointer
		*(void**)sp = (void*)context.uc_mcontext.gregs[REG_RIP];


		//set the context stack pointer to point to the new stack
		context.uc_mcontext.gregs[REG_RSP] = (long long int)sp;


		//change program counter to stub function
		context.uc_mcontext.gregs[REG_RIP] = (long long int)thread_stub;

		//initialise the rest of the thread//
		
		//int enabled = interrupt_off();
		// find the earliest open tid
		Tid smallest_id = -1;
		for (int i = 0; i < THREAD_MAX_THREADS; i++) {
			if (threads[i] == NULL) {
				smallest_id = i;
				break;
			}
		}
		
		interrupt_set(enabled);
		if (smallest_id == -1){
			free(new_stack);
			free(new_thread);
			return THREAD_NOMORE;
		}
		new_thread->context = context;
		new_thread->id = smallest_id;
		new_thread->state = THREAD_READY;
		new_thread->stack_pointer = new_stack;
		new_thread->inQueue = false;
		new_thread->queue = NULL;
		new_thread->wait_queue = queue_create(THREAD_MAX_THREADS);
		new_thread->next = NULL;
		new_thread->exit_code = 0;
		enabled = interrupt_off();
		// add the thread to the threads list
		threads[smallest_id] = new_thread;
		queue_set_owner(new_thread->wait_queue, &threads[smallest_id]);
		err = scheduler->enqueue(new_thread);
		assert(!err);
		//add the thread to the ready queue//
		interrupt_set(enabled);
		return smallest_id;
	}
	else{
		interrupt_set(enabled);
		return 0;
	}
	
}

Tid
thread_kill(Tid tid)
{
	int enabled = interrupt_off();
	if (tid == running_thread->id || thread_get(tid) == NULL){
		interrupt_set(enabled);
		return THREAD_INVALID;
	}
	if (threads[tid]->state == THREAD_ZOMBIE || threads[tid]->state == THREAD_DEAD){
		interrupt_set(enabled);
		return tid;
	}
	if (threads[tid]->queue != NULL){
		queue_remove(threads[tid]->queue, tid);
		threads[tid]->queue = NULL;
		scheduler->enqueue(threads[tid]);
	}
	threads[tid]->state = THREAD_DEAD;
	interrupt_set(enabled);
	return tid;
}

void
thread_exit(int exit_code)
{
	int enabled = interrupt_off();
	running_thread->state = THREAD_ZOMBIE;
	running_thread->exit_code = exit_code;
	int waiters = queue_count(running_thread->wait_queue);
    if (waiters > 0) {
        running_thread->had_waiters_at_exit = true; 
        thread_wakeup(running_thread->wait_queue, 1);
    }
	
	Tid next = thread_yield(THREAD_ANY);
	
	if (next == THREAD_NONE){
		ut369_exit(exit_code);
	}
	interrupt_set(enabled);
}

/* Clean-up logic to unload the threading system. Used by ut369.c. You may 
 * assume all threads are either freed or in the zombie state when this is 
 * called.
 */
void
thread_end(void)
{
	for (int i = 0; i < THREAD_MAX_THREADS; i ++){
		if (threads[i]){
			free(threads[i]->stack_pointer);
			queue_destroy(threads[i]->wait_queue);
			free(threads[i]);
	}
}
}

/**************************************************************************
 * Preemptive threads: Refer to ut369.h for the detailed descriptions of 
 *                     the functions you need to implement. 
 **************************************************************************/

Tid
thread_wait(Tid tid, int *exit_code)
{
	struct thread *target = threads[tid];
	if (tid == thread_id() || thread_get(tid) == NULL || tid < 0 || tid >= THREAD_MAX_THREADS) {
		return THREAD_INVALID;
	}
	int enabled = interrupt_off();
	 if (target->state == THREAD_ZOMBIE) {
        if (target->had_waiters_at_exit) {
            
            interrupt_set(enabled);
            return THREAD_INVALID;
        } else {
            
            if (exit_code) *exit_code = target->exit_code;
            thread_destroy(target);  
            interrupt_set(enabled);
            return tid;
        }
    }

	int ret = thread_sleep(target->wait_queue);
	if (ret == THREAD_DEADLOCK || ret == THREAD_NONE){
		return ret;
	}

	if (exit_code != NULL){
		*exit_code = target->exit_code; 
	}
	interrupt_set(enabled);
	return tid;
	
}

Tid
thread_sleep(fifo_queue_t *queue)
{
	assert(!interrupt_enabled());
	if (queue == NULL){
		return THREAD_INVALID;
	}

	fifo_queue_t * curr_queue = queue;
	struct thread * curr_owner = queue_get_owner(queue);
	while (curr_owner && curr_owner->state == THREAD_BLOCKED){
		if (curr_owner->queue == NULL)
    		break;
		curr_queue = curr_owner->queue;
		curr_owner = queue_get_owner(curr_queue);
	}
	if (curr_owner == running_thread){
		return THREAD_DEADLOCK;
	}

	struct thread * scheduled = scheduler->dequeue();
	if (scheduled == NULL){
		return THREAD_NONE;
	}
	
	running_thread->state = THREAD_BLOCKED;
	queue_push(queue, running_thread);
	running_thread->queue = queue;
	thread_switch(scheduled);

	return scheduled->id;
}

/* When the 'all' parameter is 1, wake up all threads waiting in the queue.
 * returns whether a thread was woken up on not. 
 */
int
thread_wakeup(fifo_queue_t *queue, int all)
{
	assert(!interrupt_enabled());
	if (queue == NULL){
		return 0;
	}
	int num_awoken = 0;
	if (all == 0){
		struct thread * awoken = queue_pop(queue);
		if (awoken != NULL){
			num_awoken = 1;
			awoken->state = THREAD_READY;
			awoken->queue = NULL;
			scheduler->enqueue(awoken);
		}
	}
	else{
		struct thread * awoken = queue_pop(queue);
		while (awoken != NULL){
			num_awoken ++;
			awoken->state = THREAD_READY;
			awoken->queue = NULL;
			scheduler->enqueue(awoken);
			awoken = queue_pop(queue);
		}
	}
	return num_awoken;
}

struct lock {
	int flag;
	fifo_queue_t * queue;
	int num_cv;
	struct thread * owner;
};

struct lock *
lock_create()
{
	struct lock *lock = malloc(sizeof(struct lock));
	lock->flag = 0;
	lock->queue = queue_create(THREAD_MAX_THREADS);
	queue_set_owner(lock->queue, &lock->owner);
	lock->num_cv = 0;
	lock->owner = NULL;
	return lock;
}

void
lock_destroy(struct lock *lock)
{
	assert(lock != NULL);
	assert(lock->flag == 0 && lock->num_cv == 0);
	queue_destroy(lock->queue);
	free(lock);
}

int
lock_acquire(struct lock *lock)
{
	int enabled = interrupt_off();
	assert(lock != NULL);
	while (lock->flag != 0){
		int ret = thread_sleep(lock->queue);
		if (ret < 0){
			interrupt_set(enabled);
			return ret;
		}
	}
	lock->flag = 1;
	lock->owner = running_thread;
	queue_set_owner(lock->queue, &lock->owner);
	interrupt_set(enabled);
	return 0;
}

void
lock_release(struct lock *lock)
{
	int enabled = interrupt_off();
	assert(lock != NULL);
	assert(lock->owner == running_thread);
	lock->flag = 0;
	lock->owner = NULL;
	thread_wakeup(lock->queue, 0);
	interrupt_set(enabled);
}

struct cv {
	fifo_queue_t * queue;
	struct lock * lock;
};

struct cv *
cv_create(struct lock *lock)
{
	int enabled = interrupt_off();
	struct cv *cv;
	assert(lock != NULL);
	cv = malloc(sizeof(struct cv));
	cv->lock = lock;
	cv->queue = queue_create(THREAD_MAX_THREADS);
	queue_set_owner(cv->queue, &cv->lock->owner);
	lock->num_cv ++;
	interrupt_set(enabled);
	return cv;
}

void
cv_destroy(struct cv *cv)
{
	int enabled = interrupt_off();
	assert(cv);
	assert(queue_count(cv->queue)== 0);
	cv->lock->num_cv --;
	queue_destroy(cv->queue);
	free(cv);
	
	interrupt_set(enabled);
}

int
cv_wait(struct cv *cv)
{
	int enabled = interrupt_off();
	assert(cv != NULL);
	assert(cv->lock->owner == running_thread);
	lock_release(cv->lock);
	int ret = thread_sleep(cv->queue);
	if (ret < 0){
		interrupt_set(enabled);
		return ret;
	}
	ret = lock_acquire(cv->lock);
	if (ret < 0){
		return ret;
	}
	queue_set_owner(cv->queue, &cv->lock->owner);
		
	interrupt_set(enabled);
	return 0;
}

void cv_signal(struct cv *cv)
{
	int enabled = interrupt_off();
	assert(cv != NULL);
	thread_wakeup(cv->queue, 0);
	interrupt_set(enabled);
}

void cv_broadcast(struct cv *cv)
{
	int enabled = interrupt_off();
	assert(cv != NULL);
	thread_wakeup(cv->queue, 1);
	interrupt_set(enabled);
}
