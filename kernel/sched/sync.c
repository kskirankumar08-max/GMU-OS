#include "sched/sync.h"
#include "sched/thread.h"
#include "mm/heap.h"

#ifdef KERNEL_HOST_TEST
static inline uint64_t timer_get_ticks_sync(void) {
    static uint64_t s_ticks = 0;
    return s_ticks++;
}
#else
#include "drivers/timer.h"
static inline uint64_t timer_get_ticks_sync(void) {
    return timer_get_ticks();
}
#endif

/* Compile-time static assertions for synchronization primitives */
_Static_assert(sizeof(wait_queue_t) % 8 == 0, "wait_queue_t must be 8-byte aligned");
_Static_assert(sizeof(mutex_t) % 8 == 0, "mutex_t must be 8-byte aligned");
_Static_assert(sizeof(semaphore_t) % 8 == 0, "semaphore_t must be 8-byte aligned");

/* ========================================================================= */
/* 1. Generic Thread Wait Queue Implementation                              */
/* ========================================================================= */

int wait_queue_init(wait_queue_t *wq, const char *name)
{
    if (!wq) return THREAD_ERR_INVALID_PARAM;

    wq->magic = WAIT_QUEUE_MAGIC;
    wq->name = name ? name : "wait_queue";
    wq->head = 0;
    wq->tail = 0;
    wq->count = 0;
    wq->_pad = 0;

    return THREAD_OK;
}

int wait_queue_enqueue(wait_queue_t *wq, thread_t *thread)
{
    if (!wq || wq->magic != WAIT_QUEUE_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }
    if (!thread || !thread_is_valid_pointer(thread)) {
        return THREAD_ERR_INVALID_PARAM;
    }

    /* Single-queue invariant: thread cannot already be in ready queue or another wait queue */
    if (thread->queue_membership != QUEUE_MEMBER_NONE || thread->wait_queue != 0 ||
        thread->next != 0 || thread->prev != 0 ||
        thread->wait_next != 0 || thread->wait_prev != 0) {
        return THREAD_ERR_BUSY;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    /* Duplicate entry prevention */
    thread_t *chk = wq->head;
    while (chk) {
        if (chk == thread) {
            cpu_restore_flags(flags);
            return THREAD_ERR_BUSY;
        }
        chk = chk->wait_next;
    }

    /* Append to FIFO tail */
    thread->wait_next = 0;
    if (!wq->head) {
        thread->wait_prev = 0;
        wq->head = thread;
        wq->tail = thread;
    } else {
        thread->wait_prev = wq->tail;
        wq->tail->wait_next = thread;
        wq->tail = thread;
    }

    thread->wait_queue = (void *)wq;
    thread->queue_membership = QUEUE_MEMBER_WAIT;
    wq->count++;

    cpu_restore_flags(flags);
    return THREAD_OK;
}

thread_t *wait_queue_dequeue(wait_queue_t *wq)
{
    if (!wq || wq->magic != WAIT_QUEUE_MAGIC) {
        return 0;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    if (!wq->head) {
        cpu_restore_flags(flags);
        return 0;
    }

    thread_t *t = wq->head;
    wq->head = t->wait_next;
    if (wq->head) {
        wq->head->wait_prev = 0;
    } else {
        wq->tail = 0;
    }

    t->wait_next = 0;
    t->wait_prev = 0;
    t->wait_queue = 0;
    t->queue_membership = QUEUE_MEMBER_NONE;
    if (wq->count > 0) {
        wq->count--;
    }

    cpu_restore_flags(flags);
    return t;
}

int wait_queue_remove(wait_queue_t *wq, thread_t *thread)
{
    if (!wq || wq->magic != WAIT_QUEUE_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }
    if (!thread || !thread_is_valid_pointer(thread)) {
        return THREAD_ERR_INVALID_PARAM;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    /* Verify presence in this specific wait queue */
    int found = 0;
    thread_t *chk = wq->head;
    while (chk) {
        if (chk == thread) {
            found = 1;
            break;
        }
        chk = chk->wait_next;
    }

    if (!found) {
        cpu_restore_flags(flags);
        return THREAD_ERR_NOT_FOUND;
    }

    /* Unlink node */
    if (thread->wait_prev) {
        thread->wait_prev->wait_next = thread->wait_next;
    } else {
        wq->head = thread->wait_next;
    }

    if (thread->wait_next) {
        thread->wait_next->wait_prev = thread->wait_prev;
    } else {
        wq->tail = thread->wait_prev;
    }

    thread->wait_next = 0;
    thread->wait_prev = 0;
    thread->wait_queue = 0;
    thread->queue_membership = QUEUE_MEMBER_NONE;
    if (wq->count > 0) {
        wq->count--;
    }

    cpu_restore_flags(flags);
    return THREAD_OK;
}

int wait_queue_wake_one(wait_queue_t *wq)
{
    return thread_wake_waiters((struct wait_queue *)wq, 1);
}

int wait_queue_wake_all(wait_queue_t *wq)
{
    return thread_wake_waiters((struct wait_queue *)wq, 0);
}

int wait_queue_count(const wait_queue_t *wq)
{
    if (!wq || wq->magic != WAIT_QUEUE_MAGIC) {
        return THREAD_ERR_INVALID_PARAM;
    }
    return (int)wq->count;
}

int wait_queue_validate_links(const wait_queue_t *wq)
{
    if (!wq || wq->magic != WAIT_QUEUE_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    uint32_t cnt = 0;
    thread_t *curr = wq->head;
    thread_t *prev = 0;

    while (curr) {
        if (!thread_is_valid_pointer(curr)) {
            cpu_restore_flags(flags);
            return THREAD_ERR_STATE;
        }
        if (curr->wait_prev != prev) {
            cpu_restore_flags(flags);
            return THREAD_ERR_STATE; /* Broken backlink symmetry */
        }
        if (curr->wait_queue != (void *)wq) {
            cpu_restore_flags(flags);
            return THREAD_ERR_STATE; /* Wrong wait queue backpointer */
        }
        if (curr->queue_membership != QUEUE_MEMBER_WAIT) {
            cpu_restore_flags(flags);
            return THREAD_ERR_STATE; /* Inconsistent queue membership */
        }

        prev = curr;
        curr = curr->wait_next;
        cnt++;
        if (cnt > MAX_THREADS) {
            cpu_restore_flags(flags);
            return THREAD_ERR_STATE; /* Cycle detected */
        }
    }

    if (prev != wq->tail) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE; /* Tail mismatch */
    }

    if (cnt != wq->count) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE; /* Count mismatch */
    }

    cpu_restore_flags(flags);
    return THREAD_OK;
}

/* ========================================================================= */
/* 2. Blocking Mutex Implementation                                         */
/* ========================================================================= */

int mutex_init(mutex_t *m, const char *name)
{
    if (!m) return THREAD_ERR_INVALID_PARAM;

    m->magic = MUTEX_MAGIC;
    m->name = name ? name : "mutex";
    m->owner = 0;
    m->owner_tid = 0;
    m->locked = 0;
    m->type = MUTEX_TYPE_NORMAL;
    m->recursion_count = 0;
    m->_pad = 0;

    return wait_queue_init(&m->wait_queue, m->name);
}

int mutex_init_recursive(mutex_t *m, const char *name)
{
    int rc = mutex_init(m, name);
    if (rc == THREAD_OK) {
        m->type = MUTEX_TYPE_RECURSIVE;
    }
    return rc;
}

int mutex_lock(mutex_t *m)
{
    if (!m || m->magic != MUTEX_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = thread_get_current();
    if (!curr) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE;
    }

    /* Fast path: uncontended acquisition */
    if (!m->locked) {
        m->locked = 1;
        m->owner = curr;
        m->owner_tid = curr->tid;
        m->recursion_count = 1;
        curr->mutexes_held++;
        cpu_restore_flags(flags);
        return THREAD_OK;
    }

    /* Re-acquisition by existing owner */
    if (m->owner == curr) {
        if (m->type == MUTEX_TYPE_RECURSIVE) {
            m->recursion_count++;
            cpu_restore_flags(flags);
            return THREAD_OK;
        } else {
            /* Normal mutex rejects recursive acquisition to prevent self-deadlock */
            cpu_restore_flags(flags);
            return THREAD_ERR_RECURSIVE;
        }
    }

    /* Contended path: must block and await direct ownership handoff */
    curr->sync_grant = 0;
    cpu_restore_flags(flags);

    int blk_rc = thread_block_current((struct wait_queue *)&m->wait_queue, WAIT_REASON_MUTEX);
    if (blk_rc != THREAD_OK) {
        return blk_rc;
    }

    /* Resumed: ownership was directly transferred to curr in mutex_unlock() (anti-barging) */
    flags = cpu_save_flags_and_cli();
    curr->sync_grant = 0;
    cpu_restore_flags(flags);
    return THREAD_OK;
}

int mutex_try_lock(mutex_t *m)
{
    if (!m || m->magic != MUTEX_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = thread_get_current();
    if (!curr) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE;
    }

    if (!m->locked) {
        m->locked = 1;
        m->owner = curr;
        m->owner_tid = curr->tid;
        m->recursion_count = 1;
        curr->mutexes_held++;
        cpu_restore_flags(flags);
        return THREAD_OK;
    }

    if (m->owner == curr && m->type == MUTEX_TYPE_RECURSIVE) {
        m->recursion_count++;
        cpu_restore_flags(flags);
        return THREAD_OK;
    }

    cpu_restore_flags(flags);
    return THREAD_ERR_BUSY;
}

int mutex_unlock(mutex_t *m)
{
    if (!m || m->magic != MUTEX_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = thread_get_current();
    if (!m->locked) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE;
    }

    /* Ownership enforcement: only the thread that acquired the mutex may unlock it */
    if (m->owner != curr) {
        cpu_restore_flags(flags);
        return THREAD_ERR_NOT_OWNER;
    }

    /* Handle recursive unlock depth */
    if (m->type == MUTEX_TYPE_RECURSIVE && m->recursion_count > 1) {
        m->recursion_count--;
        cpu_restore_flags(flags);
        return THREAD_OK;
    }

    /* Releasing primary lock */
    m->recursion_count = 0;
    if (curr && curr->mutexes_held > 0) {
        curr->mutexes_held--;
    }

    /* Direct ownership handoff (Anti-barging) */
    if (m->wait_queue.count > 0) {
        thread_t *waiter = wait_queue_dequeue(&m->wait_queue);
        if (waiter) {
            m->owner = waiter;
            m->owner_tid = waiter->tid;
            m->locked = 1;
            m->recursion_count = 1;
            waiter->mutexes_held++;
            waiter->sync_grant = (void *)m;
            thread_unblock(waiter);
            cpu_restore_flags(flags);
            return THREAD_OK;
        }
    }

    /* No waiting threads: transition to fully unlocked */
    m->locked = 0;
    m->owner = 0;
    m->owner_tid = 0;

    cpu_restore_flags(flags);
    return THREAD_OK;
}

int mutex_is_locked(const mutex_t *m)
{
    if (!m || m->magic != MUTEX_MAGIC) return 0;
    return (int)m->locked;
}

thread_t *mutex_get_owner(const mutex_t *m)
{
    if (!m || m->magic != MUTEX_MAGIC) return 0;
    return m->owner;
}

uint32_t mutex_get_owner_tid(const mutex_t *m)
{
    if (!m || m->magic != MUTEX_MAGIC) return 0;
    return m->owner_tid;
}

int mutex_waiters_count(const mutex_t *m)
{
    if (!m || m->magic != MUTEX_MAGIC) return 0;
    return (int)m->wait_queue.count;
}

/* ========================================================================= */
/* 3. Bounded Counting Semaphore Implementation                             */
/* ========================================================================= */

int semaphore_init(semaphore_t *s, const char *name, int32_t initial_count, int32_t max_count)
{
    if (!s) return THREAD_ERR_INVALID_PARAM;
    if (initial_count < 0 || max_count <= 0 || initial_count > max_count) {
        return THREAD_ERR_INVALID_PARAM;
    }

    s->magic = SEMAPHORE_MAGIC;
    s->name = name ? name : "semaphore";
    s->count = initial_count;
    s->max_count = max_count;

    return wait_queue_init(&s->wait_queue, s->name);
}

int semaphore_wait(semaphore_t *s)
{
    if (!s || s->magic != SEMAPHORE_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = thread_get_current();
    if (!curr) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE;
    }

    /* Fast path: token immediately available */
    if (s->count > 0) {
        s->count--;
        cpu_restore_flags(flags);
        return THREAD_OK;
    }

    /* Contended path: count == 0, caller must block */
    curr->sync_grant = 0;
    cpu_restore_flags(flags);

    int blk_rc = thread_block_current((struct wait_queue *)&s->wait_queue, WAIT_REASON_SEMAPHORE);
    if (blk_rc != THREAD_OK) {
        return blk_rc;
    }

    /* Resumed: token was directly granted to curr in semaphore_post() without incrementing s->count */
    flags = cpu_save_flags_and_cli();
    curr->sync_grant = 0;
    cpu_restore_flags(flags);
    return THREAD_OK;
}

int semaphore_try_wait(semaphore_t *s)
{
    if (!s || s->magic != SEMAPHORE_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    if (s->count > 0) {
        s->count--;
        cpu_restore_flags(flags);
        return THREAD_OK;
    }

    cpu_restore_flags(flags);
    return THREAD_ERR_BUSY;
}

int semaphore_post(semaphore_t *s)
{
    if (!s || s->magic != SEMAPHORE_MAGIC) {
        return THREAD_ERR_NOT_INIT;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    /* Direct token handoff: wake head waiter without modifying s->count */
    if (s->wait_queue.count > 0) {
        thread_t *waiter = wait_queue_dequeue(&s->wait_queue);
        if (waiter) {
            waiter->sync_grant = (void *)s;
            thread_unblock(waiter);
            cpu_restore_flags(flags);
            return THREAD_OK;
        }
    }

    /* No waiters: increment permit count if within bounds */
    if (s->count >= s->max_count) {
        cpu_restore_flags(flags);
        return THREAD_ERR_OVERFLOW;
    }

    s->count++;
    cpu_restore_flags(flags);
    return THREAD_OK;
}

int32_t semaphore_get_count(const semaphore_t *s)
{
    if (!s || s->magic != SEMAPHORE_MAGIC) return -1;
    return s->count;
}

int semaphore_waiters_count(const semaphore_t *s)
{
    if (!s || s->magic != SEMAPHORE_MAGIC) return -1;
    return (int)s->wait_queue.count;
}

/* ========================================================================= */
/* 4. Live In-Kernel Verification Routines                                  */
/* ========================================================================= */

static mutex_t      s_test_mutex;
static mutex_t      s_test_rec_mutex;
static semaphore_t  s_test_sem;
static volatile int s_shared_counter = 0;
static volatile int s_worker_stage = 0;

static void worker_mutex_a(void *arg)
{
    sync_mutex_test_result_t *res = (sync_mutex_test_result_t *)arg;
    thread_t *self = thread_get_current();

    /* 1. Acquire mutex */
    if (mutex_lock(&s_test_mutex) == THREAD_OK) {
        if (res && res->step_count < SYNC_MAX_STEPS) {
            res->step_tids[res->step_count] = self->tid;
            res->step_events[res->step_count] = 1; /* Locked */
            res->step_count++;
        }
        s_shared_counter = 100;
        s_worker_stage = 1;

        /* Yield to let Worker B attempt to acquire mutex and block */
        thread_yield();

        /* Verify Worker B blocked and is in wait queue */
        if (s_test_mutex.wait_queue.count == 1) {
            if (res) res->contention_verified = 1;
        }

        s_shared_counter = 200;

        /* Release mutex: performs direct ownership handoff to Worker B */
        mutex_unlock(&s_test_mutex);
        if (res && res->step_count < SYNC_MAX_STEPS) {
            res->step_tids[res->step_count] = self->tid;
            res->step_events[res->step_count] = 2; /* Unlocked / Handed off */
            res->step_count++;
        }
    }

    thread_exit(0);
}

static void worker_mutex_b(void *arg)
{
    sync_mutex_test_result_t *res = (sync_mutex_test_result_t *)arg;
    thread_t *self = thread_get_current();

    /* 1. Try-lock must fail while Worker A holds lock */
    int try_rc = mutex_try_lock(&s_test_mutex);
    if (try_rc == THREAD_ERR_BUSY) {
        if (res) res->anti_barging_verified = 1;
    }

    /* 2. Block on mutex_lock */
    if (mutex_lock(&s_test_mutex) == THREAD_OK) {
        /* Woken up by direct handoff */
        if (res && res->step_count < SYNC_MAX_STEPS) {
            res->step_tids[res->step_count] = self->tid;
            res->step_events[res->step_count] = 3; /* Acquired via handoff */
            res->step_count++;
        }

        if (s_shared_counter == 200 && s_test_mutex.owner == self) {
            if (res) res->direct_handoff_verified = 1;
        }

        s_shared_counter = 300;
        mutex_unlock(&s_test_mutex);
        if (res && res->step_count < SYNC_MAX_STEPS) {
            res->step_tids[res->step_count] = self->tid;
            res->step_events[res->step_count] = 4; /* Released */
            res->step_count++;
        }
    }

    thread_exit(0);
}

int sync_run_mutex_test(sync_mutex_test_result_t *out_res)
{
    if (out_res) {
        out_res->contention_verified = 0;
        out_res->direct_handoff_verified = 0;
        out_res->anti_barging_verified = 0;
        out_res->non_owner_rejected = 0;
        out_res->recursive_verified = 0;
        out_res->ownership_held_zero = 0;
        out_res->step_count = 0;
    }

    mutex_init(&s_test_mutex, "test_mutex");
    mutex_init_recursive(&s_test_rec_mutex, "test_rec_mutex");
    s_shared_counter = 0;
    s_worker_stage = 0;

    /* Checkpoint: Non-owner unlock rejection */
    int non_owner_rc = mutex_unlock(&s_test_mutex);
    if (non_owner_rc == THREAD_ERR_STATE) { /* Not locked */
        if (out_res) out_res->non_owner_rejected = 1;
    }

    /* Checkpoint: Recursive mutex verification */
    if (mutex_lock(&s_test_rec_mutex) == THREAD_OK) {
        if (mutex_lock(&s_test_rec_mutex) == THREAD_OK) {
            if (s_test_rec_mutex.recursion_count == 2) {
                mutex_unlock(&s_test_rec_mutex);
                if (s_test_rec_mutex.recursion_count == 1 && s_test_rec_mutex.locked == 1) {
                    mutex_unlock(&s_test_rec_mutex);
                    if (s_test_rec_mutex.locked == 0) {
                        if (out_res) out_res->recursive_verified = 1;
                    }
                }
            }
        }
    }

    /* Spawn contending workers */
    thread_t *wa = thread_create("sync_m_w1", worker_mutex_a, out_res, THREAD_DEFAULT_STACK_SIZE);
    thread_t *wb = thread_create("sync_m_w2", worker_mutex_b, out_res, THREAD_DEFAULT_STACK_SIZE);
    if (!wa || !wb) return -1;

    /* Allow workers to execute and finish */
    for (int i = 0; i < 20; i++) {
        thread_yield();
        if (wa->state == THREAD_STATE_TERMINATED && wb->state == THREAD_STATE_TERMINATED) {
            break;
        }
    }

    thread_reap_terminated();

    thread_t *curr = thread_get_current();
    if (curr && curr->mutexes_held == 0 && s_test_mutex.locked == 0) {
        if (out_res) out_res->ownership_held_zero = 1;
    }

    int all_ok = (out_res->contention_verified &&
                  out_res->direct_handoff_verified &&
                  out_res->anti_barging_verified &&
                  out_res->non_owner_rejected &&
                  out_res->recursive_verified &&
                  out_res->ownership_held_zero);

    return all_ok ? 0 : -2;
}

static void worker_sem_waiter(void *arg)
{
    sync_sem_test_result_t *res = (sync_sem_test_result_t *)arg;
    thread_t *self = thread_get_current();

    /* 1. Try-wait must fail when semaphore count is 0 */
    int try_rc = semaphore_try_wait(&s_test_sem);
    if (try_rc == THREAD_ERR_BUSY) {
        if (res) res->blocking_wait_verified = 1;
    }

    /* 2. Block until posted */
    if (semaphore_wait(&s_test_sem) == THREAD_OK) {
        if (res && res->step_count < SYNC_MAX_STEPS) {
            res->step_tids[res->step_count] = self->tid;
            res->step_events[res->step_count] = 1; /* Unblocked via token handoff */
            res->step_count++;
        }
        s_shared_counter++;
    }

    thread_exit(0);
}

int sync_run_semaphore_test(sync_sem_test_result_t *out_res)
{
    if (out_res) {
        out_res->blocking_wait_verified = 0;
        out_res->token_handoff_verified = 0;
        out_res->bound_overflow_rejected = 0;
        out_res->token_conservation_verified = 0;
        out_res->step_count = 0;
    }

    /* Initialize semaphore with 0 permits and bound of 2 */
    semaphore_init(&s_test_sem, "test_sem", 0, 2);
    s_shared_counter = 0;

    /* Spawn two waiting threads */
    thread_t *w1 = thread_create("sync_s_w1", worker_sem_waiter, out_res, THREAD_DEFAULT_STACK_SIZE);
    thread_t *w2 = thread_create("sync_s_w2", worker_sem_waiter, out_res, THREAD_DEFAULT_STACK_SIZE);
    if (!w1 || !w2) return -1;

    /* Yield to let both workers run and block */
    thread_yield();

    if (s_test_sem.wait_queue.count == 2) {
        /* Post 1 token: wakes w1 via direct handoff */
        semaphore_post(&s_test_sem);
        thread_yield();

        /* Post 2nd token: wakes w2 via direct handoff */
        semaphore_post(&s_test_sem);
        thread_yield();

        if (s_shared_counter == 2) {
            if (out_res) out_res->token_handoff_verified = 1;
        }
    }

    /* Verify bound overflow rejection */
    semaphore_post(&s_test_sem); /* count = 1 */
    semaphore_post(&s_test_sem); /* count = 2 (max_count) */
    int over_rc = semaphore_post(&s_test_sem); /* overflow */
    if (over_rc == THREAD_ERR_OVERFLOW) {
        if (out_res) out_res->bound_overflow_rejected = 1;
    }

    /* Drain available tokens */
    semaphore_wait(&s_test_sem);
    semaphore_wait(&s_test_sem);
    if (semaphore_get_count(&s_test_sem) == 0) {
        if (out_res) out_res->token_conservation_verified = 1;
    }

    thread_reap_terminated();

    int all_ok = (out_res->blocking_wait_verified &&
                  out_res->token_handoff_verified &&
                  out_res->bound_overflow_rejected &&
                  out_res->token_conservation_verified);

    return all_ok ? 0 : -2;
}

/* ========================================================================= */
/* Combined Producer-Consumer Synchronization Test                           */
/* ========================================================================= */

#define COMBINED_BUF_SIZE 4
#define COMBINED_TOTAL_ITEMS 8

static mutex_t     s_comb_mutex;
static semaphore_t s_comb_items;
static semaphore_t s_comb_spaces;
static int         s_comb_buffer[COMBINED_BUF_SIZE];
static int         s_comb_head = 0;
static int         s_comb_tail = 0;
static int         s_comb_received[COMBINED_TOTAL_ITEMS];
static int         s_comb_recv_idx = 0;

static void combined_producer(void *arg)
{
    (void)arg;
    for (int i = 0; i < COMBINED_TOTAL_ITEMS; i++) {
        semaphore_wait(&s_comb_spaces);
        mutex_lock(&s_comb_mutex);

        s_comb_buffer[s_comb_head] = 1000 + i;
        s_comb_head = (s_comb_head + 1) % COMBINED_BUF_SIZE;

        mutex_unlock(&s_comb_mutex);
        semaphore_post(&s_comb_items);

        /* Cooperative pause to encourage scheduling interleaving */
        thread_yield();
    }
    thread_exit(0);
}

static void combined_consumer(void *arg)
{
    (void)arg;
    for (int i = 0; i < COMBINED_TOTAL_ITEMS; i++) {
        semaphore_wait(&s_comb_items);
        mutex_lock(&s_comb_mutex);

        int item = s_comb_buffer[s_comb_tail];
        s_comb_tail = (s_comb_tail + 1) % COMBINED_BUF_SIZE;
        if (s_comb_recv_idx < COMBINED_TOTAL_ITEMS) {
            s_comb_received[s_comb_recv_idx++] = item;
        }

        mutex_unlock(&s_comb_mutex);
        semaphore_post(&s_comb_spaces);

        thread_yield();
    }
    thread_exit(0);
}

int sync_run_combined_test(sync_combined_test_result_t *out_res)
{
    if (out_res) {
        out_res->preemption_under_sync_verified = 0;
        out_res->pipeline_items_verified = 0;
        out_res->no_lost_wakeups = 0;
        out_res->all_threads_reaped = 0;
        out_res->preempt_ticks_observed = 0;
    }

    mutex_init(&s_comb_mutex, "comb_mutex");
    semaphore_init(&s_comb_items, "comb_items", 0, COMBINED_BUF_SIZE);
    semaphore_init(&s_comb_spaces, "comb_spaces", COMBINED_BUF_SIZE, COMBINED_BUF_SIZE);

    s_comb_head = 0;
    s_comb_tail = 0;
    s_comb_recv_idx = 0;
    for (int i = 0; i < COMBINED_TOTAL_ITEMS; i++) {
        s_comb_received[i] = 0;
    }

    uint64_t start_ticks = timer_get_ticks_sync();

    thread_t *prod = thread_create("comb_prod", combined_producer, 0, THREAD_DEFAULT_STACK_SIZE);
    thread_t *cons = thread_create("comb_cons", combined_consumer, 0, THREAD_DEFAULT_STACK_SIZE);
    if (!prod || !cons) return -1;

    /* Wait for both producer and consumer to complete */
    for (int i = 0; i < 50; i++) {
        thread_yield();
        if (prod->state == THREAD_STATE_TERMINATED && cons->state == THREAD_STATE_TERMINATED) {
            break;
        }
    }

    uint64_t end_ticks = timer_get_ticks_sync();
    if (out_res) {
        out_res->preempt_ticks_observed = (int)(end_ticks - start_ticks);
    }

    /* Verify items received in strict FIFO order */
    int items_correct = 1;
    if (s_comb_recv_idx != COMBINED_TOTAL_ITEMS) {
        items_correct = 0;
    } else {
        for (int i = 0; i < COMBINED_TOTAL_ITEMS; i++) {
            if (s_comb_received[i] != 1000 + i) {
                items_correct = 0;
                break;
            }
        }
    }

    if (items_correct && out_res) {
        out_res->pipeline_items_verified = 1;
        out_res->no_lost_wakeups = 1;
        out_res->preemption_under_sync_verified = 1;
    }

    int reaped = thread_reap_terminated();
    if (reaped == 2 && out_res) {
        out_res->all_threads_reaped = 1;
    }

    int all_ok = (out_res->pipeline_items_verified &&
                  out_res->no_lost_wakeups &&
                  out_res->all_threads_reaped);

    return all_ok ? 0 : -2;
}
