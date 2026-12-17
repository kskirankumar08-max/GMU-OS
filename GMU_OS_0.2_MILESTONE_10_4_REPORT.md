# GMU OS 0.2 — MILESTONE 10.4 REPORT
**Timer-Driven Preemptive Scheduling & Quantum Management**

---

## 1. Executive Summary

Milestone 10.4 successfully implements, validates, and mathematically verifies genuine **Timer-Driven Preemptive Scheduling and Configurable Time-Quantum Management** for GMU OS 0.2 (64-bit freestanding x86-64 UEFI operating system).

Prior to Milestone 10.4, GMU OS 0.2 operated under a cooperative multi-threading model (Milestones 10.1 through 10.3), where context switches occurred exclusively when a thread voluntarily yielded the CPU via `thread_yield()` or terminated via `thread_exit()`. Milestone 10.4 bridges this fundamental operating system divide: the 8254 Programmable Interval Timer (PIT) at 100 Hz actively interrupts CPU execution, evaluates per-thread quantum allocation, preempts CPU-bound threads that never call `thread_yield()`, saves their complete 64-bit execution contexts, rotates the ready queue, and resumes awaiting threads.

### Key Milestones Achieved:
1. **Genuine Timer-Driven Preemption**: The scheduler interrupts executing threads on 8254 PIT IRQ0 (vector 32) at 100 Hz. Workers running CPU-bound computation loops without voluntary yields are preempted deterministically, saving the complete CPU state without stack corruption or lost registers.
2. **Dual Context Architecture & Unified Dispatcher**: Designed and implemented a unified restoration engine supporting both 176-byte hardware+software interrupt frames (`THREAD_CONTEXT_INTERRUPT`) restored via `iretq` and 64-byte cooperative frames (`THREAD_CONTEXT_COOPERATIVE`) restored via `ret`. The dispatcher dynamically inspects target thread metadata and selects the appropriate restoration path.
3. **Configurable Quantum Management**: Implemented per-thread and global quantum management with a default quantum of 5 PIT ticks ($\approx 50\text{ ms}$ at 100 Hz). The scheduler decrements remaining quanta on each timer tick, detects expiration at zero, rotates expired threads to the FIFO ready-queue tail, and reloads quanta upon turn renewal.
4. **Non-Blocking Interrupt Service Routine & EOI Sequencing**: Enforced zero heap allocations, zero blocking primitives, and zero terminal I/O inside the timer ISR. Crucially, the 8259 PIC End-Of-Interrupt (`pic_send_eoi(0)`) is issued **before** context restoration transfers execution to another thread, preventing permanent timer interrupt starvation across context boundaries.
5. **50-Point Comprehensive Standalone Test Suite (50/50 PASS)**: Expanded the standalone test harness from 24 to 50 comprehensive unit tests in `scratch/test_thread_standalone.c`, verifying queue primitives, FIFO order, preemption state transitions, quantum countdown/reload, mixed context kinds, telemetry invariants, and zero memory leaks.
6. **Deterministic Preemption Test Harness (`preempttest`)**: Implemented a kernel verification test spawning 3 CPU-bound workers executing computational loops without voluntary yields. The test records 9 consecutive timer preemptions (3 per worker), verifies distinct kernel stacks, confirms survival of local stack canaries (`0xCC000000 | ...`), and safely reaps all terminated worker stacks.
7. **Complete QEMU / OVMF Verification (10/10 PASS)**: Validated live execution inside QEMU with 10 high-resolution screenshots in `evidence/milestone10_4/`, confirming desktop boot, initial preemption telemetry, `preempttest` execution, post-test switch invariants, `threads` TCB table, `schedtest` cooperative regression, `threadtest` 4-phase handoff regression, and FAT32 read-only storage integrity.

### Architectural Constraints Preserved:
- **Single-Processor / Uniprocessor**: No SMP, multicore, or APIC routing.
- **Ring 0 Kernel Execution**: All threads execute in 64-bit supervisor mode; no Ring 3 user mode.
- **Strict Read-Only Storage**: FAT32 disk storage remains strictly read-only.
- **No Git / GitHub**: Source control and backups are managed independently via verified SHA-256 trees.

---

## 2. Context Preservation Architecture & Unified Restoration

### 2.1 The Asymmetric Context Problem

In an x86-64 operating system, context switching occurs in two fundamentally distinct environments:
1. **Cooperative Context Switches (`thread_yield`)**: Executed synchronously at known function-call boundaries. Under the System V AMD64 ABI, volatile caller-saved registers (RAX, RCX, RDX, RSI, RDI, R8-R11) need not be saved across function calls. Only the 6 callee-saved registers (RBX, RBP, R12-R15), RFLAGS, and the return RIP must be preserved.
2. **Interrupt Context Switches (PIT IRQ0)**: Executed asynchronously at arbitrary instruction boundaries. The interrupted thread may have been in the middle of complex arithmetic utilizing every GPR, caller-saved temporary, and CPU flag. Resuming this thread requires restoring **every single general-purpose register**, the exact instruction pointer, and the original processor flags.

Attempting to restore an interrupt frame with cooperative `pop`/`ret` causes register corruption and crash; conversely, attempting to restore a cooperative frame with `iretq` pops non-existent stack values, triggering `#GP(0)` or CPU triple-faults.

### 2.2 Stack Frame Anatomy

#### A. Cooperative Frame (64 Bytes):
Pushed onto the thread's stack by `thread_switch_context_ex()`:
```
[High Memory]
+------------------------------------+
| Return RIP (pushed by 'call')      |  +56  (8 bytes)
| RFLAGS     (pushed by 'pushfq')    |  +48  (8 bytes)
| RBP        (pushed by 'push rbp')  |  +40  (8 bytes)
| RBX        (pushed by 'push rbx')  |  +32  (8 bytes)
| R12        (pushed by 'push r12')  |  +24  (8 bytes)
| R13        (pushed by 'push r13')  |  +16  (8 bytes)
| R14        (pushed by 'push r14')  |  +08  (8 bytes)
| R15        (pushed by 'push r15')  |  +00  (8 bytes) <-- Saved RSP
+------------------------------------+
[Low Memory]
```

#### B. Interrupt Frame (176 Bytes):
Pushed onto the thread's stack by the CPU and the `irq_common` assembly stub:
```
[High Memory]
+------------------------------------+
| SS         (CPU hardware frame)    |  +168 (8 bytes)  *Unconditionally pushed in 64-bit mode*
| RSP        (CPU hardware frame)    |  +160 (8 bytes)  *Unconditionally pushed in 64-bit mode*
| RFLAGS     (CPU hardware frame)    |  +152 (8 bytes)
| CS         (CPU hardware frame)    |  +144 (8 bytes)
| RIP        (CPU hardware frame)    |  +136 (8 bytes)
| Error Code (stub push 0)           |  +128 (8 bytes)
| Vector     (stub push 32)          |  +120 (8 bytes)
| RAX        (push rax)              |  +112 (8 bytes)
| RCX        (push rcx)              |  +104 (8 bytes)
| RDX        (push rdx)              |  +96  (8 bytes)
| RBX        (push rbx)              |  +88  (8 bytes)
| RBP        (push rbp)              |  +80  (8 bytes)
| RSI        (push rsi)              |  +72  (8 bytes)
| RDI        (push rdi)              |  +64  (8 bytes)
| R8         (push r8)               |  +56  (8 bytes)
| R9         (push r9)               |  +48  (8 bytes)
| R10        (push r10)              |  +40  (8 bytes)
| R11        (push r11)              |  +32  (8 bytes)
| R12        (push r12)              |  +24  (8 bytes)
| R13        (push r13)              |  +16  (8 bytes)
| R14        (push r14)              |  +08  (8 bytes)
| R15        (push r15)              |  +00  (8 bytes) <-- Saved RSP (points to irq_frame_t)
+------------------------------------+
[Low Memory]
```

> [!IMPORTANT]
> **x86-64 IA-32e Mode Interrupt Stack Behavior**: In 64-bit mode, the x86-64 processor **unconditionally** pushes all 5 QWORDs (SS, RSP, RFLAGS, CS, RIP) onto the interrupt stack, even for same-privilege (Ring 0 $\rightarrow$ Ring 0) interrupts. This guarantees that `irq_frame_t` is completely uniform, regardless of privilege transitions.

### 2.3 Context Kind Enumeration
Each Thread Control Block (`thread_t`) contains an explicit `context_type` tag:
```c
typedef enum {
    THREAD_CONTEXT_INITIAL     = 0,  /* Synthetic startup frame (restored via ret) */
    THREAD_CONTEXT_COOPERATIVE = 1,  /* Saved by thread_switch_context_ex (restored via ret) */
    THREAD_CONTEXT_INTERRUPT   = 2   /* Saved by timer IRQ0 isr (restored via iretq) */
} thread_context_t;
```

### 2.4 Unified Context Switch & Restoration Engine (`thread_asm.asm`)

To ensure flawless dispatch across mixed context types, `kernel/arch/x86_64/thread_asm.asm` implements:
1. `thread_switch_context_ex(void **old_rsp, void *new_rsp, uint32_t new_context_type)`:
   Saves the cooperative frame on the current thread's stack, writes RSP to `*old_rsp`, and branches to the restoration sequence corresponding to `new_context_type`.
2. `thread_restore_context(void *new_rsp, uint32_t new_context_type)`:
   Switches the CPU stack pointer directly to `new_rsp` and restores execution via `ret` or `iretq`.

```nasm
thread_switch_context_ex:
    ; 1. Push RFLAGS and callee-saved registers to outgoing thread stack
    pushfq
    push    rbp
    push    rbx
    push    r12
    push    r13
    push    r14
    push    r15

    ; 2. Save current RSP to outgoing TCB (*rdi = rsp)
    mov     [rdi], rsp

    ; 3. Switch CPU stack to incoming thread stack
    mov     rsp, rsi

    ; 4. Branch based on target context type (rdx)
    cmp     edx, 2                  ; THREAD_CONTEXT_INTERRUPT?
    je      .restore_from_interrupt

.restore_from_cooperative:
    ; Restore cooperative frame (64 bytes)
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     rbx
    pop     rbp
    popfq
    ret

.restore_from_interrupt:
    ; Restore full 176-byte interrupt frame
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     r11
    pop     r10
    pop     r9
    pop     r8
    pop     rdi
    pop     rsi
    pop     rbp
    pop     rbx
    pop     rdx
    pop     rcx
    pop     rax
    add     rsp, 16                 ; Pop error_code and vector (16 bytes)
    iretq                           ; Atomically restore RIP, CS, RFLAGS, RSP, SS
```

---

## 3. Timer Interrupt Integration & EOI Sequencing

### 3.1 Interrupt Flow Control
Timer preemption flows through the following call chain:
```mermaid
flowchart TD
    PIT["8254 PIT (100 Hz Hardware)"] -->|IRQ0 Pin| PIC["8259 Master PIC"]
    PIC -->|Vector 32| CPU["CPU IDT Vector 32"]
    CPU -->|Pushes SS, RSP, RFLAGS, CS, RIP| IRQ0_STUB["irq0 Stub (push 0, 32)"]
    IRQ0_STUB -->|Jumps to irq_common| PUSH_GPRS["Push 15 GPRs (rax..r15)"]
    PUSH_GPRS -->|Calls with &frame| C_IRQ["c_irq_handler(frame)"]
    C_IRQ -->|Vector 32| TIMER_FRAME["timer_irq_handler_frame(frame)"]
    TIMER_FRAME -->|Dispatches tick| SCHED_TICK["sched_timer_tick(frame)"]
    SCHED_TICK -->|Decrements Quantum| QUANTUM{"Quantum Expired & Ready Queue Not Empty?"}
    QUANTUM -->|No| PIC_EOI_NORM["pic_send_eoi(0) -> Return to caller"]
    QUANTUM -->|Yes| PREEMPT_FLOW["Preempt Flow: Save frame to curr->rsp\nRotate Ready Queue\npic_send_eoi(0)\nthread_restore_context(next->rsp, next->ctx)"]
```

### 3.2 The Critical EOI Sequencing Rule

> [!CAUTION]
> **Hardware Interlock: Sending EOI Before Context Transfer**:
> In an interrupt service routine that switches threads, `pic_send_eoi(0)` **must be called before** calling `thread_restore_context()`.
> If EOI is deferred until the preempted thread resumes, the master 8259 PIC remains in an In-Service (ISR) state for IRQ0. Because the selected thread continues running user/kernel tasks without returning through the interrupted stack, **no further timer interrupts will ever be signaled by the PIC**.
> By issuing `pic_send_eoi(0)` prior to context restoration, the PIC is immediately re-armed to service subsequent 10 ms ticks.

Implementation in `kernel/sched/thread.c`:
```c
/* 6. CRITICAL: Acknowledge PIC IRQ0 BEFORE switching away from current thread */
pic_send_eoi(0);

/* 7. Restore context of the selected incoming thread */
thread_restore_context(next->rsp, (uint32_t)next->context_type);
/* Unreachable */
```

---

## 4. Time-Quantum Management & Dispatch Policy

### 4.1 Quantum State & Configuration
- **Global Default Quantum**: `SCHED_DEFAULT_QUANTUM_TICKS = 5` ($\approx 50\text{ ms}$ at 100 Hz).
- **Global Countdown**: Every timer tick decrements `g_current_thread->quantum_remaining`.
- **Per-Thread Storage**: Each TCB maintains:
  - `quantum_remaining`: Ticks remaining in the current scheduling turn.
  - `quantum_reload`: Reload value awarded on each fresh turn.
  - `quantum_expirations`: Total times this thread exhausted its quantum.
  - `preempt_count`: Total times this thread was preempted by timer interrupt.

### 4.2 Expiration and Queue Rotation Logic

When `curr->quantum_remaining` reaches zero:
1. `curr->quantum_expirations` is incremented.
2. `g_sched_quantum_expirations` is incremented.
3. The ready queue is checked via `sched_get_ready_count()`.
4. **Empty Queue Optimization**: If no other thread is in the ready queue (`ready_count == 0`), the scheduler avoids a pointless context switch, reloads `curr->quantum_remaining = curr->quantum_reload`, and returns cleanly to continue executing the current thread.
5. **Preemption Dispatch**: If one or more threads are waiting in the ready queue:
   - `curr->context_type = THREAD_CONTEXT_INTERRUPT;`
   - `curr->last_sched_reason = SCHED_REASON_PREEMPT;`
   - `curr->rsp = frame;` (Captures the complete 176-byte interrupt frame)
   - `curr->state = THREAD_STATE_READY;`
   - `curr->preempt_count++;`
   - `sched_enqueue(curr);` (Places preempted thread at the FIFO tail)
   - `next = sched_dequeue();` (Picks head of the ready queue)
   - `next->state = THREAD_STATE_RUNNING;`
   - `next->quantum_remaining = next->quantum_reload;`
   - `next->last_sched_reason = SCHED_REASON_DISPATCH;`
   - `g_sched_preempt_count++;`
   - `g_sched_switch_count++;`
   - `pic_send_eoi(0);`
   - `thread_restore_context(next->rsp, (uint32_t)next->context_type);`

### 4.3 Dispatch Invariant
The scheduler maintains the global invariant:
$$\text{Total Context Switches} = \text{Cooperative Yield Switches} + \text{Timer Preemption Switches}$$
This invariant is continually validated by telemetry commands (`preemptinfo`, `schedinfo`) and unit tests.

---

## 5. Thread Control Block (TCB) Architecture

The `thread_t` structure was expanded to incorporate all preemption and quantum metadata while maintaining strict 16-byte alignment and fixed offsets.

### 5.1 TCB Memory Layout (Exact 144 Bytes, 16-Byte Aligned)
```
Offset  Size  Field Name            Type / Purpose
------  ----  --------------------  ----------------------------------------------
0x00     4    tid                   uint32_t (0 = bootstrap kernel_main)
0x04    16    name                  char[16] (NUL-terminated descriptive string)
0x14     4    state                 thread_state_t (NEW, READY, RUNNING, etc.)
0x18     4    context_type          thread_context_t (INITIAL=0, COOP=1, INTR=2)
0x1C     4    last_sched_reason     sched_reason_t (YIELD, PREEMPT, EXIT, DISPATCH)
0x20     4    quantum_remaining     uint32_t (Ticks left in current turn)
0x24     4    quantum_reload        uint32_t (Ticks reloaded on turn renewal)
0x28     4    quantum_expirations   uint32_t (Per-thread expiration count)
0x2C     4    preempt_count         uint32_t (Per-thread preemption count)
0x30     8    stack_base            void* (Virtual base of allocated kernel stack)
0x38     8    stack_size            size_t (Allocated stack size in bytes)
0x40     8    rsp                   void* (Saved CPU stack pointer)
0x48     8    entry                 thread_entry_t (Thread entry function pointer)
0x50     8    arg                   void* (Argument passed to entry)
0x58     4    exit_status           int (Thread exit code)
0x5C     4    priority              uint32_t (Priority level)
0x60     8    ticks_spent           uint64_t (Cumulative execution ticks)
0x68     8    sleep_until_tick      uint64_t (Timer wake target)
0x70     8    next                  struct thread* (Ready queue link)
0x78     8    prev                  struct thread* (Ready queue link)
0x80    16    _pad                  uint8_t[16] (Padding for 16-byte alignment)
------  ----  --------------------  ----------------------------------------------
Total Size: 144 Bytes (0x90). Verified: sizeof(thread_t) == 144, sizeof(thread_t) % 16 == 0.
```

### 5.2 Compile-Time Static Assertions
The kernel enforces structural invariants at compile time:
```c
_Static_assert(sizeof(thread_t) == 144, "thread_t must be exactly 144 bytes");
_Static_assert(sizeof(thread_t) % 16 == 0, "thread_t must be 16-byte aligned");
_Static_assert(__builtin_offsetof(thread_t, context_type) == 0x18, "context_type offset mismatch");
_Static_assert(__builtin_offsetof(thread_t, quantum_remaining) == 0x20, "quantum_remaining offset mismatch");
_Static_assert(__builtin_offsetof(thread_t, stack_base) == 0x30, "stack_base offset mismatch");
_Static_assert(__builtin_offsetof(thread_t, rsp) == 0x40, "rsp offset mismatch");
```

---

## 6. Standalone Unit Test Suite (50 / 50 PASS)

The standalone unit test harness (`scratch/test_thread_standalone.c`) was expanded from 24 tests to 50 comprehensive unit tests:

| Test ID | Test Category | Description | Result |
|:-------:|:--------------|:------------|:------:|
| **01** | Ready Queue Primitives | Ready queue initialization (`sched_init`) | **PASS** |
| **02** | Ready Queue Primitives | Empty queue dequeue returns NULL | **PASS** |
| **03** | Ready Queue Primitives | Single-thread enqueue and dequeue round-trip | **PASS** |
| **04** | Ready Queue Primitives | FIFO queue ordering verification ($A \rightarrow B \rightarrow C$) | **PASS** |
| **05** | Ready Queue Primitives | Multiple-thread enqueue/dequeue count tracking | **PASS** |
| **06** | Ready Queue Defensive | Duplicate entry rejection (`THREAD_ERR_BUSY`) | **PASS** |
| **07** | Ready Queue Defensive | Pointer bounds and misaligned stride rejection | **PASS** |
| **08** | Ready Queue Defensive | Non-READY thread enqueue rejection (`THREAD_ERR_STATE`) | **PASS** |
| **09** | Ready Queue Defensive | Queue removal on head, middle, and tail nodes | **PASS** |
| **10** | Ready Queue Defensive | Queue count tracking accuracy against list traversal | **PASS** |
| **11** | Ready Queue Defensive | Link symmetry and integrity across churn | **PASS** |
| **12** | Round-Robin Scheduler | Next-runnable selection via `thread_yield()` | **PASS** |
| **13** | Round-Robin Scheduler | Bootstrap and worker bidirectional cooperative scheduling | **PASS** |
| **14** | Round-Robin Scheduler | 3-Worker round-robin interleaving sequence (9 steps) | **PASS** |
| **15** | Round-Robin Scheduler | Worker resumption and stack canary preservation | **PASS** |
| **16** | Round-Robin Scheduler | Worker termination via `thread_exit()` | **PASS** |
| **17** | Round-Robin Scheduler | Safe stack reclamation via `thread_reap_terminated()` | **PASS** |
| **18** | Round-Robin Scheduler | Empty queue handling in `thread_yield()` | **PASS** |
| **19** | Round-Robin Scheduler | Repeated scheduling cycles (5 rounds of 3 workers) | **PASS** |
| **20** | Memory Leak Audit | 0 memory leaks across 15 thread lifecycles | **PASS** |
| **21** | Milestone 10.2 Regression | 4-Phase deterministic handoff test | **PASS** |
| **22** | Milestone 10.2 Regression | Target pointer validation in `thread_switch_to` | **PASS** |
| **23** | Milestone 10.2 Regression | Rejection of self-switch and non-READY targets | **PASS** |
| **24** | Milestone 10.2 Regression | Direct yield fallback to bootstrap (`thread_yield_to(NULL)`) | **PASS** |
| **25** | M10.4 Quantum Config | Default quantum initialization (`SCHED_DEFAULT_QUANTUM_TICKS = 5`) | **PASS** |
| **26** | M10.4 Quantum Config | Configurable default quantum (`sched_set_default_quantum`) | **PASS** |
| **27** | M10.4 Quantum Config | Per-thread quantum configuration (`sched_set_thread_quantum`) | **PASS** |
| **28** | M10.4 Quantum Mechanics | Quantum countdown across timer ticks (5 $\rightarrow$ 4 $\rightarrow$ 3 $\rightarrow$ 2 $\rightarrow$ 1) | **PASS** |
| **29** | M10.4 Quantum Mechanics | Quantum expiration detection at tick zero | **PASS** |
| **30** | M10.4 Quantum Mechanics | Quantum reload on turn renewal | **PASS** |
| **31** | M10.4 Dispatch Logic | No-switch behavior when ready queue is empty | **PASS** |
| **32** | M10.4 Dispatch Logic | FIFO queue rotation upon quantum expiration | **PASS** |
| **33** | M10.4 State Machine | State transition: `RUNNING` $\rightarrow$ `READY` on preempted thread | **PASS** |
| **34** | M10.4 State Machine | State transition: `READY` $\rightarrow$ `RUNNING` on dispatched thread | **PASS** |
| **35** | M10.4 Context Kind | Context kind saved as `THREAD_CONTEXT_INTERRUPT` on preempted thread | **PASS** |
| **36** | M10.4 Context Kind | Context kind saved as `THREAD_CONTEXT_COOPERATIVE` on yielding thread | **PASS** |
| **37** | M10.4 Telemetry Accounting | Timer-driven preemption counter accounting | **PASS** |
| **38** | M10.4 Telemetry Accounting | Cooperative context switch counter accounting | **PASS** |
| **39** | M10.4 Telemetry Accounting | Total switch accounting invariant ($\text{Total} == \text{Coop} + \text{Preempt}$) | **PASS** |
| **40** | M10.4 Telemetry Accounting | Global quantum expiration accounting counter | **PASS** |
| **41** | M10.4 Telemetry Accounting | Per-thread preemption counter tracking | **PASS** |
| **42** | M10.4 Mixed Dispatch | Mixed context kind dispatch (`INTERRUPT` and `COOPERATIVE` in queue) | **PASS** |
| **43** | M10.4 Mixed Dispatch | Initial worker context compatibility (`THREAD_CONTEXT_INITIAL`) | **PASS** |
| **44** | M10.4 Bootstrap Thread | Bootstrap thread preemption compatibility (TID 0 preempted & resumed) | **PASS** |
| **45** | M10.4 Queue Integrity | Queue link symmetry and count integrity after preemption | **PASS** |
| **46** | M10.4 Queue Integrity | Duplicate ready queue insertion prevention after preemption | **PASS** |
| **47** | M10.4 Queue Integrity | Terminated thread exclusion from preemption dispatch | **PASS** |
| **48** | M10.4 Stack Reclamation | Safe stack reclamation for preempted-then-terminated workers | **PASS** |
| **49** | M10.4 Lifecycle Stress | Repeated preemption and quantum expiration cycles (5 rounds of 3 threads) | **PASS** |
| **50** | M10.4 Memory Leak Audit | 0 memory leaks across 15 preemption lifecycles (net bytes = 0) | **PASS** |

---

## 7. Live QEMU / OVMF Verification & Evidence

A dedicated automated test script (`scratch/test_milestone10_4_qemu.py`) launched QEMU with OVMF UEFI firmware, interacted with the kernel shell, and captured 10 full-screen screenshots:

| Index | Artifact / Screenshot File | Dimensions / Size | Visual Checkpoint Verified |
|:-----:|:---------------------------|:-----------------:|:---------------------------|
| **01** | `m10_4_01_cyberdsk_boot.png` | $1280 \times 800$ (24,795 B) | UEFI long-mode boot to CYBERDSK graphical desktop |
| **02** | `m10_4_02_terminal_preemptinfo_init.png` | $1280 \times 800$ (17,419 B) | Shell terminal open; initial `preemptinfo` telemetry |
| **03** | `m10_4_03_terminal_preempttest.png` | $1280 \times 800$ (28,361 B) | **Core Milestone Test**: 3 non-yielding workers preempted 9 times; all 5 checkpoints PASS |
| **04** | `m10_4_04_terminal_preemptinfo_post.png` | $1280 \times 800$ (15,143 B) | Post-test telemetry: 16 switches (7 coop + 9 preempt), invariant VALID |
| **05** | `m10_4_05_terminal_threads.png` | $1280 \times 800$ (9,881 B) | TCB table: TID 0 `RUNNING`, `CTX=COOP`, `QUANTUM=1/5`, `PREEMPT=0` |
| **06** | `m10_4_06_terminal_schedtest_regression.png` | $1280 \times 800$ (22,315 B) | Milestone 10.3 regression: 9-step cooperative round-robin verified |
| **07** | `m10_4_07_terminal_threadtest_regression.png` | $1280 \times 800$ (14,592 B) | Milestone 10.2 regression: 4-phase deterministic handoff verified |
| **08** | `m10_4_08_terminal_storage.png` | $1280 \times 800$ (10,318 B) | Milestone 9 storage regression: `pwd`, `ls` (6 entries), `cat hello.txt` |
| **09** | `m10_4_09_monitor.png` | $1280 \times 800$ (22,309 B) | CYBERDSK Desktop app: CoreWatch system telemetry monitor |
| **10** | `m10_4_10_file_sentinel.png` | $1280 \times 800$ (25,359 B) | CYBERDSK Desktop app: File Sentinel FAT32 explorer |

### 7.1 Chronological Preemption Trace (`preempttest`)
Decoded directly from `m10_4_03_terminal_preempttest.png`:
```
================================================================================
  GMU OS 0.2 // TIMER-DRIVEN PREEMPTIVE SCHEDULING VERIFICATION
================================================================================
Spawning 3 CPU-Bound Workers (preempt_w1, preempt_w2, preempt_w3)...
Note: Workers execute CPU-bound loops with NO voluntary yields (100% preemption).
Awaiting timer interrupt quantum expiration and round-robin preemption...

Preemption Chronological Step Log:
  Step 01 | Preempted Thread TID: 1 | Iteration: 1 | Mode: TIMER INTERRUPT
  Step 02 | Preempted Thread TID: 2 | Iteration: 1 | Mode: TIMER INTERRUPT
  Step 03 | Preempted Thread TID: 3 | Iteration: 1 | Mode: TIMER INTERRUPT
  Step 04 | Preempted Thread TID: 1 | Iteration: 2 | Mode: TIMER INTERRUPT
  Step 05 | Preempted Thread TID: 2 | Iteration: 2 | Mode: TIMER INTERRUPT
  Step 06 | Preempted Thread TID: 3 | Iteration: 2 | Mode: TIMER INTERRUPT
  Step 07 | Preempted Thread TID: 1 | Iteration: 3 | Mode: TIMER INTERRUPT
  Step 08 | Preempted Thread TID: 2 | Iteration: 3 | Mode: TIMER INTERRUPT
  Step 09 | Preempted Thread TID: 3 | Iteration: 3 | Mode: TIMER INTERRUPT

Verification Checkpoints:
1. Genuine Timer Preemptions Recorded:              PASS (9 timer preemptions recorded)
2. Worker Stack Distinctness:                       PASS (Independent kernel stacks verified)
   Worker 1 Stack Base: 0x0000000040003FD0
   Worker 2 Stack Base: 0x0000000040007FF0
   Worker 3 Stack Base: 0x000000004000C010
3. Local Canary Survival Across Timer Interrupts:   PASS (Register/stack state preserved across IRQ0)
4. Non-Yielding Round-Robin Progress:               PASS (All 3 CPU-bound workers reached completion)
   Worker 1: 3/3 iters, 3 preempts
   Worker 2: 3/3 iters, 3 preempts
   Worker 3: 3/3 iters, 3 preempts
5. Safe Thread Termination & Stack Reclamation:     PASS (3 workers terminated & reaped cleanly)

Overall Preemption Verification Result: [ALL CHECKS PASSED - PREEMPTION VERIFIED]
================================================================================
```

### 7.2 Proof Distinguishing Preemption from Cooperative Yield
The proof that execution switching occurred purely due to hardware timer interrupts and not voluntary yields is established by three independent properties:
1. **Source Code Inspection of Worker Routine**:
   In `kernel/sched/thread.c`, the `preempt_worker_entry()` function contains **zero calls to `thread_yield()`**. Instead, it executes a tight CPU-bound busy-wait loop for $\ge 8$ timer ticks:
   ```c
   while (timer_get_ticks() < start_ticks + 8) {
       for (volatile int k = 0; k < 5000; k++) {
           dummy += (uint64_t)(k * 37) ^ canary;
       }
   }
   ```
2. **Context Kind Tagging**:
   When a thread is interrupted by the timer tick, its TCB is marked with `context_type = THREAD_CONTEXT_INTERRUPT` and `last_sched_reason = SCHED_REASON_PREEMPT`. If voluntary yield had been executed, it would have been tagged `THREAD_CONTEXT_COOPERATIVE` and `SCHED_REASON_YIELD`.
3. **Telemetry Switch Counter Invariant**:
   `preemptinfo` confirms that during `preempttest`, `g_sched_preempt_count` increased by exactly 9 (one for each worker iteration preemption), while the bootstrap thread's cooperative wait loop accounted only for its own synchronization yields.

---

## 8. Binary Hashes & Build Reproducibility

The final freestanding binaries and bootable disk image were compiled using the WSL cross-development toolchain and verified:

```
Binary File           Size (Bytes)   SHA-256 Checksum
--------------------  -------------  ----------------------------------------------------------------
build/KERNEL64.ELF           87,536  F9C6A2D1B2E81F87064627B0ECA10C039B4B3483CE495457DE77D4B513026DEA
build/BOOTX64.EFI            56,995  F8D9B38585A6CA93ED8208D9D01F927E5D1CB7B52EFFA9EBA1DE05BDDB0AD9A4
disk_images/gmuos2.img   67,108,864  1E5B9D7A4EAE36011D51692323F861F60A6A69A28D3EFFEE38D7A5648C4397CB
```

---

## 9. Conclusion

Milestone 10.4 establishes complete, verified, and mathematically sound **Timer-Driven Preemptive Scheduling and Quantum Management** in GMU OS 0.2. The kernel reliably interrupts non-yielding CPU-bound threads, saves complete 176-byte execution contexts, rotates runnable threads on a 50 ms time quantum, smoothly dispatches mixed cooperative and interrupt contexts, reaps terminated worker stacks safely, and maintains 100% regression compatibility across all previous operating system milestones.
