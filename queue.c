/*
 * queue.c
 *
 * Definition of the queue structure and implemenation of its API functions.
 *
 */

#include "queue.h"
#include <stdlib.h>
#include <assert.h>

struct _fifo_queue {

    node_item_t * head;
    node_item_t * tail;
    unsigned capacity;
    unsigned count;
    struct thread ** owner;


};

void node_init(node_item_t * node, int id)
{
    assert(node);
    node->id = id;
    node->inQueue = false;
    node->next = NULL;
}

bool node_in_queue(node_item_t * node)
{
    assert(node);
    return node->inQueue;
}

fifo_queue_t * queue_create(unsigned capacity)
{
    if (capacity == 0){
        return NULL;
    }
    
    fifo_queue_t* queue = malloc(sizeof(fifo_queue_t));
    if (queue){
        queue->head = NULL;
        queue->tail = NULL;
        queue->capacity = capacity;
        queue->count = 0;
        return queue;
    }
    else{
        return NULL;
    }
}

void queue_destroy(fifo_queue_t * queue)
{
    assert(queue);
    assert(queue->count == 0);
    free(queue);
}

node_item_t * queue_pop(fifo_queue_t * queue)
{
    assert(queue);

    if(queue->count == 0){
        return NULL;
    }
    else if (queue->count == 1){
        queue->head = NULL;
    }
    
    node_item_t * returned_node = queue->tail;
    queue->count -= 1;
    queue->tail = queue->tail->next;
    returned_node->inQueue = false;
    return returned_node;
}

node_item_t * queue_top(fifo_queue_t * queue){
    assert(queue);
    if (queue->count == 0){
        return NULL;
    }
    return queue->tail;
}

int queue_push(fifo_queue_t * queue, node_item_t * node)
{
    assert(queue);
    assert(node);
    // make sure we aren't enqueuing a node that already belongs to another queue.
    assert(!node_in_queue(node));
    if (queue->count == queue->capacity){
        return -1;
    }
    else if (queue->count == 0){
        queue->head = node;
        queue->tail = node;
    }
    else{
        queue->head->next = node;
        queue->head = node;
    }
    node->inQueue = true;
    queue->count += 1;

    return 0;
}

node_item_t * queue_remove(fifo_queue_t * queue, int id)
{
    assert(queue);
    if (queue->count == 0){
        return NULL;
    }
    node_item_t * curr = queue->tail;
    node_item_t * return_node = NULL;
    if (curr->id == id){
        return queue_pop(queue);
    }

    while(curr->next != NULL){
        if (curr->next->id == id){
            return_node = curr->next;
            curr->next = curr->next->next;
            queue->count -= 1;
            if (return_node == queue->head){
                queue->head = curr;
            }
            return_node->inQueue = false;
            return return_node;
        }
        curr = curr->next;
    }

    return NULL;
}


int queue_count(fifo_queue_t * queue)
{
    assert(queue);
    return queue->count;
}


void * queue_get_owner(fifo_queue_t * queue){
    assert(queue);
    if (queue->owner == NULL) return NULL; 
    return (*queue->owner);    
}

void queue_set_owner(fifo_queue_t * queue, void * owner){
    assert(queue);
    queue->owner = owner;
}
