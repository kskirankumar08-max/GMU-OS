#ifndef GMU_KERNEL_VALIDATE_H
#define GMU_KERNEL_VALIDATE_H

#include <stdint.h>
#include <stddef.h>
#include "sched/thread.h"
#include "sched/sync.h"

/* Invariant Error Codes */
typedef enum {
    SCHED_INV_OK                          =  0,
    SCHED_INV_ERR_NULL_PARAM              = -1,
    SCHED_INV_ERR_CORRUPT_MAGIC           = -2,
    SCHED_INV_ERR_BOUNDS                  = -3,
    SCHED_INV_ERR_ALIGNMENT               = -4,
    SCHED_INV_ERR_TID_MISMATCH            = -5,
    SCHED_INV_ERR_STATE_INVALID           = -6,
    SCHED_INV_ERR_UNUSED_HAS_QUEUE        = -7,
    SCHED_INV_ERR_READY_NOT_IN_QUEUE      = -8,
    SCHED_INV_ERR_BLOCKED_NOT_IN_QUEUE    = -9,
    SCHED_INV_ERR_RUNNING_IN_QUEUE        = -10,
    SCHED_INV_ERR_TERMINATED_IN_QUEUE     = -11,
    SCHED_INV_ERR_CROSS_MEMBERSHIP        = -12,
    SCHED_INV_ERR_QUEUE_COUNT_MISMATCH    = -13,
    SCHED_INV_ERR_QUEUE_CYCLE             = -14,
    SCHED_INV_ERR_LINK_ASYMMETRY          = -15,
    SCHED_INV_ERR_QUEUE_HEAD_TAIL         = -16,
    SCHED_INV_ERR_MUTEX_OWNER_INVALID     = -17,
    SCHED_INV_ERR_MUTEX_STATE_MISMATCH    = -18,
    SCHED_INV_ERR_MUTEX_RECURSION_INVALID = -19,
    SCHED_INV_ERR_SEMAPHORE_BOUNDS        = -20,
    SCHED_INV_ERR_SEMAPHORE_UNDERFLOW     = -21,
    SCHED_INV_ERR_RUNNING_COUNT           = -22,
    SCHED_INV_ERR_QUANTUM_INVALID         = -23,
    SCHED_INV_ERR_CONTEXT_INVALID         = -24,
    SCHED_INV_ERR_BOOTSTRAP_INVALID       = -25
} sched_inv_error_t;

/* Object Classification */
typedef enum {
    SCHED_OBJ_NONE = 0,
    SCHED_OBJ_TCB,
    SCHED_OBJ_READY_QUEUE,
    SCHED_OBJ_WAIT_QUEUE,
    SCHED_OBJ_MUTEX,
    SCHED_OBJ_SEMAPHORE,
    SCHED_OBJ_SCHEDULER
} sched_obj_type_t;

/* Detailed Structured Invariant Diagnostics Report */
typedef struct {
    sched_inv_error_t error;                    /* Result error code */
    sched_obj_type_t  object_type;              /* Corrupted object class */
    uint32_t          offending_tid;            /* TID involved in violation (if applicable) */
    uint64_t          expected_val;             /* Expected count or pointer */
    uint64_t          observed_val;             /* Observed corrupted value */
    const char       *description;              /* Diagnostic failure text */
    uint32_t          total_threads_checked;    /* Total TCBs audited */
    uint32_t          ready_threads_count;      /* TCBs in READY state */
    uint32_t          blocked_threads_count;    /* TCBs in BLOCKED state */
    uint32_t          running_threads_count;    /* TCBs in RUNNING state */
    uint32_t          terminated_threads_count; /* TCBs in TERMINATED state */
    uint32_t          unused_slots_count;       /* TCBs in UNUSED state */
} sched_invariants_report_t;

/* Invariant Validator APIs */
int sched_validate_invariants(sched_invariants_report_t *out_report);
int wait_queue_validate_invariants(const wait_queue_t *wq, sched_invariants_report_t *out_report);
int mutex_validate_invariants(const mutex_t *m, sched_invariants_report_t *out_report);
int semaphore_validate_invariants(const semaphore_t *s, sched_invariants_report_t *out_report);

/* Stress Test Diagnostics Structure */
#define STRESS_MAX_WORKERS 8

typedef struct {
    int      churn_phase_passed;
    int      mutex_stress_passed;
    int      semaphore_stress_passed;
    int      combined_stress_passed;
    int      total_switches_observed;
    int      total_preemptions_observed;
    int      all_threads_reaped;
    int      invariants_verified_clean;
    uint32_t worker_iterations[STRESS_MAX_WORKERS];
} sched_stress_report_t;

/* In-Kernel Stress Test API */
int sched_run_stress_test(sched_stress_report_t *out_report);

#endif /* GMU_KERNEL_VALIDATE_H */
