#include "thread.h"
#include "sched/sync.h"
#include "mm/heap.h"

#ifdef KERNEL_HOST_TEST
static inline void pic_send_eoi(uint8_t irq) { (void)irq; }
static inline uint64_t timer_get_ticks(void) {
    static uint64_t s_host_ticks = 0;
    return s_host_ticks++;
}
#else
#include "drivers/pic.h"
#include "drivers/timer.h"
#endif

/* Compile-time static assertions for CPU context layout & ABI conformity */
_Static_assert(sizeof(cpu_context_t) == 64, "cpu_context_t must be exactly 64 bytes");
_Static_assert(sizeof(cpu_context_t) % 16 == 0, "cpu_context_t must be 16-byte aligned");
_Static_assert(__builtin_offsetof(cpu_context_t, r15) == 0, "r15 must be at offset 0");
_Static_assert(__builtin_offsetof(cpu_context_t, r14) == 8, "r14 must be at offset 8");
_Static_assert(__builtin_offsetof(cpu_context_t, r13) == 16, "r13 must be at offset 16");
_Static_assert(__builtin_offsetof(cpu_context_t, r12) == 24, "r12 must be at offset 24");
_Static_assert(__builtin_offsetof(cpu_context_t, rbx) == 32, "rbx must be at offset 32");
_Static_assert(__builtin_offsetof(cpu_context_t, rbp) == 40, "rbp must be at offset 40");
_Static_assert(__builtin_offsetof(cpu_context_t, rflags) == 48, "rflags must be at offset 48");
_Static_assert(__builtin_offsetof(cpu_context_t, rip) == 56, "rip must be at offset 56");

/* Compile-time static assertions for TCB layout & ABI conformity (Milestone 10.5 Extended) */
_Static_assert(sizeof(thread_t) == 192, "thread_t must be exactly 192 bytes");
_Static_assert(sizeof(thread_t) % 16 == 0, "thread_t must be 16-byte aligned");
_Static_assert(__builtin_offsetof(thread_t, tid) == 0, "tid offset must be 0");
_Static_assert(__builtin_offsetof(thread_t, name) == 4, "name offset must be 4");
_Static_assert(__builtin_offsetof(thread_t, state) == 36, "state offset must be 36");
_Static_assert(__builtin_offsetof(thread_t, context_type) == 40, "context_type offset must be 40");
_Static_assert(__builtin_offsetof(thread_t, last_sched_reason) == 44, "last_sched_reason offset must be 44");
_Static_assert(__builtin_offsetof(thread_t, stack_base) == 48, "stack_base offset must be 48");
_Static_assert(__builtin_offsetof(thread_t, stack_size) == 56, "stack_size offset must be 56");
_Static_assert(__builtin_offsetof(thread_t, rsp) == 64, "rsp offset must be 64");
_Static_assert(__builtin_offsetof(thread_t, entry) == 72, "entry offset must be 72");
_Static_assert(__builtin_offsetof(thread_t, arg) == 80, "arg offset must be 80");
_Static_assert(__builtin_offsetof(thread_t, exit_status) == 88, "exit_status offset must be 88");
_Static_assert(__builtin_offsetof(thread_t, priority) == 92, "priority offset must be 92");
_Static_assert(__builtin_offsetof(thread_t, ticks_spent) == 96, "ticks_spent offset must be 96");
_Static_assert(__builtin_offsetof(thread_t, sleep_until_tick) == 104, "sleep_until_tick offset must be 104");
_Static_assert(__builtin_offsetof(thread_t, quantum_remaining) == 112, "quantum_remaining offset must be 112");
_Static_assert(__builtin_offsetof(thread_t, quantum_reload) == 116, "quantum_reload offset must be 116");
_Static_assert(__builtin_offsetof(thread_t, quantum_expirations) == 120, "quantum_expirations offset must be 120");
_Static_assert(__builtin_offsetof(thread_t, preempt_count) == 124, "preempt_count offset must be 124");
_Static_assert(__builtin_offsetof(thread_t, next) == 128, "next offset must be 128");
_Static_assert(__builtin_offsetof(thread_t, prev) == 136, "prev offset must be 136");
_Static_assert(__builtin_offsetof(thread_t, wait_next) == 144, "wait_next offset must be 144");
_Static_assert(__builtin_offsetof(thread_t, wait_prev) == 152, "wait_prev offset must be 152");
_Static_assert(__builtin_offsetof(thread_t, wait_queue) == 160, "wait_queue offset must be 160");
_Static_assert(__builtin_offsetof(thread_t, sync_grant) == 168, "sync_grant offset must be 168");
_Static_assert(__builtin_offsetof(thread_t, wait_reason) == 176, "wait_reason offset must be 176");
_Static_assert(__builtin_offsetof(thread_t, queue_membership) == 180, "queue_membership offset must be 180");
_Static_assert(__builtin_offsetof(thread_t, mutexes_held) == 184, "mutexes_held offset must be 184");
_Static_assert(__builtin_offsetof(thread_t, _pad_sync) == 188, "_pad_sync offset must be 188");

/* Reference to static kernel stack allocated in entry.asm */
extern uint8_t kernel_stack[];
extern uint8_t kernel_stack_top[];

/* Static table of Thread Control Blocks */
static thread_t g_thread_table[MAX_THREADS];
static thread_t *g_current_thread = 0;
static uint32_t g_next_tid = 1;
static int g_thread_subsystem_initialized = 0;

/* Ready Queue State (Milestone 10.3) */
static thread_t *g_ready_head = 0;
static thread_t *g_ready_tail = 0;
static int       g_ready_count = 0;

/* Milestone 10.4 Telemetry Counters */
static uint64_t  g_sched_switch_count = 0;
static uint64_t  g_sched_coop_count = 0;
static uint64_t  g_sched_preempt_count = 0;
static uint64_t  g_sched_quantum_expirations = 0;
static uint32_t  g_default_quantum = SCHED_DEFAULT_QUANTUM_TICKS;

uint64_t sched_get_preempt_count(void)
{
    return g_sched_preempt_count;
}

uint64_t sched_get_coop_count(void)
{
    return g_sched_coop_count;
}

uint64_t sched_get_quantum_expirations(void)
{
    return g_sched_quantum_expirations;
}

uint64_t sched_get_switch_count(void)
{
    return g_sched_switch_count;
}

uint32_t sched_get_default_quantum(void)
{
    return g_default_quantum;
}

void sched_set_default_quantum(uint32_t ticks)
{
    if (ticks > 0) {
        g_default_quantum = ticks;
    }
}

int sched_set_thread_quantum(uint32_t tid, uint32_t quantum_ticks)
{
    if (quantum_ticks == 0) return THREAD_ERR_INVALID_PARAM;
    thread_t *t = thread_get_by_id(tid);
    if (!t) return THREAD_ERR_NOT_FOUND;

    uint64_t flags = cpu_save_flags_and_cli();
    t->quantum_reload = quantum_ticks;
    t->quantum_remaining = quantum_ticks;
    cpu_restore_flags(flags);
    return THREAD_OK;
}

int sched_init(void)
{
    uint64_t flags = cpu_save_flags_and_cli();
    g_ready_head = 0;
    g_ready_tail = 0;
    g_ready_count = 0;
    g_sched_switch_count = 0;
    g_sched_coop_count = 0;
    g_sched_preempt_count = 0;
    g_sched_quantum_expirations = 0;
    g_default_quantum = SCHED_DEFAULT_QUANTUM_TICKS;
    cpu_restore_flags(flags);
    return THREAD_OK;
}

int sched_get_ready_count(void)
{
    return g_ready_count;
}

thread_t *sched_get_head(void)
{
    return g_ready_head;
}

thread_t *sched_get_tail(void)
{
    return g_ready_tail;
}

int thread_is_valid_pointer(const thread_t *thread)
{
    if (!thread) return 0;
    uintptr_t addr = (uintptr_t)thread;
    uintptr_t table_start = (uintptr_t)&g_thread_table[0];
    uintptr_t table_end = table_start + sizeof(g_thread_table);

    if (addr < table_start || addr >= table_end || ((addr - table_start) % sizeof(thread_t)) != 0) {
        return 0;
    }
    if (thread->state == THREAD_STATE_UNUSED) {
        return 0;
    }
    return 1;
}

int thread_is_pointer_in_table(const void *ptr)
{
    if (!ptr) return 0;
    uintptr_t addr = (uintptr_t)ptr;
    uintptr_t table_start = (uintptr_t)&g_thread_table[0];
    uintptr_t table_end = table_start + sizeof(g_thread_table);

    if (addr < table_start || addr >= table_end || ((addr - table_start) % sizeof(thread_t)) != 0) {
        return 0;
    }
    return 1;
}

thread_t *thread_get_raw_slot(int idx)
{
    if (idx < 0 || idx >= MAX_THREADS) return 0;
    return &g_thread_table[idx];
}

int sched_is_enqueued(const thread_t *thread)
{
    if (!thread_is_valid_pointer(thread)) return 0;

    uint64_t flags = cpu_save_flags_and_cli();
    thread_t *curr = g_ready_head;
    int limit = MAX_THREADS + 2;
    while (curr && limit-- > 0) {
        if (curr == thread) {
            cpu_restore_flags(flags);
            return 1;
        }
        curr = curr->next;
    }
    cpu_restore_flags(flags);
    return 0;
}

int sched_enqueue(thread_t *thread)
{
    if (!thread) return THREAD_ERR_INVALID_PARAM;
    if (!thread_is_valid_pointer(thread)) {
        return THREAD_ERR_INVALID_PARAM;
    }

    if (thread->state != THREAD_STATE_READY) {
        return THREAD_ERR_STATE;
    }

    /* Single-queue invariant: thread cannot already be enqueued in wait queue */
    if (thread->queue_membership == QUEUE_MEMBER_WAIT || thread->wait_queue != 0) {
        return THREAD_ERR_BUSY;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    /* Duplicate entry prevention */
    thread_t *chk = g_ready_head;
    int limit = MAX_THREADS + 2;
    while (chk && limit-- > 0) {
        if (chk == thread) {
            cpu_restore_flags(flags);
            return THREAD_ERR_BUSY; /* Already in ready queue */
        }
        chk = chk->next;
    }

    thread->next = 0;
    if (!g_ready_head) {
        thread->prev = 0;
        g_ready_head = thread;
        g_ready_tail = thread;
    } else {
        thread->prev = g_ready_tail;
        g_ready_tail->next = thread;
        g_ready_tail = thread;
    }
    thread->queue_membership = QUEUE_MEMBER_READY;
    g_ready_count++;

    cpu_restore_flags(flags);
    return THREAD_OK;
}

thread_t *sched_dequeue(void)
{
    uint64_t flags = cpu_save_flags_and_cli();

    if (!g_ready_head) {
        cpu_restore_flags(flags);
        return 0;
    }

    thread_t *t = g_ready_head;
    g_ready_head = t->next;
    if (g_ready_head) {
        g_ready_head->prev = 0;
    } else {
        g_ready_tail = 0;
    }

    t->next = 0;
    t->prev = 0;
    t->queue_membership = QUEUE_MEMBER_NONE;
    g_ready_count--;

    cpu_restore_flags(flags);
    return t;
}

int sched_remove(thread_t *thread)
{
    if (!thread) return THREAD_ERR_INVALID_PARAM;
    if (!thread_is_valid_pointer(thread)) {
        return THREAD_ERR_INVALID_PARAM;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    /* Verify that the node is indeed present in the ready queue */
    int found = 0;
    thread_t *chk = g_ready_head;
    while (chk) {
        if (chk == thread) {
            found = 1;
            break;
        }
        chk = chk->next;
    }

    if (!found) {
        cpu_restore_flags(flags);
        return THREAD_ERR_NOT_FOUND;
    }

    /* Unlink node */
    if (thread->prev) {
        thread->prev->next = thread->next;
    } else {
        g_ready_head = thread->next;
    }

    if (thread->next) {
        thread->next->prev = thread->prev;
    } else {
        g_ready_tail = thread->prev;
    }

    thread->next = 0;
    thread->prev = 0;
    thread->queue_membership = QUEUE_MEMBER_NONE;
    g_ready_count--;

    cpu_restore_flags(flags);
    return THREAD_OK;
}

static void str_copy_safe(char *dest, const char *src, size_t max_len)
{
    if (!dest || max_len == 0) return;
    size_t i = 0;
    if (src) {
        while (src[i] != '\0' && i + 1 < max_len) {
            dest[i] = src[i];
            i++;
        }
    }
    dest[i] = '\0';
}

int thread_init(void)
{
    for (int i = 0; i < MAX_THREADS; i++) {
        g_thread_table[i].tid = 0;
        g_thread_table[i].name[0] = '\0';
        g_thread_table[i].state = THREAD_STATE_UNUSED;
        g_thread_table[i].context_type = THREAD_CONTEXT_INITIAL;
        g_thread_table[i].last_sched_reason = SCHED_REASON_NONE;
        g_thread_table[i].stack_base = 0;
        g_thread_table[i].stack_size = 0;
        g_thread_table[i].rsp = 0;
        g_thread_table[i].entry = 0;
        g_thread_table[i].arg = 0;
        g_thread_table[i].exit_status = 0;
        g_thread_table[i].priority = 0;
        g_thread_table[i].ticks_spent = 0;
        g_thread_table[i].sleep_until_tick = 0;
        g_thread_table[i].quantum_remaining = 0;
        g_thread_table[i].quantum_reload = 0;
        g_thread_table[i].quantum_expirations = 0;
        g_thread_table[i].preempt_count = 0;
        g_thread_table[i].next = 0;
        g_thread_table[i].prev = 0;
        g_thread_table[i].wait_next = 0;
        g_thread_table[i].wait_prev = 0;
        g_thread_table[i].wait_queue = 0;
        g_thread_table[i].sync_grant = 0;
        g_thread_table[i].wait_reason = WAIT_REASON_NONE;
        g_thread_table[i].queue_membership = QUEUE_MEMBER_NONE;
        g_thread_table[i].mutexes_held = 0;
        g_thread_table[i]._pad_sync = 0;
    }

    /* Slot 0 is reserved for the initial executing kernel main thread */
    thread_t *main_t = &g_thread_table[0];
    main_t->tid = 0;
    str_copy_safe(main_t->name, "kernel_main", sizeof(main_t->name));
    main_t->state = THREAD_STATE_RUNNING;
    main_t->context_type = THREAD_CONTEXT_COOPERATIVE;
    main_t->last_sched_reason = SCHED_REASON_NONE;
    main_t->stack_base = (void *)kernel_stack;
    main_t->stack_size = 65536;
    main_t->rsp = 0; /* Live active stack in CPU RSP */
    main_t->entry = 0;
    main_t->arg = 0;
    main_t->exit_status = 0;
    main_t->priority = 0;
    main_t->ticks_spent = 0;
    main_t->sleep_until_tick = 0;
    main_t->quantum_reload = g_default_quantum;
    main_t->quantum_remaining = g_default_quantum;
    main_t->quantum_expirations = 0;
    main_t->preempt_count = 0;
    main_t->next = 0;
    main_t->prev = 0;
    main_t->wait_next = 0;
    main_t->wait_prev = 0;
    main_t->wait_queue = 0;
    main_t->sync_grant = 0;
    main_t->wait_reason = WAIT_REASON_NONE;
    main_t->queue_membership = QUEUE_MEMBER_NONE;
    main_t->mutexes_held = 0;
    main_t->_pad_sync = 0;

    g_current_thread = main_t;
    g_next_tid = 1;
    g_thread_subsystem_initialized = 1;

    sched_init();

    return THREAD_OK;
}

thread_t *thread_create(const char *name, thread_entry_t entry, void *arg, size_t stack_size)
{
    if (!g_thread_subsystem_initialized) {
        thread_init();
    }

    /* 1. Parameter Validation */
    if (!entry) {
        return 0;
    }

    if (stack_size == 0) {
        stack_size = THREAD_DEFAULT_STACK_SIZE;
    }

    if (stack_size < THREAD_MIN_STACK_SIZE || stack_size > THREAD_MAX_STACK_SIZE) {
        return 0;
    }

    /* Round stack size up to 16-byte alignment */
    stack_size = (stack_size + 15) & ~15ULL;

    /* 2. Find free TCB slot */
    thread_t *t = 0;
    for (int i = 1; i < MAX_THREADS; i++) {
        if (g_thread_table[i].state == THREAD_STATE_UNUSED) {
            t = &g_thread_table[i];
            break;
        }
    }

    if (!t) {
        return 0; /* Thread table full */
    }

    /* Temporarily claim slot to avoid races */
    t->state = THREAD_STATE_NEW;

    /* 3. Allocate Kernel Stack */
    void *stack = kmalloc(stack_size);
    if (!stack) {
        t->state = THREAD_STATE_UNUSED;
        return 0; /* Memory allocation failed */
    }

    /* Zero the allocated stack space */
    uint8_t *sbytes = (uint8_t *)stack;
    for (size_t b = 0; b < stack_size; b++) {
        sbytes[b] = 0;
    }

    /* 4. Construct Initial CPU Context Frame
     * The stack grows downward from stack_top.
     * stack_top must be 16-byte aligned.
     */
    uintptr_t stack_top = (uintptr_t)stack + stack_size;
    stack_top &= ~0xFULL; /* Ensure 16-byte alignment */

    /* Reserve space for cpu_context_t (64 bytes) */
    cpu_context_t *ctx = (cpu_context_t *)(stack_top - sizeof(cpu_context_t));

    /* Initialize register context:
     * - RIP points to thread_entry_trampoline
     * - RFLAGS has IF (bit 9) set and bit 1 reserved set (0x202)
     * - R12 holds the entry function pointer
     * - R13 holds the argument pointer
     * - RBP is 0 (clean frame base)
     * - Other GPRs are 0
     */
    ctx->r15 = 0;
    ctx->r14 = 0;
    ctx->r13 = (uint64_t)arg;
    ctx->r12 = (uint64_t)entry;
    ctx->rbx = 0;
    ctx->rbp = 0;
    ctx->rflags = 0x202; /* IF=1, reserved bit 1=1 */
    ctx->rip = (uint64_t)thread_entry_trampoline;

    /* 5. Initialize TCB fields */
    t->tid = g_next_tid++;
    if (name && name[0] != '\0') {
        str_copy_safe(t->name, name, sizeof(t->name));
    } else {
        str_copy_safe(t->name, "unnamed_thread", sizeof(t->name));
    }

    t->context_type = THREAD_CONTEXT_INITIAL;
    t->last_sched_reason = SCHED_REASON_NONE;
    t->stack_base = stack;
    t->stack_size = stack_size;
    t->rsp = (void *)ctx;
    t->entry = entry;
    t->arg = arg;
    t->exit_status = 0;
    t->priority = 0;
    t->ticks_spent = 0;
    t->sleep_until_tick = 0;
    t->quantum_reload = g_default_quantum;
    t->quantum_remaining = g_default_quantum;
    t->quantum_expirations = 0;
    t->preempt_count = 0;
    t->next = 0;
    t->prev = 0;
    t->wait_next = 0;
    t->wait_prev = 0;
    t->wait_queue = 0;
    t->sync_grant = 0;
    t->wait_reason = WAIT_REASON_NONE;
    t->queue_membership = QUEUE_MEMBER_NONE;
    t->mutexes_held = 0;
    t->_pad_sync = 0;

    /* State transition: NEW -> READY (Prepared and waiting to run) */
    t->state = THREAD_STATE_READY;
    sched_enqueue(t);

    return t;
}

int thread_destroy(uint32_t tid)
{
    if (!g_thread_subsystem_initialized) {
        return THREAD_ERR_STATE;
    }

    thread_t *t = thread_get_by_id(tid);
    if (!t || t->state == THREAD_STATE_UNUSED) {
        return THREAD_ERR_NOT_FOUND;
    }

    /* Safety: Cannot destroy currently executing thread */
    if (t == g_current_thread || t->state == THREAD_STATE_RUNNING) {
        return THREAD_ERR_BUSY;
    }

    /* Remove from ready queue if present */
    sched_remove(t);

    /* If waiting in a wait queue, remove it safely */
    if (t->queue_membership == QUEUE_MEMBER_WAIT && t->wait_queue) {
        wait_queue_remove((wait_queue_t *)t->wait_queue, t);
    }

    /* Free allocated stack if not the statically allocated kernel main stack */
    if (t->stack_base && t->stack_base != (void *)kernel_stack) {
        kfree(t->stack_base);
    }

    /* Reset TCB */
    t->tid = 0;
    t->state = THREAD_STATE_TERMINATED;
    t->context_type = THREAD_CONTEXT_INITIAL;
    t->last_sched_reason = SCHED_REASON_NONE;
    t->stack_base = 0;
    t->stack_size = 0;
    t->rsp = 0;
    t->entry = 0;
    t->arg = 0;
    t->name[0] = '\0';
    t->quantum_remaining = 0;
    t->quantum_reload = 0;
    t->quantum_expirations = 0;
    t->preempt_count = 0;
    t->next = 0;
    t->prev = 0;
    t->wait_next = 0;
    t->wait_prev = 0;
    t->wait_queue = 0;
    t->sync_grant = 0;
    t->wait_reason = WAIT_REASON_NONE;
    t->queue_membership = QUEUE_MEMBER_NONE;
    t->mutexes_held = 0;
    t->_pad_sync = 0;
    t->state = THREAD_STATE_UNUSED;

    return THREAD_OK;
}

thread_t *thread_get_current(void)
{
    if (!g_thread_subsystem_initialized) {
        thread_init();
    }
    return g_current_thread;
}

thread_t *thread_get_by_id(uint32_t tid)
{
    if (!g_thread_subsystem_initialized) {
        return 0;
    }

    for (int i = 0; i < MAX_THREADS; i++) {
        if (g_thread_table[i].state != THREAD_STATE_UNUSED && g_thread_table[i].tid == tid) {
            return &g_thread_table[i];
        }
    }
    return 0;
}

thread_t *thread_get_at_index(int idx)
{
    if (!g_thread_subsystem_initialized || idx < 0 || idx >= MAX_THREADS) {
        return 0;
    }
    if (g_thread_table[idx].state == THREAD_STATE_UNUSED) {
        return 0;
    }
    return &g_thread_table[idx];
}

int thread_get_count(void)
{
    if (!g_thread_subsystem_initialized) {
        return 0;
    }

    int count = 0;
    for (int i = 0; i < MAX_THREADS; i++) {
        if (g_thread_table[i].state != THREAD_STATE_UNUSED) {
            count++;
        }
    }
    return count;
}

int thread_switch_to(thread_t *target)
{
    if (!g_thread_subsystem_initialized) {
        return THREAD_ERR_STATE;
    }

    uintptr_t target_addr = (uintptr_t)target;

    /* 1. Target address must not be NULL */
    if (!target) {
        return THREAD_ERR_INVALID_PARAM;
    }

    /* 2. Target pointer must lie within g_thread_table bounds and match alignment stride */
    uintptr_t table_start = (uintptr_t)&g_thread_table[0];
    uintptr_t table_end = table_start + sizeof(g_thread_table);

    if (target_addr < table_start || target_addr >= table_end) {
        return THREAD_ERR_INVALID_PARAM;
    }

    if ((target_addr - table_start) % sizeof(thread_t) != 0) {
        return THREAD_ERR_INVALID_PARAM;
    }

    /* 3. Target cannot be UNUSED slot */
    if (target->state == THREAD_STATE_UNUSED) {
        return THREAD_ERR_NOT_FOUND;
    }

    /* 4. Target cannot be the currently running thread (avoid self-switch corruption) */
    if (target == g_current_thread) {
        return THREAD_ERR_BUSY;
    }

    /* 5. Target must be in READY state */
    if (target->state != THREAD_STATE_READY) {
        return THREAD_ERR_STATE;
    }

    /* 6. Enter critical section */
    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *prev = g_current_thread;

    /* Transition outgoing thread state: RUNNING -> READY */
    prev->state = THREAD_STATE_READY;
    prev->context_type = THREAD_CONTEXT_COOPERATIVE;
    prev->last_sched_reason = SCHED_REASON_YIELD;
    prev->quantum_remaining = prev->quantum_reload;

    /* Transition incoming thread state: READY -> RUNNING */
    target->state = THREAD_STATE_RUNNING;
    target->last_sched_reason = SCHED_REASON_DISPATCH;
    target->quantum_remaining = target->quantum_reload;
    g_current_thread = target;
    g_sched_coop_count++;
    g_sched_switch_count++;

    /* Perform low-level 64-bit architecture context switch */
    thread_switch_context_ex(&prev->rsp, target->rsp, (uint32_t)target->context_type);

    /* When execution resumes here, this thread has been switched back to */
    g_current_thread = prev;
    prev->state = THREAD_STATE_RUNNING;

    cpu_restore_flags(flags);
    return THREAD_OK;
}

int thread_yield_to(thread_t *target)
{
    if (!target) {
        if (g_thread_table[0].state != THREAD_STATE_UNUSED) {
            target = &g_thread_table[0];
        } else {
            return THREAD_ERR_INVALID_PARAM;
        }
    }
    return thread_switch_to(target);
}

void thread_yield(void)
{
    if (!g_thread_subsystem_initialized) {
        return;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = g_current_thread;
    if (!curr) {
        cpu_restore_flags(flags);
        return;
    }

    /* 1. Dequeue the next runnable thread from ready queue */
    thread_t *next = sched_dequeue();

    /* 2. Handle empty ready queue */
    if (!next) {
        /* If current thread is still RUNNING, it simply continues execution */
        if (curr->state == THREAD_STATE_RUNNING) {
            cpu_restore_flags(flags);
            return;
        }

        /* If current thread cannot continue, fallback to bootstrap thread if available */
        if (curr->tid != 0 && g_thread_table[0].state != THREAD_STATE_UNUSED) {
            next = &g_thread_table[0];
        } else {
            /* Idle loop fallback: wait for interrupts with interrupts enabled, then re-check */
            while (g_ready_count == 0) {
                __asm__ volatile ("sti; hlt; cli");
            }
            next = sched_dequeue();
        }
    }

    if (next && next != curr) {
        /* If outgoing thread is RUNNING, transition to READY and append to ready queue tail */
        if (curr->state == THREAD_STATE_RUNNING) {
            curr->state = THREAD_STATE_READY;
            curr->context_type = THREAD_CONTEXT_COOPERATIVE;
            curr->last_sched_reason = SCHED_REASON_YIELD;
            curr->quantum_remaining = curr->quantum_reload;
            sched_enqueue(curr);
        }

        /* Transition incoming thread to RUNNING */
        next->state = THREAD_STATE_RUNNING;
        next->last_sched_reason = SCHED_REASON_DISPATCH;
        next->quantum_remaining = next->quantum_reload;
        g_current_thread = next;
        g_sched_coop_count++;
        g_sched_switch_count++;

        /* Architecture context switch */
        thread_switch_context_ex(&curr->rsp, next->rsp, (uint32_t)next->context_type);

        /* When execution resumes here, this thread has been switched back to */
        g_current_thread = curr;
        curr->state = THREAD_STATE_RUNNING;
    }

    cpu_restore_flags(flags);
}

/*
 * Milestone 10.5: Blocking & Wait Queue Integration APIs
 */

int thread_block_current(struct wait_queue *wq, wait_reason_t reason)
{
    if (!g_thread_subsystem_initialized) return THREAD_ERR_STATE;
    if (!wq) return THREAD_ERR_INVALID_PARAM;

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = g_current_thread;
    if (!curr || curr->state != THREAD_STATE_RUNNING) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE;
    }

    /* Enqueue current thread into wait queue */
    int ret = wait_queue_enqueue((wait_queue_t *)wq, curr);
    if (ret != THREAD_OK) {
        cpu_restore_flags(flags);
        return ret;
    }

    /* Transition state to BLOCKED */
    curr->state = THREAD_STATE_BLOCKED;
    curr->wait_reason = reason;
    curr->context_type = THREAD_CONTEXT_COOPERATIVE;
    curr->last_sched_reason = SCHED_REASON_YIELD;
    curr->quantum_remaining = curr->quantum_reload;

    /* Dequeue next ready thread */
    thread_t *next = sched_dequeue();
    if (!next) {
        if (curr->tid != 0 && g_thread_table[0].state != THREAD_STATE_UNUSED && g_thread_table[0].state == THREAD_STATE_READY) {
            next = &g_thread_table[0];
        } else {
#ifdef KERNEL_HOST_TEST
            cpu_restore_flags(flags);
            return THREAD_ERR_BUSY;
#else
            while (g_ready_count == 0) {
                __asm__ volatile ("sti; hlt; cli");
            }
            next = sched_dequeue();
#endif
        }
    }

    if (next && next != curr) {
        next->state = THREAD_STATE_RUNNING;
        next->last_sched_reason = SCHED_REASON_DISPATCH;
        next->quantum_remaining = next->quantum_reload;
        g_current_thread = next;
        g_sched_coop_count++;
        g_sched_switch_count++;

        /* Architecture context switch */
        thread_switch_context_ex(&curr->rsp, next->rsp, (uint32_t)next->context_type);

        /* Resumption: thread has unblocked and was dispatched */
        g_current_thread = curr;
        curr->state = THREAD_STATE_RUNNING;
        curr->wait_reason = WAIT_REASON_NONE;
    }

    cpu_restore_flags(flags);
    return THREAD_OK;
}

int thread_unblock(thread_t *thread)
{
    if (!thread) return THREAD_ERR_INVALID_PARAM;
    if (!thread_is_valid_pointer(thread)) return THREAD_ERR_INVALID_PARAM;

    uint64_t flags = cpu_save_flags_and_cli();

    if (thread->state != THREAD_STATE_BLOCKED) {
        cpu_restore_flags(flags);
        return THREAD_ERR_STATE;
    }

    /* Transition state: BLOCKED -> READY */
    thread->state = THREAD_STATE_READY;
    thread->wait_reason = WAIT_REASON_NONE;
    int ret = sched_enqueue(thread);

    cpu_restore_flags(flags);
    return ret;
}

int thread_wake_waiters(struct wait_queue *wq, int max_wake)
{
    if (!wq) return THREAD_ERR_INVALID_PARAM;

    uint64_t flags = cpu_save_flags_and_cli();
    int count = 0;

    while (max_wake <= 0 || count < max_wake) {
        thread_t *th = wait_queue_dequeue((wait_queue_t *)wq);
        if (!th) break;
        if (thread_unblock(th) == THREAD_OK) {
            count++;
        }
    }

    cpu_restore_flags(flags);
    return count;
}

void thread_exit(int status)
{
    uint64_t flags = cpu_save_flags_and_cli();

    if (g_current_thread) {
        thread_t *terminating = g_current_thread;
        terminating->exit_status = status;
        terminating->state = THREAD_STATE_TERMINATED;
        terminating->last_sched_reason = SCHED_REASON_EXIT;

        /* Termination policy: check if thread holds mutexes */
        if (terminating->mutexes_held > 0) {
            terminating->exit_status = -99;
        }

        /* If thread was enqueued in a wait queue, clean it */
        if (terminating->queue_membership == QUEUE_MEMBER_WAIT && terminating->wait_queue) {
            wait_queue_remove((wait_queue_t *)terminating->wait_queue, terminating);
        }

        /* Unlink terminated thread from ready queue */
        sched_remove(terminating);

        /* Pick next runnable thread from ready queue */
        thread_t *next = sched_dequeue();

        if (!next) {
            /* No threads in ready queue: if worker exiting, return to bootstrap thread */
            if (terminating->tid != 0 && g_thread_table[0].state != THREAD_STATE_UNUSED) {
                next = &g_thread_table[0];
            }
        }

        if (next && next != terminating) {
            next->state = THREAD_STATE_RUNNING;
            next->last_sched_reason = SCHED_REASON_DISPATCH;
            next->quantum_remaining = next->quantum_reload;
            g_current_thread = next;
            g_sched_coop_count++;
            g_sched_switch_count++;

            /* Switch away from terminating thread's stack to next thread stack */
            thread_restore_context(next->rsp, (uint32_t)next->context_type);
            /* Unreachable */
        }
    }

    cpu_restore_flags(flags);

    /* Idle halt loop fallback */
    while (1) {
        __asm__ volatile ("cli; hlt");
    }
}

int thread_reap_terminated(void)
{
    if (!g_thread_subsystem_initialized) return 0;

    uint64_t flags = cpu_save_flags_and_cli();
    int reaped = 0;

    for (int i = 1; i < MAX_THREADS; i++) {
        thread_t *t = &g_thread_table[i];
        if (t->state == THREAD_STATE_TERMINATED) {
            /* Cannot destroy currently running thread */
            if (t == g_current_thread) continue;

            sched_remove(t);

            if (t->queue_membership == QUEUE_MEMBER_WAIT && t->wait_queue) {
                wait_queue_remove((wait_queue_t *)t->wait_queue, t);
            }

            if (t->stack_base && t->stack_base != (void *)kernel_stack) {
                kfree(t->stack_base);
            }

            t->stack_base = 0;
            t->stack_size = 0;
            t->rsp = 0;
            t->entry = 0;
            t->arg = 0;
            t->name[0] = '\0';
            t->next = 0;
            t->prev = 0;
            t->wait_next = 0;
            t->wait_prev = 0;
            t->wait_queue = 0;
            t->sync_grant = 0;
            t->wait_reason = WAIT_REASON_NONE;
            t->queue_membership = QUEUE_MEMBER_NONE;
            t->mutexes_held = 0;
            t->_pad_sync = 0;
            t->context_type = THREAD_CONTEXT_INITIAL;
            t->last_sched_reason = SCHED_REASON_NONE;
            t->quantum_remaining = 0;
            t->quantum_reload = 0;
            t->quantum_expirations = 0;
            t->preempt_count = 0;
            t->tid = 0;
            t->state = THREAD_STATE_UNUSED;

            reaped++;
        }
    }

    cpu_restore_flags(flags);
    return reaped;
}

/*
 * Milestone 10.4: Timer Interrupt Preemption Handler
 *
 * Called on every 8254 PIT tick (100 Hz).
 * Decrements the currently executing thread's remaining quantum.
 * If the quantum expires and other READY threads exist in the FIFO queue,
 * preempts the current thread, saves its 176-byte interrupt frame at frame,
 * moves it to READY at queue tail, selects the next thread, acknowledges
 * the PIC IRQ0 via EOI, and restores the incoming thread's CPU context.
 */
int sched_timer_tick(void *frame)
{
    if (!g_thread_subsystem_initialized || !frame) {
        return 0;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = g_current_thread;
    if (!curr || curr->state != THREAD_STATE_RUNNING) {
        cpu_restore_flags(flags);
        return 0;
    }

    curr->ticks_spent++;

    /* Decrement quantum countdown */
    if (curr->quantum_remaining > 0) {
        curr->quantum_remaining--;
    }

    /* Check whether quantum has expired */
    if (curr->quantum_remaining > 0) {
        cpu_restore_flags(flags);
        return 0; /* Quantum not yet expired, continue running */
    }

    /* Quantum has expired */
    curr->quantum_expirations++;
    g_sched_quantum_expirations++;

    /* If no competing threads in ready queue, reload and continue without self-switch */
    if (g_ready_count <= 0) {
        curr->quantum_remaining = curr->quantum_reload;
        cpu_restore_flags(flags);
        return 0;
    }

    /* Dequeue next ready thread */
    thread_t *next = sched_dequeue();
    if (!next) {
        curr->quantum_remaining = curr->quantum_reload;
        cpu_restore_flags(flags);
        return 0;
    }

    /* Save interrupted thread state */
    curr->rsp = frame;
    curr->context_type = THREAD_CONTEXT_INTERRUPT;
    curr->state = THREAD_STATE_READY;
    curr->last_sched_reason = SCHED_REASON_PREEMPT;
    curr->preempt_count++;
    curr->quantum_remaining = curr->quantum_reload; /* Reload for next turn */

    sched_enqueue(curr);

    /* Transition incoming thread to RUNNING */
    next->state = THREAD_STATE_RUNNING;
    next->last_sched_reason = SCHED_REASON_DISPATCH;
    next->quantum_remaining = next->quantum_reload;
    g_current_thread = next;
    g_sched_preempt_count++;
    g_sched_switch_count++;

    /* Send EOI to PIC for IRQ0 before restoring incoming thread */
    pic_send_eoi(0);

#ifdef KERNEL_HOST_TEST
    /* In host test mode, state transition is completed without executing Ring 0 iretq */
    cpu_restore_flags(flags);
    return 1;
#else
    /* Transfer execution to next thread */
    thread_restore_context(next->rsp, (uint32_t)next->context_type);

    /* Unreachable */
    cpu_restore_flags(flags);
    return 1;
#endif
}

/*
 * Controlled Bootstrap-to-Worker Cooperative Execution Test (Milestone 10.2)
 */
static volatile thread_coop_test_result_t g_coop_test_data;

static void coop_worker_entry(void *arg)
{
    /* Phase A: Record execution evidence and received argument */
    g_coop_test_data.phase_a_executed = 1;
    g_coop_test_data.worker_arg_received = (uint64_t)arg;

    /* Observe active stack pointer */
    uint64_t sp = 0;
    __asm__ volatile ("mov %%rsp, %0" : "=r"(sp));
    g_coop_test_data.worker_stack_observed = sp;

    /* Place a distinct canary value in local stack storage */
    volatile uint64_t local_canary = 0xDEADC0DEBEEFCAFEULL;
    g_coop_test_data.worker_local_canary = local_canary;

    /* Phase B: Voluntarily yield back to bootstrap thread (TID 0) */
    g_coop_test_data.phase_b_yielded = 1;
    thread_yield_to(0); /* Yields to bootstrap thread */

    /* Phase C: Resumed! Verify local stack variable survived suspension */
    if (local_canary == 0xDEADC0DEBEEFCAFEULL) {
        g_coop_test_data.phase_c_resumed = 1;
    }

    /* Phase D: Exit cleanly with status code 42 */
    thread_exit(42);
}

int thread_run_cooperative_test(thread_coop_test_result_t *out_result)
{
    if (!g_thread_subsystem_initialized) {
        thread_init();
    }

    /* Clear test telemetry */
    g_coop_test_data.phase_a_executed = 0;
    g_coop_test_data.phase_b_yielded = 0;
    g_coop_test_data.phase_c_resumed = 0;
    g_coop_test_data.phase_d_terminated = 0;
    g_coop_test_data.worker_arg_received = 0;
    g_coop_test_data.worker_stack_observed = 0;
    g_coop_test_data.worker_local_canary = 0;
    g_coop_test_data.worker_tid = 0;
    g_coop_test_data.worker_exit_code = 0;

    /* 1. Bootstrap thread creates worker */
    thread_t *worker = thread_create("coop_worker", coop_worker_entry, (void *)0x12345678ULL, 16384);
    if (!worker) {
        return -1;
    }
    g_coop_test_data.worker_tid = worker->tid;

    /* Verify initial state is READY */
    if (worker->state != THREAD_STATE_READY) {
        thread_destroy(worker->tid);
        return -2;
    }

    /* Phase A: Switch to worker */
    int r1 = thread_switch_to(worker);
    if (r1 != THREAD_OK) {
        thread_destroy(worker->tid);
        return -3;
    }

    /* Phase B Check: Worker yielded back to bootstrap thread */
    if (g_coop_test_data.phase_a_executed != 1 ||
        g_coop_test_data.phase_b_yielded != 1 ||
        g_coop_test_data.worker_arg_received != 0x12345678ULL ||
        worker->state != THREAD_STATE_READY) {
        thread_destroy(worker->tid);
        return -4;
    }

    /* Verify worker executed on its own stack buffer */
    uint64_t w_stack_base = (uint64_t)worker->stack_base;
    uint64_t w_stack_top  = w_stack_base + worker->stack_size;
    if (g_coop_test_data.worker_stack_observed < w_stack_base ||
        g_coop_test_data.worker_stack_observed >= w_stack_top) {
        thread_destroy(worker->tid);
        return -5;
    }

    /* Phase C: Switch back to worker to resume it */
    int r2 = thread_switch_to(worker);
    if (r2 != THREAD_OK) {
        thread_destroy(worker->tid);
        return -6;
    }

    /* Phase D Check: Worker completed and exited */
    if (worker->state != THREAD_STATE_TERMINATED ||
        worker->exit_status != 42 ||
        g_coop_test_data.phase_c_resumed != 1) {
        thread_destroy(worker->tid);
        return -7;
    }

    g_coop_test_data.phase_d_terminated = 1;
    g_coop_test_data.worker_exit_code = worker->exit_status;

    /* Safely destroy terminated worker now that CPU is executing on bootstrap stack */
    int r_dest = thread_destroy(worker->tid);
    if (r_dest != THREAD_OK) {
        return -8;
    }

    if (out_result) {
        *out_result = g_coop_test_data;
    }

    return 0; /* All 4 phases passed */
}

/*
 * Milestone 10.3: Multi-Worker Cooperative Round-Robin Concurrency Test
 */
static volatile int g_sched_test_step = 0;
static volatile sched_concurrency_test_result_t g_sched_test_result;

static void sched_concurrency_worker_entry(void *arg)
{
    uint64_t worker_id = (uint64_t)arg;
    thread_t *self = thread_get_current();
    uint32_t tid = self ? self->tid : 0;

    /* Observe active stack pointer */
    uint64_t sp = 0;
    __asm__ volatile ("mov %%rsp, %0" : "=r"(sp));
    if (worker_id >= 1 && worker_id <= 3) {
        g_sched_test_result.worker_stacks[worker_id] = sp;
    }

    /* Distinct local stack canary value */
    volatile uint64_t canary = 0xAA000000ULL | (worker_id << 16) | (tid & 0xFFFF);

    for (int iter = 1; iter <= 3; iter++) {
        /* Record step inside critical section */
        uint64_t flags = cpu_save_flags_and_cli();
        int s = g_sched_test_step;
        if (s < SCHED_MAX_CONCURRENCY_STEPS) {
            g_sched_test_result.step_tids[s] = tid;
            g_sched_test_result.step_iters[s] = iter;
            g_sched_test_step++;
            g_sched_test_result.total_steps = g_sched_test_step;
        }
        cpu_restore_flags(flags);

        /* Voluntarily yield using round-robin scheduler */
        thread_yield();

        /* Resumed: check canary */
        if (canary != (0xAA000000ULL | (worker_id << 16) | (tid & 0xFFFF))) {
            g_sched_test_result.canaries_verified = 0;
        }
    }

    /* Exit cleanly */
    thread_exit(100 + (int)worker_id);
}

int sched_run_concurrency_test(sched_concurrency_test_result_t *out_result)
{
    if (!g_thread_subsystem_initialized) {
        thread_init();
    }

    /* Clear test telemetry */
    g_sched_test_step = 0;
    for (int i = 0; i < SCHED_MAX_CONCURRENCY_STEPS; i++) {
        g_sched_test_result.step_tids[i] = 0;
        g_sched_test_result.step_iters[i] = 0;
    }
    for (int i = 0; i < 4; i++) {
        g_sched_test_result.worker_stacks[i] = 0;
    }
    g_sched_test_result.total_steps = 0;
    g_sched_test_result.worker_count = 3;
    g_sched_test_result.round_robin_verified = 0;
    g_sched_test_result.canaries_verified = 1;
    g_sched_test_result.stacks_distinct = 0;
    g_sched_test_result.all_terminated = 0;
    g_sched_test_result.reaped_count = 0;

    /* 1. Create 3 worker threads (automatically enqueued into ready queue) */
    thread_t *wA = thread_create("worker_A", sched_concurrency_worker_entry, (void *)1, 16384);
    thread_t *wB = thread_create("worker_B", sched_concurrency_worker_entry, (void *)2, 16384);
    thread_t *wC = thread_create("worker_C", sched_concurrency_worker_entry, (void *)3, 16384);

    if (!wA || !wB || !wC) {
        if (wA) thread_destroy(wA->tid);
        if (wB) thread_destroy(wB->tid);
        if (wC) thread_destroy(wC->tid);
        return -1;
    }

    uint32_t tid_A = wA->tid;
    uint32_t tid_B = wB->tid;
    uint32_t tid_C = wC->tid;

    /* 2. Bootstrap thread yields to let workers run in round-robin order */
    for (int y = 0; y < 10; y++) {
        if (wA->state == THREAD_STATE_TERMINATED &&
            wB->state == THREAD_STATE_TERMINATED &&
            wC->state == THREAD_STATE_TERMINATED) {
            break;
        }
        thread_yield();
    }

    /* 3. Verification */
    if (wA->state == THREAD_STATE_TERMINATED &&
        wB->state == THREAD_STATE_TERMINATED &&
        wC->state == THREAD_STATE_TERMINATED) {
        g_sched_test_result.all_terminated = 1;
    } else {
        return -2;
    }

    /* Verify step count: 3 workers * 3 iterations = 9 steps */
    if (g_sched_test_result.total_steps != 9) {
        return -3;
    }

    /* Verify strict round-robin sequence: A1 -> B1 -> C1 -> A2 -> B2 -> C2 -> A3 -> B3 -> C3 */
    int rr_ok = 1;
    for (int iter = 1; iter <= 3; iter++) {
        int base = (iter - 1) * 3;
        if (g_sched_test_result.step_tids[base + 0] != tid_A || g_sched_test_result.step_iters[base + 0] != iter ||
            g_sched_test_result.step_tids[base + 1] != tid_B || g_sched_test_result.step_iters[base + 1] != iter ||
            g_sched_test_result.step_tids[base + 2] != tid_C || g_sched_test_result.step_iters[base + 2] != iter) {
            rr_ok = 0;
            break;
        }
    }
    g_sched_test_result.round_robin_verified = rr_ok;
    if (!rr_ok) return -4;

    /* Verify stack distinctness */
    uint64_t sp_A = g_sched_test_result.worker_stacks[1];
    uint64_t sp_B = g_sched_test_result.worker_stacks[2];
    uint64_t sp_C = g_sched_test_result.worker_stacks[3];

    if (sp_A != 0 && sp_B != 0 && sp_C != 0 &&
        sp_A != sp_B && sp_B != sp_C && sp_A != sp_C) {
        g_sched_test_result.stacks_distinct = 1;
    } else {
        return -5;
    }

    /* 4. Reap terminated worker stacks safely on bootstrap stack */
    int reaped = thread_reap_terminated();
    g_sched_test_result.reaped_count = reaped;
    if (reaped < 3) {
        return -6;
    }

    if (out_result) {
        *out_result = g_sched_test_result;
    }

    return 0; /* All checks passed */
}

/*
 * Milestone 10.4: Real Timer-Driven Preemptive Scheduling Demonstration
 *
 * Spawns 3 CPU-bound worker threads that execute busy computation loops
 * WITHOUT ever calling thread_yield(), thread_yield_to(), or any cooperative
 * scheduling function. The PIT timer interrupt (100 Hz) preempts each worker
 * after its 5-tick quantum expires, switching control to the next worker.
 */
static volatile int g_preempt_workers_done = 0;
static volatile int g_preempt_step_count = 0;
static uint32_t g_preempt_step_tids[PREEMPT_MAX_STEPS];
static int g_preempt_step_phases[PREEMPT_MAX_STEPS];
static uint64_t g_preempt_worker_stacks[PREEMPT_MAX_WORKERS];
static uint64_t g_preempt_worker_progress[PREEMPT_MAX_WORKERS];
static volatile int g_preempt_canaries_ok = 1;

static void preempt_worker_entry(void *arg)
{
    uint64_t worker_id = (uint64_t)arg;
    thread_t *curr = thread_get_current();
    if (!curr) {
        thread_exit(-1);
    }

    uint32_t tid = curr->tid;

    /* Observe stack pointer */
    uint64_t sp = 0;
    __asm__ volatile ("mov %%rsp, %0" : "=r"(sp));
    if (worker_id >= 1 && worker_id <= 3) {
        g_preempt_worker_stacks[worker_id] = sp;
    }

    volatile uint64_t canary = 0xCC000000ULL | (worker_id << 16) | (uint64_t)tid;

    /* Execute 3 CPU-bound computation phases WITHOUT calling thread_yield() */
    for (int phase = 1; phase <= 3; phase++) {
        /* Record entry to phase */
        uint64_t flags = cpu_save_flags_and_cli();
        if (g_preempt_step_count < PREEMPT_MAX_STEPS) {
            int idx = g_preempt_step_count++;
            g_preempt_step_tids[idx] = tid;
            g_preempt_step_phases[idx] = phase;
        }
        cpu_restore_flags(flags);

        /* CPU-bound workload: busy-wait for at least 8 timer ticks (longer than 5-tick quantum).
         * During this loop, timer interrupts fire, expire the quantum, and PREEMPT this worker.
         * The worker NEVER calls thread_yield()! */
        uint64_t start_ticks = timer_get_ticks();
        volatile uint64_t dummy = 0;
        while (timer_get_ticks() < start_ticks + 8) {
            for (volatile int k = 0; k < 5000; k++) {
                dummy += (uint64_t)(k * 37) ^ canary;
            }
        }

        g_preempt_worker_progress[worker_id]++;

        /* Verify local stack canary remains intact after preemption and resumption */
        if (canary != (0xCC000000ULL | (worker_id << 16) | (uint64_t)tid)) {
            g_preempt_canaries_ok = 0;
        }
    }

    g_preempt_workers_done++;
    thread_exit(200 + (int)worker_id);
}

int sched_run_preemption_test(sched_preempt_test_result_t *out_result)
{
    if (!g_thread_subsystem_initialized || !out_result) {
        return THREAD_ERR_INVALID_PARAM;
    }

    for (int i = 0; i < PREEMPT_MAX_STEPS; i++) {
        out_result->step_tids[i] = 0;
        out_result->step_phases[i] = 0;
    }
    for (int i = 0; i < PREEMPT_MAX_WORKERS; i++) {
        out_result->worker_tids[i] = 0;
        out_result->worker_stacks[i] = 0;
        out_result->worker_progress[i] = 0;
        out_result->worker_preemptions[i] = 0;
    }
    out_result->total_preemptions = 0;
    out_result->coop_switches = 0;
    out_result->workers_completed = 0;
    out_result->round_robin_interleaved = 0;
    out_result->canaries_verified = 0;
    out_result->stacks_distinct = 0;
    out_result->all_terminated = 0;
    out_result->reaped_count = 0;
    out_result->step_count = 0;

    g_preempt_workers_done = 0;
    g_preempt_step_count = 0;
    g_preempt_canaries_ok = 1;
    for (int i = 0; i < PREEMPT_MAX_WORKERS; i++) {
        g_preempt_worker_stacks[i] = 0;
        g_preempt_worker_progress[i] = 0;
    }

    uint64_t initial_preempt_count = g_sched_preempt_count;

    /* Create 3 CPU-bound worker threads */
    thread_t *w1 = thread_create("preempt_w1", preempt_worker_entry, (void *)1, 16384);
    thread_t *w2 = thread_create("preempt_w2", preempt_worker_entry, (void *)2, 16384);
    thread_t *w3 = thread_create("preempt_w3", preempt_worker_entry, (void *)3, 16384);

    if (!w1 || !w2 || !w3) {
        if (w1) thread_destroy(w1->tid);
        if (w2) thread_destroy(w2->tid);
        if (w3) thread_destroy(w3->tid);
        return THREAD_ERR_NO_MEM;
    }

    out_result->worker_tids[1] = w1->tid;
    out_result->worker_tids[2] = w2->tid;
    out_result->worker_tids[3] = w3->tid;

    /* Record cooperative switches right before worker execution begins */
    uint64_t coop_before_workers = g_sched_coop_count;

    /* Wait for all 3 workers to complete.
     * The workers NEVER yield voluntarily!
     * The scheduler transfers control purely through PIT timer interrupts. */
    uint64_t start_time = timer_get_ticks();
    while (g_preempt_workers_done < 3) {
        if (timer_get_ticks() > start_time + 600) {
            break; /* Timeout after 6 seconds */
        }
        thread_yield();
    }

    uint64_t coop_after_workers = g_sched_coop_count;
    uint64_t final_preempt_count = g_sched_preempt_count;

    out_result->total_preemptions = (int)(final_preempt_count - initial_preempt_count);
    out_result->coop_switches = (int)(coop_after_workers - coop_before_workers);
    out_result->workers_completed = g_preempt_workers_done;
    out_result->step_count = g_preempt_step_count;
    for (int i = 0; i < g_preempt_step_count && i < PREEMPT_MAX_STEPS; i++) {
        out_result->step_tids[i] = g_preempt_step_tids[i];
        out_result->step_phases[i] = g_preempt_step_phases[i];
    }
    for (int i = 1; i <= 3; i++) {
        out_result->worker_stacks[i] = g_preempt_worker_stacks[i];
        out_result->worker_progress[i] = g_preempt_worker_progress[i];
    }
    out_result->worker_preemptions[1] = w1->preempt_count;
    out_result->worker_preemptions[2] = w2->preempt_count;
    out_result->worker_preemptions[3] = w3->preempt_count;

    /* Verify distinct stacks */
    if (out_result->worker_stacks[1] != 0 &&
        out_result->worker_stacks[2] != 0 &&
        out_result->worker_stacks[3] != 0 &&
        out_result->worker_stacks[1] != out_result->worker_stacks[2] &&
        out_result->worker_stacks[2] != out_result->worker_stacks[3] &&
        out_result->worker_stacks[1] != out_result->worker_stacks[3]) {
        out_result->stacks_distinct = 1;
    }

    /* Verify canaries */
    out_result->canaries_verified = g_preempt_canaries_ok;

    /* Verify interleaving and progress */
    if (out_result->worker_progress[1] == 3 &&
        out_result->worker_progress[2] == 3 &&
        out_result->worker_progress[3] == 3 &&
        out_result->total_preemptions >= 3) {
        out_result->round_robin_interleaved = 1;
    }

    /* Verify all terminated */
    if (w1->state == THREAD_STATE_TERMINATED &&
        w2->state == THREAD_STATE_TERMINATED &&
        w3->state == THREAD_STATE_TERMINATED) {
        out_result->all_terminated = 1;
    }

    /* Reap terminated workers safely on bootstrap stack */
    out_result->reaped_count = thread_reap_terminated();

    if (out_result->workers_completed == 3 &&
        out_result->total_preemptions >= 3 &&
        out_result->canaries_verified &&
        out_result->stacks_distinct &&
        out_result->all_terminated &&
        out_result->reaped_count == 3) {
        return THREAD_OK;
    }

    return -1;
}
