#ifndef GMU_KERNEL_SYNC_H
#define GMU_KERNEL_SYNC_H

#include <stdint.h>
#include <stddef.h>
#include "sched/thread.h"

/* Magic signatures for object validation */
#define WAIT_QUEUE_MAGIC  0x57414954 /* 'WAIT' */
#define MUTEX_MAGIC       0x4D555458 /* 'MUTX' */
#define SEMAPHORE_MAGIC   0x53454D41 /* 'SEMA' */

/* ========================================================================= */
/* 1. Generic Thread Wait Queue                                              */
/* ========================================================================= */

struct wait_queue {
    uint32_t      magic;         /* WAIT_QUEUE_MAGIC */
    const char   *name;          /* Human-readable debug name */
    thread_t     *head;          /* Head of FIFO wait list */
    thread_t     *tail;          /* Tail of FIFO wait list */
    uint32_t      count;         /* Number of blocked waiting threads */
    uint32_t      _pad;          /* Alignment pad to 64-bit boundary */
};

int       wait_queue_init(wait_queue_t *wq, const char *name);
int       wait_queue_enqueue(wait_queue_t *wq, thread_t *thread);
thread_t *wait_queue_dequeue(wait_queue_t *wq);
int       wait_queue_remove(wait_queue_t *wq, thread_t *thread);
int       wait_queue_wake_one(wait_queue_t *wq);
int       wait_queue_wake_all(wait_queue_t *wq);
int       wait_queue_count(const wait_queue_t *wq);
int       wait_queue_validate_links(const wait_queue_t *wq);

/* ========================================================================= */
/* 2. Blocking Mutex with Ownership Enforcement & Direct Handoff             */
/* ========================================================================= */

typedef enum {
    MUTEX_TYPE_NORMAL = 0,       /* Recursive locking returns THREAD_ERR_RECURSIVE */
    MUTEX_TYPE_RECURSIVE = 1     /* Recursive locking supported with recursion_count */
} mutex_type_t;

typedef struct mutex {
    uint32_t      magic;           /* MUTEX_MAGIC */
    const char   *name;            /* Mutex debug name */
    thread_t     *owner;           /* Owning thread (NULL if unlocked) */
    uint32_t      owner_tid;       /* Owning TID (0 if unlocked) */
    uint32_t      locked;          /* 0 = unlocked, 1 = locked */
    uint32_t      type;            /* mutex_type_t */
    uint32_t      recursion_count; /* Lock acquisition depth */
    uint32_t      _pad;            /* Alignment pad */
    wait_queue_t  wait_queue;      /* FIFO wait queue for contending threads */
} mutex_t;

int       mutex_init(mutex_t *m, const char *name);
int       mutex_init_recursive(mutex_t *m, const char *name);
int       mutex_lock(mutex_t *m);
int       mutex_try_lock(mutex_t *m);
int       mutex_unlock(mutex_t *m);
int       mutex_is_locked(const mutex_t *m);
thread_t *mutex_get_owner(const mutex_t *m);
uint32_t  mutex_get_owner_tid(const mutex_t *m);
int       mutex_waiters_count(const mutex_t *m);

/* ========================================================================= */
/* 3. Bounded Counting Semaphore with Direct Token Handoff                   */
/* ========================================================================= */

typedef struct semaphore {
    uint32_t      magic;         /* SEMAPHORE_MAGIC */
    const char   *name;          /* Semaphore debug name */
    int32_t       count;         /* Current available permits (>= 0) */
    int32_t       max_count;     /* Maximum allowed permits bound */
    wait_queue_t  wait_queue;    /* FIFO wait queue for waiting threads */
} semaphore_t;

int       semaphore_init(semaphore_t *s, const char *name, int32_t initial_count, int32_t max_count);
int       semaphore_wait(semaphore_t *s);
int       semaphore_try_wait(semaphore_t *s);
int       semaphore_post(semaphore_t *s);
int32_t   semaphore_get_count(const semaphore_t *s);
int       semaphore_waiters_count(const semaphore_t *s);

/* ========================================================================= */
/* 4. Live In-Kernel Verification Telemetry Structures                       */
/* ========================================================================= */

#define SYNC_MAX_STEPS 32

typedef struct {
    int      contention_verified;
    int      direct_handoff_verified;
    int      anti_barging_verified;
    int      non_owner_rejected;
    int      recursive_verified;
    int      ownership_held_zero;
    int      step_count;
    uint32_t step_tids[SYNC_MAX_STEPS];
    int      step_events[SYNC_MAX_STEPS];
} sync_mutex_test_result_t;

int sync_run_mutex_test(sync_mutex_test_result_t *out_res);

typedef struct {
    int      blocking_wait_verified;
    int      token_handoff_verified;
    int      bound_overflow_rejected;
    int      token_conservation_verified;
    int      step_count;
    uint32_t step_tids[SYNC_MAX_STEPS];
    int      step_events[SYNC_MAX_STEPS];
} sync_sem_test_result_t;

int sync_run_semaphore_test(sync_sem_test_result_t *out_res);

typedef struct {
    int      preemption_under_sync_verified;
    int      pipeline_items_verified;
    int      no_lost_wakeups;
    int      all_threads_reaped;
    int      preempt_ticks_observed;
} sync_combined_test_result_t;

int sync_run_combined_test(sync_combined_test_result_t *out_res);

#endif /* GMU_KERNEL_SYNC_H */
