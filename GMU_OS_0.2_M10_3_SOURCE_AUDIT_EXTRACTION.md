# GMU OS 0.2 — M10.3 SOURCE-LEVEL AUDIT EXTRACTION
**Ready Queue, Cooperative Scheduler, and 64-Bit Context Switch Extraction**

---

## 1. Overview & Scope

This document provides a strict, read-only source-level audit extraction and analysis of the three core scheduling and context-switching source files in GMU OS 0.2:
- [kernel/sched/thread.c](file:///C:/Users/kiran_u0n5yyh/Downloads/os_pbl/GMU_OS_0.2_64BIT/kernel/sched/thread.c)
- [kernel/sched/thread.h](file:///C:/Users/kiran_u0n5yyh/Downloads/os_pbl/GMU_OS_0.2_64BIT/kernel/sched/thread.h)
- [kernel/arch/x86_64/thread_asm.asm](file:///C:/Users/kiran_u0n5yyh/Downloads/os_pbl/GMU_OS_0.2_64BIT/kernel/arch/x86_64/thread_asm.asm)

All quoted lines, line numbers, and logic representations reflect the exact current contents of the workspace repository.

---

## Section A: Ready Queue Extraction & Analysis

### A.1 Static Ready Queue State
From `kernel/sched/thread.c`, lines 26–30:
```c
/* Ready Queue State (Milestone 10.3) */
static thread_t *g_ready_head = 0;
static thread_t *g_ready_tail = 0;
static int       g_ready_count = 0;
static uint64_t  g_sched_switch_count = 0;
```

### A.2 `sched_init()`
From `kernel/sched/thread.c`, lines 32–41:
```c
int sched_init(void)
{
    uint64_t flags = cpu_save_flags_and_cli();
    g_ready_head = 0;
    g_ready_tail = 0;
    g_ready_count = 0;
    g_sched_switch_count = 0;
    cpu_restore_flags(flags);
    return THREAD_OK;
}
```

### A.3 `sched_enqueue()`
From `kernel/sched/thread.c`, lines 81–123:
```c
int sched_enqueue(thread_t *thread)
{
    if (!thread) return THREAD_ERR_INVALID_PARAM;

    uintptr_t addr = (uintptr_t)thread;
    uintptr_t table_start = (uintptr_t)&g_thread_table[0];
    uintptr_t table_end = table_start + sizeof(g_thread_table);

    if (addr < table_start || addr >= table_end || ((addr - table_start) % sizeof(thread_t)) != 0) {
        return THREAD_ERR_INVALID_PARAM;
    }

    if (thread->state != THREAD_STATE_READY) {
        return THREAD_ERR_STATE;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    /* Duplicate entry prevention */
    thread_t *chk = g_ready_head;
    while (chk) {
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
    g_ready_count++;

    cpu_restore_flags(flags);
    return THREAD_OK;
}
```

### A.4 `sched_dequeue()`
From `kernel/sched/thread.c`, lines 125–148:
```c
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
    g_ready_count--;

    cpu_restore_flags(flags);
    return t;
}
```

### A.5 `sched_remove()`
From `kernel/sched/thread.c`, lines 150–197:
```c
int sched_remove(thread_t *thread)
{
    if (!thread) return THREAD_ERR_INVALID_PARAM;

    uintptr_t addr = (uintptr_t)thread;
    uintptr_t table_start = (uintptr_t)&g_thread_table[0];
    uintptr_t table_end = table_start + sizeof(g_thread_table);

    if (addr < table_start || addr >= table_end || ((addr - table_start) % sizeof(thread_t)) != 0) {
        return THREAD_ERR_INVALID_PARAM;
    }

    uint64_t flags = cpu_save_flags_and_cli();

    thread_t *curr = g_ready_head;
    int found = 0;
    while (curr) {
        if (curr == thread) {
            found = 1;
            break;
        }
        curr = curr->next;
    }

    if (!found) {
        cpu_restore_flags(flags);
        return THREAD_ERR_NOT_FOUND;
    }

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
    g_ready_count--;

    cpu_restore_flags(flags);
    return THREAD_OK;
}
```

### A.6 Queue Membership & Duplicate-Prevention Mechanism
- **Queue Membership Test (`sched_is_enqueued`)**: Lines 58–79 validate pointer bounds, acquire the CLI lock, and traverse `g_ready_head` to `NULL` searching for `curr == thread`. Returns 1 if present, 0 otherwise.
- **Duplicate Prevention**: In `sched_enqueue()` (lines 100–107), prior to linking a node, `g_ready_head` is traversed. If `chk == thread`, it returns `THREAD_ERR_BUSY` immediately under CLI lock without modifying queue links or count.

### A.7 Head, Tail, and Count Updates
- **On Enqueue to Empty**: `thread->next = 0; thread->prev = 0; g_ready_head = thread; g_ready_tail = thread; g_ready_count++;` (lines 110–114, 119).
- **On Enqueue to Non-Empty**: `thread->next = 0; thread->prev = g_ready_tail; g_ready_tail->next = thread; g_ready_tail = thread; g_ready_count++;` (lines 115–119).
- **On Dequeue**: `g_ready_head = t->next; if (g_ready_head) g_ready_head->prev = 0; else g_ready_tail = 0; t->next = 0; t->prev = 0; g_ready_count--;` (lines 135–144).
- **On Remove**: Updates `thread->prev->next` (or `g_ready_head`) and `thread->next->prev` (or `g_ready_tail`), clears `thread->next = 0; thread->prev = 0;`, and decrements `g_ready_count--` (lines 179–193).

### A.8 Pointer Validation Logic
Enforced consistently across `sched_enqueue()`, `sched_remove()`, `sched_is_enqueued()`, and `thread_switch_to()`:
```c
uintptr_t addr = (uintptr_t)thread;
uintptr_t table_start = (uintptr_t)&g_thread_table[0];
uintptr_t table_end = table_start + sizeof(g_thread_table);

if (addr < table_start || addr >= table_end || ((addr - table_start) % sizeof(thread_t)) != 0) {
    return THREAD_ERR_INVALID_PARAM;
}
```
This guarantees:
1. Address is non-zero (NULL pointer rejected).
2. Address falls strictly inside the allocated table boundary (`addr >= table_start` and `addr < table_end`).
3. Address aligns with exact integer multiple of `sizeof(thread_t)` stride, preventing unaligned pointers into struct interiors.

---

## Section B: Scheduler Extraction & Analysis

### B.1 Complete `thread_yield()` Implementation
From `kernel/sched/thread.c`, lines 528–586:
```c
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
            sched_enqueue(curr);
        }

        /* Transition incoming thread to RUNNING */
        next->state = THREAD_STATE_RUNNING;
        g_current_thread = next;
        g_sched_switch_count++;

        /* Architecture context switch */
        thread_switch_context(&curr->rsp, next->rsp);

        /* When execution resumes here, this thread has been switched back to */
        g_current_thread = curr;
        curr->state = THREAD_STATE_RUNNING;
    }

    cpu_restore_flags(flags);
}
```

### B.2 Complete `thread_exit()` Implementation
From `kernel/sched/thread.c`, lines 588–627:
```c
void thread_exit(int status)
{
    uint64_t flags = cpu_save_flags_and_cli();

    if (g_current_thread) {
        thread_t *terminating = g_current_thread;
        terminating->exit_status = status;
        terminating->state = THREAD_STATE_TERMINATED;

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
            g_current_thread = next;
            g_sched_switch_count++;

            /* Switch away from terminating thread's stack to next thread stack */
            thread_switch_context(&terminating->rsp, next->rsp);
            /* Unreachable */
        }
    }

    cpu_restore_flags(flags);

    /* Idle halt loop fallback */
    while (1) {
        __asm__ volatile ("cli; hlt");
    }
}
```

### B.3 Complete `thread_reap_terminated()` Implementation
From `kernel/sched/thread.c`, lines 629–666:
```c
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

            /* Unlink from ready queue if present */
            sched_remove(t);

            /* Free allocated kernel stack */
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
            t->state = THREAD_STATE_UNUSED;

            reaped++;
        }
    }

    cpu_restore_flags(flags);
    return reaped;
}
```

### B.4 `g_current_thread` Updates
1. `thread_init()` (line 243): Set to `&g_thread_table[0]` (bootstrap kernel thread).
2. `thread_switch_to()`:
   - Line 500: `g_current_thread = target;` (before context switch).
   - Line 507: `g_current_thread = prev;` (immediately upon resumption).
3. `thread_yield()`:
   - Line 574: `g_current_thread = next;` (before context switch).
   - Line 581: `g_current_thread = curr;` (immediately upon resumption).
4. `thread_exit()`:
   - Line 612: `g_current_thread = next;` (before switching away permanently).

### B.5 Thread State Transitions
- **Creation**: `THREAD_STATE_UNUSED` $\rightarrow$ `THREAD_STATE_NEW` (line 288) $\rightarrow$ `THREAD_STATE_READY` (line 351).
- **Yielding**: `THREAD_STATE_RUNNING` $\rightarrow$ `THREAD_STATE_READY` (line 568).
- **Dispatching**: `THREAD_STATE_READY` $\rightarrow$ `THREAD_STATE_RUNNING` (line 573).
- **Resumption**: Restored to `THREAD_STATE_RUNNING` upon return from context switch (line 582).
- **Exit**: `THREAD_STATE_RUNNING` $\rightarrow$ `THREAD_STATE_TERMINATED` (line 595).
- **Reaping**: `THREAD_STATE_TERMINATED` $\rightarrow$ `THREAD_STATE_UNUSED` (line 658).

### B.6 Bootstrap Fallback and Idle Behavior
- In `thread_yield()` (lines 547–562): If ready queue is empty:
  - If current thread is `THREAD_STATE_RUNNING`, it returns immediately (line 550).
  - If current thread is a worker (TID $\neq 0$) that cannot continue, fallback targets `&g_thread_table[0]` (line 555).
  - Otherwise, enters interrupt wait loop: `while (g_ready_count == 0) { __asm__ volatile ("sti; hlt; cli"); }` (lines 558–560).
- In `thread_exit()` (lines 604–608): If ready queue is empty, worker exits to `&g_thread_table[0]`. If no runnable thread exists anywhere, enters dead-end halt loop: `while (1) { __asm__ volatile ("cli; hlt"); }` (lines 624–626).

### B.7 Interrupt Disable / Restore Logic
Defined in `kernel/sched/thread.h`, lines 159–182:
```c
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
```
Every critical section in `sched_init`, `sched_enqueue`, `sched_dequeue`, `sched_remove`, `thread_switch_to`, `thread_yield`, `thread_exit`, and `thread_reap_terminated` pairs `flags = cpu_save_flags_and_cli()` with `cpu_restore_flags(flags)` across all control flow branches.

---

## Section C: Context Switching Extraction & Analysis

### C.1 Complete `thread_switch_to()` Implementation
From `kernel/sched/thread.c`, lines 442–513:
```c
int thread_switch_to(thread_t *target)
{
    if (!g_thread_subsystem_initialized) {
        return THREAD_ERR_STATE;
    }

    uintptr_t target_addr = (uintptr_t)target;

    /* 1. Target address must not be NULL */
    if (target_addr == 0) {
        return THREAD_ERR_INVALID_PARAM;
    }

    /* 2. Target address must fall strictly within the thread table bounds */
    uintptr_t table_start = (uintptr_t)&g_thread_table[0];
    uintptr_t table_end = table_start + sizeof(g_thread_table);

    if (target_addr < table_start || target_addr >= table_end) {
        return THREAD_ERR_INVALID_PARAM;
    }

    /* 3. Target address must correspond exactly to the start of a valid thread_t slot */
    uintptr_t offset = target_addr - table_start;
    if ((offset % sizeof(thread_t)) != 0) {
        return THREAD_ERR_INVALID_PARAM;
    }

    /* 4. All pointer validations succeeded; safe to dereference target */
    if (target->state == THREAD_STATE_UNUSED) {
        return THREAD_ERR_NOT_FOUND;
    }

    /* 5. Cannot switch to the currently executing thread */
    if (target == g_current_thread) {
        return THREAD_ERR_BUSY;
    }

    /* 6. Target must be in READY state */
    if (target->state != THREAD_STATE_READY) {
        return THREAD_ERR_STATE;
    }

    /* 7. Target must have a valid stack pointer */
    if (!target->rsp) {
        return THREAD_ERR_INVALID_PARAM;
    }

    /* Critical section: save interrupt flags and disable interrupts during pointer & state transition */
    uint64_t flags = cpu_save_flags_and_cli();

    /* Ensure target is unlinked from ready queue if present */
    sched_remove(target);

    thread_t *prev = g_current_thread;

    /* Update lifecycle states */
    prev->state = THREAD_STATE_READY;
    target->state = THREAD_STATE_RUNNING;
    g_current_thread = target;
    g_sched_switch_count++;

    /* Architecture context switch: saves current RSP into prev->rsp, loads target->rsp */
    thread_switch_context(&prev->rsp, target->rsp);

    /* When execution resumes here, this thread has been switched back to */
    g_current_thread = prev;
    prev->state = THREAD_STATE_RUNNING;

    cpu_restore_flags(flags);

    return THREAD_OK;
}
```

### C.2 Assembly Implementation of `thread_switch_context`
From `kernel/arch/x86_64/thread_asm.asm`, lines 20–46:
```nasm
thread_switch_context:
    ; 1. Push RFLAGS and callee-saved registers
    pushfq
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15

    ; 2. Save current RSP to *old_rsp
    mov [rdi], rsp

    ; 3. Switch stack pointer to new_rsp
    mov rsp, rsi

    ; 4. Restore callee-saved registers and RFLAGS from new stack
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    popfq

    ; 5. Return to new thread's execution point (or entry trampoline)
    ret
```

### C.3 Initial Stack-Frame Construction
From `kernel/sched/thread.c`, lines 307–329:
```c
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
```

### C.4 Register Save / Restore Order & Layout
- Structure `cpu_context_t` (`kernel/sched/thread.h`, lines 54–63):
```c
typedef struct cpu_context {
    uint64_t r15;       /* [RSP + 0]  */
    uint64_t r14;       /* [RSP + 8]  */
    uint64_t r13;       /* [RSP + 16] */
    uint64_t r12;       /* [RSP + 24] */
    uint64_t rbx;       /* [RSP + 32] */
    uint64_t rbp;       /* [RSP + 40] */
    uint64_t rflags;    /* [RSP + 48] */
    uint64_t rip;       /* [RSP + 56] */
} __attribute__((packed)) cpu_context_t;
```
- **Save sequence** (`thread_switch_context`, lines 22–28):
  `pushfq`, `push rbp`, `push rbx`, `push r12`, `push r13`, `push r14`, `push r15`.
- **Restore sequence** (`thread_switch_context`, lines 37–43):
  `pop r15`, `pop r14`, `pop r13`, `pop r12`, `pop rbx`, `pop rbp`, `popfq`.
- Validated via static assertions (`kernel/sched/thread.c`, lines 5–14):
  `sizeof(cpu_context_t) == 64` and exact offsets matching 0 through 56.

### C.5 RFLAGS Handling
- Saved to stack via `pushfq` (line 22).
- Restored from stack via `popfq` (line 43).
- Initialized in newly created contexts as `0x202` (line 327), setting Bit 9 (Interrupt Flag `IF`) and Bit 1 (Architecture reserved bit).

### C.6 Stack Alignment Calculations
- `stack_top = (uintptr_t)stack + stack_size; stack_top &= ~0xFULL;` (lines 307–308).
- `ctx = (cpu_context_t *)(stack_top - 64);` (line 311).
- `t->rsp = (void *)ctx;` (line 340).
- When restored: `mov rsp, rsi` sets `RSP = ctx`. Seven 8-byte registers and flags are popped (56 bytes), bringing `RSP` to `stack_top - 8`. `ret` pops the 8-byte `rip`, leaving CPU `RSP = stack_top` ($RSP \equiv 0 \pmod{16}$).

### C.7 Trampoline Implementation
From `kernel/arch/x86_64/thread_asm.asm`, lines 56–74:
```nasm
thread_entry_trampoline:
    ; Clear direction flag per ABI
    cld

    ; System V AMD64 ABI: Arg 1 in RDI
    mov rdi, r13

    ; Call thread entry point: entry(arg)
    call r12

    ; If entry function returns, pass return value in RAX to thread_exit
    mov rdi, rax
    call thread_exit

    ; Safety halt if thread_exit somehow returns
.halt_loop:
    cli
    hlt
    jmp .halt_loop
```

---

## Section D: Audit Findings

### 1. Whether a queued single-member thread can be distinguished from an unqueued thread
- **Status**: **CONFIRMED DEFECT / ARCHITECTURAL DISTINCTION LIMITATION (TCB-Local Scope)**.
- **Evidence**:
  - In `thread_init()` / `thread_create()` (lines 227–228, 347–348), an unqueued thread has:
    ```c
    t->next = 0;
    t->prev = 0;
    ```
  - In `sched_dequeue()` / `sched_remove()` (lines 142–143, 191–192), a dequeued thread has:
    ```c
    t->next = 0;
    t->prev = 0;
    ```
  - In `sched_enqueue()` (lines 111–114), when a thread is enqueued as the **sole member** of the ready queue:
    ```c
    thread->next = 0;
    if (!g_ready_head) {
        thread->prev = 0;
        g_ready_head = thread;
        g_ready_tail = thread;
    }
    ```
    The single enqueued member also has `thread->next == 0` and `thread->prev == 0`.
- **Finding**: Examining only the `thread_t` instance without accessing global queue state cannot distinguish whether a thread with `next == 0 && prev == 0` is unqueued or the sole occupant of the ready queue. Global queue state (`g_ready_head == thread`) must be evaluated.

### 2. Whether duplicate prevention is genuinely $O(1)$
- **Status**: **CONFIRMED NOT $O(1)$ — IMPLEMENTED AS $O(N)$ LINEAR SEARCH**.
- **Evidence**:
  `kernel/sched/thread.c`, lines 100–107:
  ```c
  /* Duplicate entry prevention */
  thread_t *chk = g_ready_head;
  while (chk) {
      if (chk == thread) {
          cpu_restore_flags(flags);
          return THREAD_ERR_BUSY; /* Already in ready queue */
      }
      chk = chk->next;
  }
  ```
- **Finding**: Duplicate prevention iterates through the ready queue from `g_ready_head` to `NULL`. While bounded by `MAX_THREADS = 64`, its time complexity is $O(N)$, not $O(1)$. A true $O(1)$ check would require an explicit status flag (such as `bool is_enqueued` or dedicated bitmask) in `thread_t`.

### 3. Whether queue operations preserve doubly-linked-list invariants
- **Status**: **CONFIRMED VERIFIED**.
- **Evidence**:
  - `sched_enqueue()`:
    - Empty queue: `thread->next = 0; thread->prev = 0; g_ready_head = thread; g_ready_tail = thread;` (lines 110–114). Both head and tail point to `thread`, `head->prev == NULL`, `tail->next == NULL`.
    - Non-empty queue: `thread->next = 0; thread->prev = g_ready_tail; g_ready_tail->next = thread; g_ready_tail = thread;` (lines 115–118). Bidirectional links are maintained symmetrically.
  - `sched_dequeue()` (lines 135–144):
    - `g_ready_head = t->next; if (g_ready_head) g_ready_head->prev = 0; else g_ready_tail = 0;`
    - Severed node links cleared: `t->next = 0; t->prev = 0;`.
  - `sched_remove()` (lines 179–193):
    - Handles head, middle, and tail correctly, clearing `thread->next = 0; thread->prev = 0;`.
- **Finding**: All operations preserve bidirectional symmetry (`node->next->prev == node`, `node->prev->next == node`) and empty state invariants (`g_ready_head == NULL` $\iff$ `g_ready_tail == NULL` $\iff$ `g_ready_count == 0`).

### 4. Whether RUNNING threads can accidentally remain in the ready queue
- **Status**: **CONFIRMED VERIFIED (CANNOT REMAIN IN QUEUE)**.
- **Evidence**:
  - In `thread_switch_to()` (lines 492–499):
    ```c
    /* Ensure target is unlinked from ready queue if present */
    sched_remove(target);
    ...
    target->state = THREAD_STATE_RUNNING;
    ```
  - In `thread_yield()` (lines 543, 573):
    ```c
    thread_t *next = sched_dequeue();
    ...
    next->state = THREAD_STATE_RUNNING;
    ```
  - In `thread_exit()` (lines 601, 611):
    ```c
    thread_t *next = sched_dequeue();
    ...
    next->state = THREAD_STATE_RUNNING;
    ```
- **Finding**: Any thread transitioned to `THREAD_STATE_RUNNING` is dequeued or unlinked prior to state mutation.

### 5. Whether TERMINATED threads can be scheduled again
- **Status**: **CONFIRMED VERIFIED (CANNOT BE SCHEDULED)**.
- **Evidence**:
  - In `thread_exit()` (line 598): `sched_remove(terminating);` unlinks the terminating thread.
  - In `sched_enqueue()` (lines 93–95):
    ```c
    if (thread->state != THREAD_STATE_READY) {
        return THREAD_ERR_STATE;
    }
    ```
  - In `thread_switch_to()` (lines 480–482):
    ```c
    if (target->state != THREAD_STATE_READY) {
        return THREAD_ERR_STATE;
    }
    ```
- **Finding**: Because a terminated thread has `state == THREAD_STATE_TERMINATED`, all enqueue and explicit switch attempts return `THREAD_ERR_STATE`.

### 6. Whether interrupt state is restored correctly
- **Status**: **CONFIRMED VERIFIED**.
- **Evidence**:
  - `cpu_save_flags_and_cli()` reads RFLAGS before `cli` (`pushfq; popq; cli`).
  - `cpu_restore_flags(flags)` executes `pushq flags; popfq`.
  - Every queue helper and scheduler function saves flags upon entry and restores them upon exit across all return paths (`thread.c`: lines 39, 72, 77, 103, 121, 130, 146, 175, 195, 510, 538, 549, 585, 621, 664).
  - During context switch (`thread_asm.asm`, lines 22, 43), `pushfq` saves current flags to the outgoing stack, and `popfq` restores them from the incoming stack.
- **Finding**: Interrupt state is preserved and restored without state leakage.

### 7. Whether a thread's stack can be freed while still active
- **Status**: **CONFIRMED VERIFIED (NO ACTIVE-STACK DEALLOCATION)**.
- **Evidence**:
  - `thread_exit()` (lines 588–627) never invokes `kfree()`; it switches CPU stack away to `next->rsp` (line 616).
  - `thread_destroy()` (lines 369–371) explicitly checks:
    ```c
    if (t == g_current_thread || t->state == THREAD_STATE_RUNNING) {
        return THREAD_ERR_BUSY;
    }
    ```
  - `thread_reap_terminated()` (lines 638–648) only frees stacks for threads where `t->state == THREAD_STATE_TERMINATED` and `t != g_current_thread`, executed on the bootstrap stack.
- **Finding**: Stacks are only deallocated when the target thread is completely terminated and execution has transitioned to another stack.

### 8. Whether context-switch return paths preserve the correct current-thread pointer and state
- **Status**: **CONFIRMED VERIFIED**.
- **Evidence**:
  - In `thread_switch_to()` (lines 495–508):
    ```c
    thread_t *prev = g_current_thread;
    ...
    g_current_thread = target;
    thread_switch_context(&prev->rsp, target->rsp);
    g_current_thread = prev;
    prev->state = THREAD_STATE_RUNNING;
    ```
  - In `thread_yield()` (lines 536, 574–582):
    ```c
    thread_t *curr = g_current_thread;
    ...
    g_current_thread = next;
    thread_switch_context(&curr->rsp, next->rsp);
    g_current_thread = curr;
    curr->state = THREAD_STATE_RUNNING;
    ```
  - In `thread_entry_trampoline` (`thread_asm.asm`), `g_current_thread` was updated by the caller before `thread_switch_context` was invoked.
- **Finding**: Every resuming thread immediately restores `g_current_thread` to its own TCB pointer and re-asserts `state = THREAD_STATE_RUNNING`.

### 9. Whether idle fallback can safely wake on interrupts without a lost-wakeup race
- **Status**: **CONFIRMED ARCHITECTURALLY SAFE, BUT PARTIALLY UNVERIFIED / REDUNDANT CODE IN M10.3**.
- **Evidence**:
  `kernel/sched/thread.c`, lines 556–561:
  ```c
  } else {
      /* Idle loop fallback: wait for interrupts with interrupts enabled, then re-check */
      while (g_ready_count == 0) {
          __asm__ volatile ("sti; hlt; cli");
      }
      next = sched_dequeue();
  }
  ```
- **Analysis**:
  - **x86 Hardware Invariant**: `STI` possesses an architectural 1-instruction interrupt shadow delay. When followed immediately by `HLT`, the CPU cannot process an interrupt between `STI` and `HLT`, preventing a lost-wakeup race before halting. Upon waking, interrupts are serviced by the IDT handler, after which execution proceeds to `CLI`.
  - **Cooperative Concurrency Invariant**: In Milestone 10.3, timer interrupts do not enqueue threads. Furthermore, if a running thread calls `thread_yield()` with an empty ready queue, lines 548–550 return immediately:
    ```c
    if (curr->state == THREAD_STATE_RUNNING) {
        cpu_restore_flags(flags);
        return;
    }
    ```
    Therefore, the `while (g_ready_count == 0)` loop in `thread_yield()` is practically unreachable during cooperative execution in M10.3. It stands as preparatory infrastructure for preemption in Milestone 10.4.

### 10. Whether the implementation preserves System V AMD64 ABI alignment
- **Status**: **CONFIRMED VERIFIED (16-BYTE ALIGNED)**.
- **Evidence**:
  - `kernel/sched/thread.c`, lines 307–311:
    ```c
    uintptr_t stack_top = (uintptr_t)stack + stack_size;
    stack_top &= ~0xFULL; /* Ensure 16-byte alignment */

    /* Reserve space for cpu_context_t (64 bytes) */
    cpu_context_t *ctx = (cpu_context_t *)(stack_top - sizeof(cpu_context_t));
    ```
  - `sizeof(cpu_context_t) == 64` (a multiple of 16).
  - In `thread_switch_context` (`thread_asm.asm`), `pushfq` + 6 register pushes = 56 bytes. Together with the 8-byte `call` return address, the frame consumes exactly 64 bytes.
  - When returning from context switch into `thread_entry_trampoline`:
    `ret` pops the 8-byte return address, leaving `RSP == stack_top` ($RSP \equiv 0 \pmod{16}$).
  - In `thread_entry_trampoline` (`thread_asm.asm`, lines 61–64):
    `mov rdi, r13; call r12;`
    At `call r12`, $RSP \equiv 0 \pmod{16}$. The `call` instruction pushes the 8-byte return address, ensuring that at the entry of the worker C function, $RSP \equiv 8 \pmod{16}$, adhering strictly to the System V AMD64 ABI standard.
- **Finding**: ABI stack alignment is maintained across all execution paths.

---

## 11. Audit Extraction Conclusion

The extraction confirms that Milestone 10.3 delivers a robust, defensive cooperative scheduler. All 10 specific audit items have been analyzed directly from the source code with zero file modifications or builds performed.
