/*
 * Copyright (C) 2026 pdnguyen of HCMC University of Technology VNU-HCM
 */

/* LamiaAtrium release
 * Source Code License Grant: The authors hereby grant to Licensee
 * personal permission to use and modify the Licensed Source Code
 * for the sole purpose of studying while attending the course CO2018.
 */

#include "queue.h"
#include "sched.h"
#include <pthread.h>

#include <stdlib.h>
#include <stdio.h>
static struct queue_t ready_queue;
static struct queue_t run_queue;
static pthread_mutex_t queue_lock;

static struct queue_t running_list;
#ifdef MLQ_SCHED
static struct queue_t mlq_ready_queue[MAX_PRIO];
static int slot[MAX_PRIO];
#endif

int queue_empty(void) {
	int ret;

	pthread_mutex_lock(&queue_lock);
#ifdef MLQ_SCHED
	unsigned long prio;
	for (prio = 0; prio < MAX_PRIO; prio++) {
		if (!empty(&mlq_ready_queue[prio])) {
			pthread_mutex_unlock(&queue_lock);
			return -1;
		}
	}
#endif
	ret = (empty(&ready_queue) && empty(&run_queue));
	pthread_mutex_unlock(&queue_lock);
	return ret;
}

void init_scheduler(void) {
#ifdef MLQ_SCHED
	int i;

	for (i = 0; i < MAX_PRIO; i++) {
		mlq_ready_queue[i].size = 0;
		slot[i] = MAX_PRIO - i; 
	}
#endif
	ready_queue.size = 0;
	run_queue.size = 0;
	running_list.size = 0;
	pthread_mutex_init(&queue_lock, NULL);
}

void finish_scheduler(void) {
	pthread_mutex_destroy(&queue_lock);
}

#ifdef MLQ_SCHED
/* 
 *  Stateful design for routine calling
 *  based on the priority and our MLQ policy
 *  We implement stateful here using transition technique
 *  State representation   prio = 0 .. MAX_PRIO, curr_slot = 0..(MAX_PRIO - prio)
 */
struct pcb_t * get_mlq_proc(void) {
	struct pcb_t * proc = NULL;
	int i;
	int has_proc = 0;

	pthread_mutex_lock(&queue_lock);
	/*TODO: get a process from PRIORITY [ready_queue].
	 *      It worth to protect by a mechanism.
	 * */
	for (i = 0; i < MAX_PRIO; i++) {
		if (!empty(&mlq_ready_queue[i])) {
			has_proc = 1;
			if (slot[i] > 0) {
				proc = dequeue(&mlq_ready_queue[i]);
				slot[i]--;
				break;
			}
		}
	}

	if (proc == NULL && has_proc == 1) {
		for (i = 0; i < MAX_PRIO; i++) {
			slot[i] = MAX_PRIO - i;
		}
		for (i = 0; i < MAX_PRIO; i++) {
			if (!empty(&mlq_ready_queue[i]) && slot[i] > 0) {
				proc = dequeue(&mlq_ready_queue[i]);
				slot[i]--;
				break;
			}
		}
	}

	if (proc != NULL) {
		enqueue(&running_list, proc);
	}
	pthread_mutex_unlock(&queue_lock);

	return proc;	
}

void put_mlq_proc(struct pcb_t * proc) {
	if (proc == NULL) {
		return;
	}
	if (proc->prio >= MAX_PRIO) {
		return;
	}

	pthread_mutex_lock(&queue_lock);
	if (proc->krnl != NULL) {
		proc->krnl->ready_queue = &ready_queue;
		proc->krnl->mlq_ready_queue = mlq_ready_queue;
		proc->krnl->running_list = &running_list;
	}
	purgequeue(&running_list, proc);
	enqueue(&mlq_ready_queue[proc->prio], proc);
	pthread_mutex_unlock(&queue_lock);
}

void add_mlq_proc(struct pcb_t * proc) {
	if (proc == NULL) {
		return;
	}
	if (proc->prio >= MAX_PRIO) {
		return;
	}

	pthread_mutex_lock(&queue_lock);
	if (proc->krnl != NULL) {
		proc->krnl->ready_queue = &ready_queue;
		proc->krnl->mlq_ready_queue = mlq_ready_queue;
		proc->krnl->running_list = &running_list;
	}
	enqueue(&mlq_ready_queue[proc->prio], proc);
	pthread_mutex_unlock(&queue_lock);	
}

struct pcb_t * get_proc(void) {
	return get_mlq_proc();
}

void put_proc(struct pcb_t * proc) {
	return put_mlq_proc(proc);
}

void add_proc(struct pcb_t * proc) {
	return add_mlq_proc(proc);
}
#else
struct pcb_t * get_proc(void) {
	struct pcb_t * proc = NULL;

	pthread_mutex_lock(&queue_lock);
	if (!empty(&ready_queue)) {
		proc = dequeue(&ready_queue);
	} else if (!empty(&run_queue)) {
		proc = dequeue(&run_queue);
	}
	if (proc != NULL) {
		enqueue(&running_list, proc);
	}
	pthread_mutex_unlock(&queue_lock);

	return proc;
}

void put_proc(struct pcb_t * proc) {
	if (proc == NULL) {
		return;
	}

	pthread_mutex_lock(&queue_lock);
	if (proc->krnl != NULL) {
		proc->krnl->ready_queue = &ready_queue;
		proc->krnl->running_list = &running_list;
	}
	purgequeue(&running_list, proc);
	enqueue(&run_queue, proc);
	pthread_mutex_unlock(&queue_lock);
}

void add_proc(struct pcb_t * proc) {
	if (proc == NULL) {
		return;
	}

	pthread_mutex_lock(&queue_lock);
	if (proc->krnl != NULL) {
		proc->krnl->ready_queue = &ready_queue;
		proc->krnl->running_list = &running_list;
	}
	enqueue(&ready_queue, proc);
	pthread_mutex_unlock(&queue_lock);	
}
#endif

void finish_proc(struct pcb_t * proc) {
	if (proc == NULL) {
		return;
	}

	pthread_mutex_lock(&queue_lock);
	purgequeue(&running_list, proc);
	pthread_mutex_unlock(&queue_lock);
}

struct pcb_t * find_running_proc(struct krnl_t * krnl, uint32_t pid) {
	struct pcb_t * proc = NULL;
	int i;

	if (krnl == NULL) {
		return NULL;
	}

	pthread_mutex_lock(&queue_lock);
	if (krnl->running_list != NULL) {
		for (i = 0; i < krnl->running_list->size; i++) {
			if (krnl->running_list->proc[i] != NULL &&
			    krnl->running_list->proc[i]->pid == pid) {
				proc = krnl->running_list->proc[i];
				break;
			}
		}
	}
	pthread_mutex_unlock(&queue_lock);

	return proc;
}
