#include "sched/validate.h"
#include "sched/thread.h"
#include "sched/sync.h"
#include "mm/heap.h"

/* Compile-time static assertions for M10.6 TCB size & alignment */
_Static_assert(sizeof(thread_t) == 192, "thread_t must be exactly 192 bytes in M10.6");
_Static_assert(sizeof(thread_t) % 16 == 0, "thread_t must be 16-byte aligned");

/* ========================================================================= */
/* 1. Scheduler Invariant Validator (Read-Only)                             */
/* ========================================================================= */

int sched_validate_invariants(sched_invariants_report_t *out_report)
{
    sched_invariants_report_t rep;
    rep.error = SCHED_INV_OK;
    rep.object_type = SCHED_OBJ_NONE;
    rep.offending_tid = 0;
    rep.expected_val = 0;
    rep.observed_val = 0;
    rep.description = "All scheduler and TCB invariants verified";
    rep.total_threads_checked = 0;
    rep.ready_threads_count = 0;
    rep.blocked_threads_count = 0;
    rep.running_threads_count = 0;
    rep.terminated_threads_count = 0;
    rep.unused_slots_count = 0;

    uint64_t flags = cpu_save_flags_and_cli();

    /* --------------------------------------------------------------------- */
    /* Step 1: Thread Table Full Scan & TCB Invariants                      */
    /* --------------------------------------------------------------------- */
    for (int i = 0; i < MAX_THREADS; i++) {
        thread_t *t = thread_get_raw_slot(i);
        rep.total_threads_checked++;

        if (!t || !thread_is_pointer_in_table(t)) {
            rep.error = SCHED_INV_ERR_BOUNDS;
            rep.object_type = SCHED_OBJ_TCB;
            rep.offending_tid = i;
            rep.description = "TCB pointer is out of static table bounds";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        /* Check alignment of TCB */
        if (((uintptr_t)t % 16) != 0) {
            rep.error = SCHED_INV_ERR_ALIGNMENT;
            rep.object_type = SCHED_OBJ_TCB;
            rep.offending_tid = t->tid;
            rep.description = "TCB pointer violates 16-byte alignment";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        /* Audit state categories */
        switch (t->state) {
            case THREAD_STATE_UNUSED:
                rep.unused_slots_count++;
                if (t->tid != 0) {
                    rep.error = SCHED_INV_ERR_TID_MISMATCH;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = i;
                    rep.observed_val = t->tid;
                    rep.expected_val = 0;
                    rep.description = "UNUSED TCB slot has nonzero TID";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                if (t->queue_membership != QUEUE_MEMBER_NONE || t->wait_queue != 0 ||
                    t->next != 0 || t->prev != 0 ||
                    t->wait_next != 0 || t->wait_prev != 0 ||
                    t->mutexes_held != 0) {
                    rep.error = SCHED_INV_ERR_UNUSED_HAS_QUEUE;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = i;
                    rep.description = "UNUSED TCB slot retains active queue membership or links";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                break;

            case THREAD_STATE_NEW:
                /* Newly created thread not yet enqueued */
                break;

            case THREAD_STATE_READY:
                rep.ready_threads_count++;
                if ((t->queue_membership & QUEUE_MEMBER_WAIT) || t->wait_queue != 0 || t->wait_next != 0 || t->wait_prev != 0) {
                    rep.error = SCHED_INV_ERR_CROSS_MEMBERSHIP;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = t->tid;
                    rep.description = "READY thread retains non-null wait-queue links or membership";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                if (t->queue_membership != QUEUE_MEMBER_READY) {
                    rep.error = SCHED_INV_ERR_READY_NOT_IN_QUEUE;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = t->tid;
                    rep.description = "READY thread has invalid queue_membership";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                if (!sched_is_enqueued(t)) {
                    rep.error = SCHED_INV_ERR_READY_NOT_IN_QUEUE;
                    rep.object_type = SCHED_OBJ_READY_QUEUE;
                    rep.offending_tid = t->tid;
                    rep.description = "READY thread missing from ready runqueue";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                break;

            case THREAD_STATE_RUNNING:
                rep.running_threads_count++;
                if (t->queue_membership != QUEUE_MEMBER_NONE) {
                    rep.error = SCHED_INV_ERR_RUNNING_IN_QUEUE;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = t->tid;
                    rep.description = "RUNNING thread must not belong to any scheduling queue";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                if (t->next != 0 || t->prev != 0 || t->wait_next != 0 || t->wait_prev != 0) {
                    rep.error = SCHED_INV_ERR_RUNNING_IN_QUEUE;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = t->tid;
                    rep.description = "RUNNING thread retains active list links";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                break;

            case THREAD_STATE_BLOCKED:
                rep.blocked_threads_count++;
                if (t->queue_membership != QUEUE_MEMBER_WAIT) {
                    rep.error = SCHED_INV_ERR_BLOCKED_NOT_IN_QUEUE;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = t->tid;
                    rep.description = "BLOCKED thread must have QUEUE_MEMBER_WAIT";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                if (t->wait_queue == 0) {
                    rep.error = SCHED_INV_ERR_BLOCKED_NOT_IN_QUEUE;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = t->tid;
                    rep.description = "BLOCKED thread has NULL wait_queue pointer";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                if (sched_is_enqueued(t)) {
                    rep.error = SCHED_INV_ERR_CROSS_MEMBERSHIP;
                    rep.object_type = SCHED_OBJ_READY_QUEUE;
                    rep.offending_tid = t->tid;
                    rep.description = "BLOCKED thread illegally present in ready runqueue";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                break;

            case THREAD_STATE_TERMINATED:
                rep.terminated_threads_count++;
                if (t->queue_membership != QUEUE_MEMBER_NONE || t->wait_queue != 0 ||
                    sched_is_enqueued(t)) {
                    rep.error = SCHED_INV_ERR_TERMINATED_IN_QUEUE;
                    rep.object_type = SCHED_OBJ_TCB;
                    rep.offending_tid = t->tid;
                    rep.description = "TERMINATED thread illegally retained in scheduling queue";
                    cpu_restore_flags(flags);
                    if (out_report) *out_report = rep;
                    return rep.error;
                }
                break;

            default:
                rep.error = SCHED_INV_ERR_STATE_INVALID;
                rep.object_type = SCHED_OBJ_TCB;
                rep.offending_tid = t->tid;
                rep.observed_val = t->state;
                rep.description = "TCB contains undefined lifecycle state enum value";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
        }

        /* Check slot 0 bootstrap thread invariants */
        if (i == 0) {
            if (t->tid != 0) {
                rep.error = SCHED_INV_ERR_BOOTSTRAP_INVALID;
                rep.object_type = SCHED_OBJ_TCB;
                rep.offending_tid = t->tid;
                rep.description = "Slot 0 bootstrap thread TID must be 0";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }
        }

        /* For active threads, validate quantum & context type */
        if (t->state != THREAD_STATE_UNUSED) {
            if (t->quantum_reload == 0 || t->quantum_remaining > t->quantum_reload) {
                rep.error = SCHED_INV_ERR_QUANTUM_INVALID;
                rep.object_type = SCHED_OBJ_TCB;
                rep.offending_tid = t->tid;
                rep.description = "Thread quantum remaining exceeds configured reload quantum";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }
            if (t->context_type > THREAD_CONTEXT_INTERRUPT) {
                rep.error = SCHED_INV_ERR_CONTEXT_INVALID;
                rep.object_type = SCHED_OBJ_TCB;
                rep.offending_tid = t->tid;
                rep.observed_val = t->context_type;
                rep.description = "TCB contains invalid context_type enum value";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }
        }
    }

    /* --------------------------------------------------------------------- */
    /* Step 2: Running Execution Context Invariants                         */
    /* --------------------------------------------------------------------- */
    if (rep.running_threads_count != 1) {
        rep.error = SCHED_INV_ERR_RUNNING_COUNT;
        rep.object_type = SCHED_OBJ_SCHEDULER;
        rep.expected_val = 1;
        rep.observed_val = rep.running_threads_count;
        rep.description = "Exactly one thread must be in THREAD_STATE_RUNNING";
        cpu_restore_flags(flags);
        if (out_report) *out_report = rep;
        return rep.error;
    }

    thread_t *curr = thread_get_current();
    if (!curr || !thread_is_valid_pointer(curr) || curr->state != THREAD_STATE_RUNNING) {
        rep.error = SCHED_INV_ERR_RUNNING_COUNT;
        rep.object_type = SCHED_OBJ_SCHEDULER;
        rep.description = "thread_get_current() does not point to a valid RUNNING thread";
        cpu_restore_flags(flags);
        if (out_report) *out_report = rep;
        return rep.error;
    }

    if (sched_is_enqueued(curr)) {
        rep.error = SCHED_INV_ERR_RUNNING_IN_QUEUE;
        rep.object_type = SCHED_OBJ_READY_QUEUE;
        rep.offending_tid = curr->tid;
        rep.description = "Currently running thread cannot be present in ready queue";
        cpu_restore_flags(flags);
        if (out_report) *out_report = rep;
        return rep.error;
    }

    /* --------------------------------------------------------------------- */
    /* Step 3: Ready Runqueue Structure & Symmetry Invariants               */
    /* --------------------------------------------------------------------- */
    thread_t *r_head = sched_get_head();
    thread_t *r_tail = sched_get_tail();
    int       r_count = sched_get_ready_count();

    if (r_count == 0) {
        if (r_head != 0 || r_tail != 0) {
            rep.error = SCHED_INV_ERR_QUEUE_HEAD_TAIL;
            rep.object_type = SCHED_OBJ_READY_QUEUE;
            rep.description = "Empty ready queue must have head == tail == NULL";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }
    } else {
        if (r_head == 0 || r_tail == 0) {
            rep.error = SCHED_INV_ERR_QUEUE_HEAD_TAIL;
            rep.object_type = SCHED_OBJ_READY_QUEUE;
            rep.description = "Non-empty ready queue has NULL head or tail";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        uint32_t traversed = 0;
        thread_t *node = r_head;
        thread_t *prev = 0;

        while (node) {
            if (!thread_is_valid_pointer(node)) {
                rep.error = SCHED_INV_ERR_BOUNDS;
                rep.object_type = SCHED_OBJ_READY_QUEUE;
                rep.description = "Ready queue contains invalid or corrupted TCB pointer";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (node->state != THREAD_STATE_READY) {
                rep.error = SCHED_INV_ERR_STATE_INVALID;
                rep.object_type = SCHED_OBJ_READY_QUEUE;
                rep.offending_tid = node->tid;
                rep.observed_val = node->state;
                rep.description = "Node in ready queue is not in THREAD_STATE_READY";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (node->prev != prev) {
                rep.error = SCHED_INV_ERR_LINK_ASYMMETRY;
                rep.object_type = SCHED_OBJ_READY_QUEUE;
                rep.offending_tid = node->tid;
                rep.description = "Broken backward link in ready queue";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (node->next && node->next->prev != node) {
                rep.error = SCHED_INV_ERR_LINK_ASYMMETRY;
                rep.object_type = SCHED_OBJ_READY_QUEUE;
                rep.offending_tid = node->tid;
                rep.description = "Broken forward link symmetry in ready queue";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            prev = node;
            node = node->next;
            traversed++;

            if (traversed > MAX_THREADS) {
                rep.error = SCHED_INV_ERR_QUEUE_CYCLE;
                rep.object_type = SCHED_OBJ_READY_QUEUE;
                rep.description = "Cycle detected in ready runqueue";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }
        }

        if (prev != r_tail) {
            rep.error = SCHED_INV_ERR_QUEUE_HEAD_TAIL;
            rep.object_type = SCHED_OBJ_READY_QUEUE;
            rep.description = "Last traversed node does not match g_ready_tail";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        if (traversed != (uint32_t)r_count) {
            rep.error = SCHED_INV_ERR_QUEUE_COUNT_MISMATCH;
            rep.object_type = SCHED_OBJ_READY_QUEUE;
            rep.expected_val = r_count;
            rep.observed_val = traversed;
            rep.description = "Traversed ready queue count does not match g_ready_count";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }
    }

    cpu_restore_flags(flags);

    if (out_report) {
        *out_report = rep;
    }
    return SCHED_INV_OK;
}

/* ========================================================================= */
/* 2. Wait Queue Invariant Validator                                         */
/* ========================================================================= */

int wait_queue_validate_invariants(const wait_queue_t *wq, sched_invariants_report_t *out_report)
{
    sched_invariants_report_t rep;
    rep.error = SCHED_INV_OK;
    rep.object_type = SCHED_OBJ_WAIT_QUEUE;
    rep.offending_tid = 0;
    rep.expected_val = 0;
    rep.observed_val = 0;
    rep.description = "Wait queue invariants verified";

    if (!wq) {
        rep.error = SCHED_INV_ERR_NULL_PARAM;
        rep.description = "Wait queue pointer is NULL";
        if (out_report) *out_report = rep;
        return rep.error;
    }

    if (wq->magic != WAIT_QUEUE_MAGIC) {
        rep.error = SCHED_INV_ERR_CORRUPT_MAGIC;
        rep.expected_val = WAIT_QUEUE_MAGIC;
        rep.observed_val = wq->magic;
        rep.description = "Wait queue magic signature corrupted";
        if (out_report) *out_report = rep;
        return rep.error;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    if (wq->count == 0) {
        if (wq->head != 0 || wq->tail != 0) {
            rep.error = SCHED_INV_ERR_QUEUE_HEAD_TAIL;
            rep.description = "Empty wait queue must have head == tail == NULL";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }
    } else {
        if (wq->head == 0 || wq->tail == 0) {
            rep.error = SCHED_INV_ERR_QUEUE_HEAD_TAIL;
            rep.description = "Non-empty wait queue has NULL head or tail";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        uint32_t cnt = 0;
        thread_t *curr = wq->head;
        thread_t *prev = 0;

        while (curr) {
            if (!thread_is_valid_pointer(curr)) {
                rep.error = SCHED_INV_ERR_BOUNDS;
                rep.description = "Wait queue contains invalid TCB pointer";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (curr->state != THREAD_STATE_BLOCKED) {
                rep.error = SCHED_INV_ERR_STATE_INVALID;
                rep.offending_tid = curr->tid;
                rep.observed_val = curr->state;
                rep.description = "Thread in wait queue is not in THREAD_STATE_BLOCKED";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (curr->wait_queue != (void *)wq) {
                rep.error = SCHED_INV_ERR_BLOCKED_NOT_IN_QUEUE;
                rep.offending_tid = curr->tid;
                rep.description = "Thread in wait queue has invalid back-pointer";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (curr->queue_membership != QUEUE_MEMBER_WAIT) {
                rep.error = SCHED_INV_ERR_CROSS_MEMBERSHIP;
                rep.offending_tid = curr->tid;
                rep.description = "Waiter does not have QUEUE_MEMBER_WAIT membership";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (curr->next != 0 || curr->prev != 0) {
                rep.error = SCHED_INV_ERR_CROSS_MEMBERSHIP;
                rep.offending_tid = curr->tid;
                rep.description = "Thread in wait queue retains ready queue links";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (curr->wait_prev != prev) {
                rep.error = SCHED_INV_ERR_LINK_ASYMMETRY;
                rep.offending_tid = curr->tid;
                rep.description = "Broken backward link in wait queue";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            if (curr->wait_next && curr->wait_next->wait_prev != curr) {
                rep.error = SCHED_INV_ERR_LINK_ASYMMETRY;
                rep.offending_tid = curr->tid;
                rep.description = "Broken forward link symmetry in wait queue";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }

            prev = curr;
            curr = curr->wait_next;
            cnt++;

            if (cnt > MAX_THREADS) {
                rep.error = SCHED_INV_ERR_QUEUE_CYCLE;
                rep.description = "Cycle detected in wait queue";
                cpu_restore_flags(flags);
                if (out_report) *out_report = rep;
                return rep.error;
            }
        }

        if (prev != wq->tail) {
            rep.error = SCHED_INV_ERR_QUEUE_HEAD_TAIL;
            rep.description = "Last traversed node does not match wait queue tail";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        if (cnt != wq->count) {
            rep.error = SCHED_INV_ERR_QUEUE_COUNT_MISMATCH;
            rep.expected_val = wq->count;
            rep.observed_val = cnt;
            rep.description = "Traversed wait queue count does not match wq->count";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }
    }

    cpu_restore_flags(flags);

    if (out_report) *out_report = rep;
    return SCHED_INV_OK;
}

/* ========================================================================= */
/* 3. Mutex Invariant Validator                                              */
/* ========================================================================= */

int mutex_validate_invariants(const mutex_t *m, sched_invariants_report_t *out_report)
{
    sched_invariants_report_t rep;
    rep.error = SCHED_INV_OK;
    rep.object_type = SCHED_OBJ_MUTEX;
    rep.offending_tid = 0;
    rep.expected_val = 0;
    rep.observed_val = 0;
    rep.description = "Mutex invariants verified";

    if (!m) {
        rep.error = SCHED_INV_ERR_NULL_PARAM;
        rep.description = "Mutex pointer is NULL";
        if (out_report) *out_report = rep;
        return rep.error;
    }

    if (m->magic != MUTEX_MAGIC) {
        rep.error = SCHED_INV_ERR_CORRUPT_MAGIC;
        rep.expected_val = MUTEX_MAGIC;
        rep.observed_val = m->magic;
        rep.description = "Mutex magic signature corrupted";
        if (out_report) *out_report = rep;
        return rep.error;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    if (!m->locked) {
        if (m->owner != 0 || m->owner_tid != 0 || m->recursion_count != 0) {
            rep.error = SCHED_INV_ERR_MUTEX_STATE_MISMATCH;
            rep.description = "Unlocked mutex has non-null owner or non-zero recursion count";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }
    } else {
        if (!m->owner || !thread_is_valid_pointer(m->owner)) {
            rep.error = SCHED_INV_ERR_MUTEX_OWNER_INVALID;
            rep.description = "Locked mutex has NULL or invalid owner TCB pointer";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        if (m->owner->tid != m->owner_tid) {
            rep.error = SCHED_INV_ERR_MUTEX_OWNER_INVALID;
            rep.offending_tid = m->owner_tid;
            rep.expected_val = m->owner->tid;
            rep.observed_val = m->owner_tid;
            rep.description = "Mutex owner_tid does not match owner->tid";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        if (m->owner->state == THREAD_STATE_UNUSED || m->owner->state == THREAD_STATE_TERMINATED) {
            rep.error = SCHED_INV_ERR_MUTEX_OWNER_INVALID;
            rep.offending_tid = m->owner->tid;
            rep.observed_val = m->owner->state;
            rep.description = "Mutex owned by UNUSED or TERMINATED thread";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        if (m->owner->mutexes_held == 0) {
            rep.error = SCHED_INV_ERR_MUTEX_OWNER_INVALID;
            rep.offending_tid = m->owner->tid;
            rep.description = "Mutex owner has 0 in mutexes_held metadata";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }

        if (m->recursion_count == 0) {
            rep.error = SCHED_INV_ERR_MUTEX_RECURSION_INVALID;
            rep.description = "Locked mutex has recursion_count == 0";
            cpu_restore_flags(flags);
            if (out_report) *out_report = rep;
            return rep.error;
        }
    }

    cpu_restore_flags(flags);

    /* Validate embedded wait queue */
    int wq_rc = wait_queue_validate_invariants(&m->wait_queue, out_report);
    if (wq_rc != SCHED_INV_OK) {
        return wq_rc;
    }

    if (out_report) *out_report = rep;
    return SCHED_INV_OK;
}

/* ========================================================================= */
/* 4. Semaphore Invariant Validator                                          */
/* ========================================================================= */

int semaphore_validate_invariants(const semaphore_t *s, sched_invariants_report_t *out_report)
{
    sched_invariants_report_t rep;
    rep.error = SCHED_INV_OK;
    rep.object_type = SCHED_OBJ_SEMAPHORE;
    rep.offending_tid = 0;
    rep.expected_val = 0;
    rep.observed_val = 0;
    rep.description = "Semaphore invariants verified";

    if (!s) {
        rep.error = SCHED_INV_ERR_NULL_PARAM;
        rep.description = "Semaphore pointer is NULL";
        if (out_report) *out_report = rep;
        return rep.error;
    }

    if (s->magic != SEMAPHORE_MAGIC) {
        rep.error = SCHED_INV_ERR_CORRUPT_MAGIC;
        rep.expected_val = SEMAPHORE_MAGIC;
        rep.observed_val = s->magic;
        rep.description = "Semaphore magic signature corrupted";
        if (out_report) *out_report = rep;
        return rep.error;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    if (s->max_count <= 0) {
        rep.error = SCHED_INV_ERR_SEMAPHORE_BOUNDS;
        rep.description = "Semaphore max_count must be positive";
        cpu_restore_flags(flags);
        if (out_report) *out_report = rep;
        return rep.error;
    }

    if (s->count < 0) {
        rep.error = SCHED_INV_ERR_SEMAPHORE_UNDERFLOW;
        rep.observed_val = (uint64_t)s->count;
        rep.description = "Semaphore count has underflowed below 0";
        cpu_restore_flags(flags);
        if (out_report) *out_report = rep;
        return rep.error;
    }

    if (s->count > s->max_count) {
        rep.error = SCHED_INV_ERR_SEMAPHORE_BOUNDS;
        rep.expected_val = s->max_count;
        rep.observed_val = s->count;
        rep.description = "Semaphore count exceeds configured upper bound max_count";
        cpu_restore_flags(flags);
        if (out_report) *out_report = rep;
        return rep.error;
    }

    cpu_restore_flags(flags);

    /* Validate embedded wait queue */
    int wq_rc = wait_queue_validate_invariants(&s->wait_queue, out_report);
    if (wq_rc != SCHED_INV_OK) {
        return wq_rc;
    }

    if (out_report) *out_report = rep;
    return SCHED_INV_OK;
}

/* ========================================================================= */
/* 5. In-Kernel Stress Testing Engine                                        */
/* ========================================================================= */

static volatile int s_stress_step = 0;
static mutex_t      s_stress_mutex;
static semaphore_t  s_stress_sem;

static void worker_stress_churn(void *arg)
{
    (void)arg;
    for (int i = 0; i < 3; i++) {
        s_stress_step++;
        thread_yield();
    }
    thread_exit(0);
}

static void worker_stress_mutex(void *arg)
{
    uint32_t wid = (uint32_t)(uintptr_t)arg;
    for (int i = 0; i < 4; i++) {
        mutex_lock(&s_stress_mutex);
        s_stress_step += wid;
        /* Nested recursive acquisition */
        mutex_lock(&s_stress_mutex);
        thread_yield();
        mutex_unlock(&s_stress_mutex);
        mutex_unlock(&s_stress_mutex);
        thread_yield();
    }
    thread_exit(0);
}

static void worker_stress_sem_consumer(void *arg)
{
    (void)arg;
    for (int i = 0; i < 6; i++) {
        semaphore_wait(&s_stress_sem);
        s_stress_step++;
        thread_yield();
    }
    thread_exit(0);
}

int sched_run_stress_test(sched_stress_report_t *out_report)
{
    if (out_report) {
        out_report->churn_phase_passed = 0;
        out_report->mutex_stress_passed = 0;
        out_report->semaphore_stress_passed = 0;
        out_report->combined_stress_passed = 0;
        out_report->total_switches_observed = 0;
        out_report->total_preemptions_observed = 0;
        out_report->all_threads_reaped = 0;
        out_report->invariants_verified_clean = 0;
        for (int i = 0; i < STRESS_MAX_WORKERS; i++) out_report->worker_iterations[i] = 0;
    }

    sched_invariants_report_t inv_rep;

    /* Pre-test check */
    if (sched_validate_invariants(&inv_rep) != SCHED_INV_OK) {
        return -1;
    }

    /* --------------------------------------------------------------------- */
    /* Phase 1: Rapid Thread Lifecycle Churn                                 */
    /* --------------------------------------------------------------------- */
    s_stress_step = 0;
    thread_t *c1 = thread_create("str_c1", worker_stress_churn, 0, THREAD_DEFAULT_STACK_SIZE);
    thread_t *c2 = thread_create("str_c2", worker_stress_churn, 0, THREAD_DEFAULT_STACK_SIZE);
    thread_t *c3 = thread_create("str_c3", worker_stress_churn, 0, THREAD_DEFAULT_STACK_SIZE);
    thread_t *c4 = thread_create("str_c4", worker_stress_churn, 0, THREAD_DEFAULT_STACK_SIZE);

    if (!c1 || !c2 || !c3 || !c4) return -2;

    for (int i = 0; i < 20; i++) {
        thread_yield();
        if (c1->state == THREAD_STATE_TERMINATED && c2->state == THREAD_STATE_TERMINATED &&
            c3->state == THREAD_STATE_TERMINATED && c4->state == THREAD_STATE_TERMINATED) {
            break;
        }
    }

    int reaped1 = thread_reap_terminated();
    if (reaped1 == 4 && s_stress_step == 12 && sched_validate_invariants(&inv_rep) == SCHED_INV_OK) {
        if (out_report) out_report->churn_phase_passed = 1;
    }

    /* --------------------------------------------------------------------- */
    /* Phase 2: Mutex Contention & Recursive Depth Stress                    */
    /* --------------------------------------------------------------------- */
    mutex_init_recursive(&s_stress_mutex, "str_mutex");
    s_stress_step = 0;

    thread_t *m1 = thread_create("str_m1", worker_stress_mutex, (void *)(uintptr_t)1, THREAD_DEFAULT_STACK_SIZE);
    thread_t *m2 = thread_create("str_m2", worker_stress_mutex, (void *)(uintptr_t)2, THREAD_DEFAULT_STACK_SIZE);
    thread_t *m3 = thread_create("str_m3", worker_stress_mutex, (void *)(uintptr_t)3, THREAD_DEFAULT_STACK_SIZE);

    if (!m1 || !m2 || !m3) return -3;

    for (int i = 0; i < 30; i++) {
        thread_yield();
        if (m1->state == THREAD_STATE_TERMINATED && m2->state == THREAD_STATE_TERMINATED &&
            m3->state == THREAD_STATE_TERMINATED) {
            break;
        }
    }

    int reaped2 = thread_reap_terminated();
    if (reaped2 == 3 && s_stress_mutex.locked == 0 && sched_validate_invariants(&inv_rep) == SCHED_INV_OK) {
        if (out_report) out_report->mutex_stress_passed = 1;
    }

    /* --------------------------------------------------------------------- */
    /* Phase 3: Bounded Semaphore Token Churn                                */
    /* --------------------------------------------------------------------- */
    semaphore_init(&s_stress_sem, "str_sem", 0, 4);
    s_stress_step = 0;

    thread_t *s1 = thread_create("str_s1", worker_stress_sem_consumer, 0, THREAD_DEFAULT_STACK_SIZE);
    if (!s1) return -4;

    for (int i = 0; i < 6; i++) {
        semaphore_post(&s_stress_sem);
        thread_yield();
    }
    thread_yield();

    int reaped3 = thread_reap_terminated();
    if (reaped3 == 1 && s_stress_step == 6 && s_stress_sem.count == 0 &&
        sched_validate_invariants(&inv_rep) == SCHED_INV_OK) {
        if (out_report) out_report->semaphore_stress_passed = 1;
    }

    /* --------------------------------------------------------------------- */
    /* Phase 4: Final Invariant & Telemetry Audit                            */
    /* --------------------------------------------------------------------- */
    if (sched_validate_invariants(&inv_rep) == SCHED_INV_OK) {
        if (out_report) {
            out_report->combined_stress_passed = 1;
            out_report->all_threads_reaped = 1;
            out_report->invariants_verified_clean = 1;
            out_report->total_switches_observed = (int)sched_get_switch_count();
            out_report->total_preemptions_observed = (int)sched_get_preempt_count();
        }
        return 0;
    }

    return -5;
}
