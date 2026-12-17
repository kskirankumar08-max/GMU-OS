#ifndef GMU_KERNEL_THREAD_H
#define GMU_KERNEL_THREAD_H

#include <stdint.h>
#include <stddef.h>

/* Thread States */
typedef enum {
    THREAD_STATE_UNUSED = 0,
    THREAD_STATE_NEW,
    THREAD_STATE_READY,
    THREAD_STATE_RUNNING,
    THREAD_STATE_BLOCKED,
    THREAD_STATE_TERMINATED
} thread_state_t;

/* Thread Error Codes */
#define THREAD_OK                 0
#define THREAD_ERR_INVALID_PARAM -1
#define THREAD_ERR_NO_MEM        -2
#define THREAD_ERR_MAX_LIMIT     -3
#define THREAD_ERR_NOT_FOUND     -4
#define THREAD_ERR_BUSY          -5
#define THREAD_ERR_STATE         -6
#define THREAD_ERR_WOULD_BLOCK   -7
#define THREAD_ERR_NOT_OWNER     -8
#define THREAD_ERR_OVERFLOW      -9
#define THREAD_ERR_RECURSIVE     -10
#define THREAD_ERR_NOT_INIT      -11

/* Thread Configuration Constants */
#define THREAD_NAME_MAX           32
#define THREAD_DEFAULT_STACK_SIZE (16 * 1024) /* 16 KiB default */
#define THREAD_MIN_STACK_SIZE     (4 * 1024)  /* 4 KiB minimum */
#define THREAD_MAX_STACK_SIZE     (64 * 1024) /* 64 KiB maximum */
#define MAX_THREADS               64

/*
 * Milestone 10.4: Quantum & Preemption Configuration
 * Default quantum: 5 PIT ticks (50 ms at 100 Hz).
 */
#define SCHED_DEFAULT_QUANTUM_TICKS 5

/* Thread Context Types (Milestone 10.4) */
typedef enum {
    THREAD_CONTEXT_INITIAL = 0,     /* Initial worker context (trampoline via ret) */
    THREAD_CONTEXT_COOPERATIVE = 1, /* Saved via thread_switch_context_ex (ret) */
    THREAD_CONTEXT_INTERRUPT = 2    /* Saved via timer interrupt (iretq frame) */
} thread_context_type_t;

/* Scheduling Reasons (Milestone 10.4 Telemetry) */
typedef enum {
    SCHED_REASON_NONE = 0,
    SCHED_REASON_YIELD,             /* Voluntary cooperative yield */
    SCHED_REASON_PREEMPT,           /* Timer quantum expiration preemption */
    SCHED_REASON_EXIT,              /* Thread termination */
    SCHED_REASON_DISPATCH           /* Resumed / dispatched */
} sched_reason_t;

/* Wait Reasons (Milestone 10.5 Synchronization) */
typedef enum {
    WAIT_REASON_NONE = 0,
    WAIT_REASON_MUTEX,              /* Blocked on mutex acquisition */
    WAIT_REASON_SEMAPHORE,          /* Blocked on counting semaphore permit */
    WAIT_REASON_TIMER,              /* Blocked on timer sleep */
    WAIT_REASON_JOIN                /* Blocked waiting for thread termination */
} wait_reason_t;

/* Queue Membership Metadata (Milestone 10.5 Single-Queue Invariant) */
typedef enum {
    QUEUE_MEMBER_NONE = 0,          /* Not currently in any queue */
    QUEUE_MEMBER_READY = 1,         /* Enqueued in ready runqueue */
    QUEUE_MEMBER_WAIT = 2           /* Enqueued in synchronization wait queue */
} queue_membership_t;

/* Forward declaration of wait queue */
struct wait_queue;
typedef struct wait_queue wait_queue_t;

/*
 * CPU Cooperative Context Frame (x86-64 System V AMD64 ABI)
 *
 * This frame is pushed/popped during thread_switch_context / thread_switch_context_ex.
 * Registers preserved:
 *   - Callee-saved general-purpose registers: R15, R14, R13, R12, RBX, RBP
 *   - RFLAGS (for interrupt flag status and arithmetic flags)
 *   - RIP (return instruction pointer pushed by call or trampoline)
 *
 * Stack layout upon save:
 *   [RSP + 56] RIP (Return address / entry trampoline)
 *   [RSP + 48] RFLAGS
 *   [RSP + 40] RBP
 *   [RSP + 32] RBX
 *   [RSP + 24] R12 (Used as initial entry function pointer)
 *   [RSP + 16] R13 (Used as initial argument pointer)
 *   [RSP + 8]  R14
 *   [RSP + 0]  R15 (Top of stack / thread->rsp)
 *
 * Total size: 64 bytes (guaranteed 16-byte aligned).
 */
typedef struct cpu_context {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;       /* Initial context: holds thread argument 'arg' */
    uint64_t r12;       /* Initial context: holds thread entry function pointer */
    uint64_t rbx;
    uint64_t rbp;
    uint64_t rflags;    /* Saved RFLAGS (0x202 = IF enabled) */
    uint64_t rip;       /* Instruction pointer */
} __attribute__((packed)) cpu_context_t;

/* Function pointer type for thread entry point */
typedef void (*thread_entry_t)(void *arg);

/*
 * Thread Control Block (TCB) - Milestone 10.5 Extended
 * Exactly 192 bytes, 16-byte aligned.
 */
typedef struct thread {
    uint32_t              tid;                   /* Offset   0: Unique thread ID (0 = kernel_main) */
    char                  name[THREAD_NAME_MAX]; /* Offset   4: Thread descriptive name (32 bytes) */
    thread_state_t        state;                 /* Offset  36: Current lifecycle state (4 bytes) */
    thread_context_type_t context_type;          /* Offset  40: Saved context kind (4 bytes) */
    sched_reason_t        last_sched_reason;     /* Offset  44: Last scheduling reason (4 bytes) */

    void                 *stack_base;            /* Offset  48: Base of allocated kernel stack */
    size_t                stack_size;            /* Offset  56: Allocated stack size in bytes */
    void                 *rsp;                   /* Offset  64: Saved stack pointer */

    thread_entry_t        entry;                 /* Offset  72: Thread entry function */
    void                 *arg;                   /* Offset  80: Argument passed to entry */
    int                   exit_status;           /* Offset  88: Thread exit status code */

    /* Scheduling and Quantum Metadata */
    uint32_t              priority;              /* Offset  92: Thread priority (0 = normal) */
    uint64_t              ticks_spent;           /* Offset  96: Total execution ticks */
    uint64_t              sleep_until_tick;      /* Offset 104: Timer sleep wake target */
    uint32_t              quantum_remaining;     /* Offset 112: Remaining ticks in current turn */
    uint32_t              quantum_reload;        /* Offset 116: Configured quantum duration in ticks */
    uint32_t              quantum_expirations;   /* Offset 120: Number of quantum expirations */
    uint32_t              preempt_count;         /* Offset 124: Number of times preempted by timer */

    struct thread        *next;                  /* Offset 128: Runqueue link */
    struct thread        *prev;                  /* Offset 136: Runqueue link */

    /* Milestone 10.5: Synchronization & Wait-Queue Metadata */
    struct thread        *wait_next;             /* Offset 144: Wait queue link (next) */
    struct thread        *wait_prev;             /* Offset 152: Wait queue link (prev) */
    void                 *wait_queue;            /* Offset 160: Pointer to wait_queue_t currently joined */
    void                 *sync_grant;            /* Offset 168: Granted sync object pointer (anti-barging) */
    uint32_t              wait_reason;           /* Offset 176: Reason for blocking (wait_reason_t) */
    uint32_t              queue_membership;      /* Offset 180: Membership: NONE(0), READY(1), WAIT(2) */
    uint32_t              mutexes_held;          /* Offset 184: Count of mutexes currently held */
    uint32_t              _pad_sync;             /* Offset 188: Explicit pad to 192 bytes */
} thread_t;

/* Foundational Thread Lifecycle APIs */
int       thread_init(void);
thread_t *thread_create(const char *name, thread_entry_t entry, void *arg, size_t stack_size);
int       thread_destroy(uint32_t tid);
thread_t *thread_get_current(void);
thread_t *thread_get_by_id(uint32_t tid);
thread_t *thread_get_at_index(int idx);
int       thread_get_count(void);
void      thread_exit(int status);

/* Milestone 10.2: Cooperative Context Switching APIs */
int       thread_switch_to(thread_t *target);
int       thread_yield_to(thread_t *target);

/* Milestone 10.3: Ready Queue & Cooperative Round-Robin Scheduler APIs */
int       sched_init(void);
int       sched_enqueue(thread_t *thread);
thread_t *sched_dequeue(void);
int       sched_remove(thread_t *thread);
int       sched_get_ready_count(void);
int       sched_is_enqueued(const thread_t *thread);
thread_t *sched_get_head(void);
thread_t *sched_get_tail(void);
void      thread_yield(void);
int       thread_reap_terminated(void);

/* Milestone 10.4: Preemptive Scheduling & Quantum Management APIs */
int       sched_timer_tick(void *frame);
uint64_t  sched_get_preempt_count(void);
uint64_t  sched_get_coop_count(void);
uint64_t  sched_get_quantum_expirations(void);
uint64_t  sched_get_switch_count(void);
uint32_t  sched_get_default_quantum(void);
void      sched_set_default_quantum(uint32_t ticks);
int       sched_set_thread_quantum(uint32_t tid, uint32_t quantum_ticks);

/* Milestone 10.5: Blocking & Wait Queue Integration APIs */
int       thread_block_current(struct wait_queue *wq, wait_reason_t reason);
int       thread_unblock(thread_t *thread);
int       thread_wake_waiters(struct wait_queue *wq, int max_wake);
int       thread_is_valid_pointer(const thread_t *thread);
thread_t *thread_get_raw_slot(int idx);
int       thread_is_pointer_in_table(const void *ptr);

/* Low-level context switch & unified restore routines (defined in assembly) */
extern void thread_switch_context(void **old_rsp, void *new_rsp);
extern void thread_switch_context_ex(void **old_rsp, void *new_rsp, uint32_t new_context_type);
extern void thread_restore_context(void *target_rsp, uint32_t context_type);
extern void thread_entry_trampoline(void);

/* Telemetry & Test Structures */
#define SCHED_MAX_CONCURRENCY_STEPS 32

typedef struct {
    int      total_steps;
    int      worker_count;
    int      round_robin_verified;
    int      canaries_verified;
    int      stacks_distinct;
    int      all_terminated;
    int      reaped_count;
    uint32_t step_tids[SCHED_MAX_CONCURRENCY_STEPS];
    int      step_iters[SCHED_MAX_CONCURRENCY_STEPS];
    uint64_t worker_stacks[4];
} sched_concurrency_test_result_t;

int       sched_run_concurrency_test(sched_concurrency_test_result_t *out_result);

#define PREEMPT_MAX_WORKERS 4
#define PREEMPT_MAX_STEPS   32

typedef struct {
    int      total_preemptions;
    int      coop_switches;
    int      workers_completed;
    int      round_robin_interleaved;
    int      canaries_verified;
    int      stacks_distinct;
    int      all_terminated;
    int      reaped_count;
    uint32_t worker_tids[PREEMPT_MAX_WORKERS];
    uint64_t worker_stacks[PREEMPT_MAX_WORKERS];
    uint64_t worker_progress[PREEMPT_MAX_WORKERS];
    uint32_t worker_preemptions[PREEMPT_MAX_WORKERS];
    int      step_count;
    uint32_t step_tids[PREEMPT_MAX_STEPS];
    int      step_phases[PREEMPT_MAX_STEPS];
} sched_preempt_test_result_t;

int       sched_run_preemption_test(sched_preempt_test_result_t *out_result);

/* Test Results Structure for Milestone 10.2 Cooperative Handoff */
typedef struct {
    int      phase_a_executed;
    int      phase_b_yielded;
    int      phase_c_resumed;
    int      phase_d_terminated;
    uint64_t worker_arg_received;
    uint64_t worker_stack_observed;
    uint64_t worker_local_canary;
    uint32_t worker_tid;
    int      worker_exit_code;
} thread_coop_test_result_t;

int       thread_run_cooperative_test(thread_coop_test_result_t *out_result);

/* Inline CPU Flag and Interrupt Helpers for Critical Sections */
#ifdef KERNEL_HOST_TEST
static inline uint64_t cpu_save_flags_and_cli(void) { return 0x202; }
static inline void cpu_restore_flags(uint64_t rflags) { (void)rflags; }
#else
static inline uint64_t cpu_save_flags_and_cli(void)
{
    uint64_t rflags;
    __asm__ volatile (
        "pushfq\n\t"
        "popq %0\n\t"
        "cli"
        : "=r"(rflags)
        :
        : "memory"
    );
    return rflags;
}

static inline void cpu_restore_flags(uint64_t rflags)
{
    __asm__ volatile (
        "pushq %0\n\t"
        "popfq"
        :
        : "r"(rflags)
        : "memory"
    );
}
#endif

#endif /* GMU_KERNEL_THREAD_H */
