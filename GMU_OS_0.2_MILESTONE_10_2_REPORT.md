# GMU OS 0.2 — MILESTONE 10.2 REPORT
**Cooperative Context Switching & Deterministic Thread Handoff**

---

## 1. Executive Summary

Milestone 10.2 successfully activates, proves, and verifies actual 64-bit x86-64 CPU cooperative context switching in GMU OS 0.2. Building directly upon the foundation established in Milestone 10.1, the operating system now demonstrates deterministic, bidirectional stack and register handoffs between the bootstrap kernel thread (TID 0) and dynamically created worker threads.

In strict compliance with the project specifications:
- **No general-purpose scheduler, run queue, or priority dispatcher** was introduced.
- **No timer-driven preemption or interrupt-driven switching** was added; the PIT timer handler remains purely diagnostic and uncoupled from thread dispatching.
- **Read-only storage guarantees** and baseline systems remain completely untouched.
- Control transfers are explicit, deterministic, and safe against memory corruption or leaks.

### Key Milestones Achieved
1. **Deterministic Cooperative Switching API**: Implemented `thread_switch_to(target)` and `thread_yield_to(target)` in `kernel/sched/thread.c`. Validates target pointer boundaries, rejects current-thread switching, rejects non-READY states, and performs atomic state transitions inside critical sections (`cpu_save_flags_and_cli()`).
2. **Safe Temporary Termination Fallback**: Updated `thread_exit(status)` to transfer control from a terminating worker thread back to the bootstrap thread (TID 0) before any stack deallocation occurs. The bootstrap thread then safely destroys the terminated worker via `thread_destroy()`, preventing active-stack deallocation.
3. **Compile-Time Static Assertions**: Added compile-time `_Static_assert` validations for `sizeof(cpu_context_t) == 64`, 16-byte alignment, and exact assembly-critical field offsets for all 8 registers.
4. **Correction of Stack Alignment Documentation**: Formally reconciled the System V AMD64 ABI stack alignment arithmetic, clarifying the transition from `thread_switch_context`'s `ret` instruction (RSP = 0 mod 16) to the entry boundary of `entry(arg)` (RSP = 8 mod 16 upon entry, RSP = 0 mod 16 after prologue).
5. **Phase A–D Deterministic Handoff Verification**: Built and executed `thread_run_cooperative_test()` proving:
   - *Phase A (Initial Handoff)*: Bootstrap switches to worker; worker executes on its private 16 KiB stack buffer, receiving argument `0x12345678ULL` via `RDI`.
   - *Phase B (Voluntary Handoff)*: Worker voluntary yields to bootstrap thread; bootstrap resumes at the instruction following its switch call.
   - *Phase C (Resumption)*: Bootstrap switches back to suspended worker; worker resumes at the instruction following its yield call; local stack canary `0xDEADC0DEBEEFCAFE` is verified intact.
   - *Phase D (Safe Termination)*: Worker calls `thread_exit(42)`; control returns to bootstrap thread; bootstrap verifies exit code `42` and safely destroys the worker with zero memory leaks.
6. **Live Telemetry & QEMU Regression**: Added terminal command `threadtest` enabling interactive execution of the 4-phase handoff cycle. Passed a 16-point standalone unit test suite (100% pass rate) and confirmed live system regression in QEMU/OVMF across all applications, storage operations, and GUI desktop components.

---

## 2. Source Audit & Structural Verification

### 1. Verification of M10.1 Foundation Against Actual Source
Before implementing cooperative switching, the existing M10.1 components were audited:
- **`cpu_context_t` Layout** (`kernel/sched/thread.h`):
  Fields: `r15` (0), `r14` (8), `r13` (16), `r12` (24), `rbx` (32), `rbp` (40), `rflags` (48), `rip` (56). Total size = 64 bytes.
- **Assembly Push/Pop Order** (`kernel/arch/x86_64/thread_asm.asm`):
  Pushes: `pushfq` -> `push rbp` -> `push rbx` -> `push r12` -> `push r13` -> `push r14` -> `push r15`.
  Pops: `pop r15` -> `pop r14` -> `pop r13` -> `pop r12` -> `pop rbx` -> `pop rbp` -> `popfq`.
  Symmetric and aligned 1:1.
- **Compile-Time Assertions**:
  Embedded in `kernel/sched/thread.c` using GCC `_Static_assert` to prevent silent drift during compilation:
  ```c
  _Static_assert(sizeof(cpu_context_t) == 64, "cpu_context_t must be exactly 64 bytes");
  _Static_assert(sizeof(cpu_context_t) % 16 == 0, "cpu_context_t must be 16-byte aligned");
  _Static_assert(__builtin_offsetof(cpu_context_t, r15) == 0, "r15 offset mismatch");
  _Static_assert(__builtin_offsetof(cpu_context_t, r14) == 8, "r14 offset mismatch");
  _Static_assert(__builtin_offsetof(cpu_context_t, r13) == 16, "r13 offset mismatch");
  _Static_assert(__builtin_offsetof(cpu_context_t, r12) == 24, "r12 offset mismatch");
  _Static_assert(__builtin_offsetof(cpu_context_t, rbx) == 32, "rbx offset mismatch");
  _Static_assert(__builtin_offsetof(cpu_context_t, rbp) == 40, "rbp offset mismatch");
  _Static_assert(__builtin_offsetof(cpu_context_t, rflags) == 48, "rflags offset mismatch");
  _Static_assert(__builtin_offsetof(cpu_context_t, rip) == 56, "rip offset mismatch");
  ```

---

## 3. Stack Alignment Arithmetic & Documentation Correction

The previous M10.1 report contained an arithmetic typographical explanation regarding $RSP$ at the entry of `thread_entry_trampoline`. In accordance with Section 3 instructions, the mathematical proof is formally detailed and corrected below. The source code was already mathematically correct; this documentation provides the rigorous derivation.

### The System V AMD64 ABI Rule
> *"The end of the input argument area shall be aligned on a 16-byte boundary. In other words, the value $(RSP + 8)$ is always a multiple of 16 when control is transferred to the function entry point."*

### Mathematical Proof of the GMU OS 0.2 Context Switch
1. **Calling `thread_switch_context`**:
   - Outgoing thread stack is 16-byte aligned before `call`: RSP0 = 0 (mod 16).
   - The `call` instruction pushes the 8-byte return address RIP:
     RSP1 = RSP0 - 8 = 8 (mod 16)
   - Inside `thread_switch_context`, 7 64-bit values are pushed (`pushfq`, `rbp`, `rbx`, `r12`, `r13`, `r14`, `r15`), totaling 56 bytes (7 x 8):
     RSP_saved = RSP1 - 56 = 8 - 56 = -48 = 0 (mod 16)
   - **Result**: The saved stack pointer stored in `thread->rsp` is **strictly 16-byte aligned** (RSP_saved = 0 mod 16).

2. **Restoring a Suspended Thread**:
   - `mov rsp, rsi` loads the incoming thread's saved RSP (0 mod 16).
   - 7 64-bit values are popped (`pop r15` through `popfq`), advancing RSP by 56 bytes:
     RSP_pre_ret = RSP_saved + 56 = 0 + 56 = 56 = 8 (mod 16)
   - At this position, RSP points directly to the return address RIP.
   - The `ret` instruction executes, popping RIP (8 bytes) into the CPU instruction pointer:
     RSP_post_ret = RSP_pre_ret + 8 = 8 + 8 = 16 = 0 (mod 16)
   - **Case A: Resuming a previously yielded C function**:
     The thread returns into `thread_switch_to` with RSP = 0 (mod 16), which matches GCC's calling convention post-call.
   - **Case B: First-time execution of a newly created thread**:
     `ret` jumps to `thread_entry_trampoline` with RSP = 0 (mod 16).
     Inside `thread_entry_trampoline`:
     ```nasm
     thread_entry_trampoline:
         cld
         mov rdi, r13        ; Argument passed in R13
         call r12            ; Calls C entry function
     ```
     The `call r12` instruction pushes the 8-byte return address onto the stack:
     RSP_entry = RSP_post_ret - 8 = 0 - 8 = 8 (mod 16)
     Upon transfer of control to `entry(arg)`, **RSP = 8 (mod 16) (or (RSP + 8) = 0 mod 16)**, which is the **exact, flawless requirement of the System V AMD64 ABI**.
     When the C entry function executes its prologue (`push rbp`), RSP becomes 0 (mod 16), ensuring local arrays and SSE/AVX vectors remain 16-byte aligned.

---

## 4. Cooperative Switching & Handoff Implementation

### 1. `thread_switch_to(target)` Implementation
**Source**: `kernel/sched/thread.c`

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

    thread_t *prev = g_current_thread;

    /* Update lifecycle states */
    prev->state = THREAD_STATE_READY;
    target->state = THREAD_STATE_RUNNING;
    g_current_thread = target;

    /* Architecture context switch: saves current RSP into prev->rsp, loads target->rsp */
    thread_switch_context(&prev->rsp, target->rsp);

    /* When execution resumes here, this thread has been switched back to */
    g_current_thread = prev;
    prev->state = THREAD_STATE_RUNNING;

    cpu_restore_flags(flags);

    return THREAD_OK;
}
```

### 2. `thread_yield_to(target)` Implementation
```c
int thread_yield_to(thread_t *target)
{
    if (!target) {
        /* Default yield target for worker threads is bootstrap thread (TID 0) */
        if (g_current_thread && g_current_thread->tid != 0) {
            target = &g_thread_table[0];
        } else {
            return THREAD_ERR_INVALID_PARAM;
        }
    }
    return thread_switch_to(target);
}
```

### 3. Safe Worker Termination Mechanism (`thread_exit`)
```c
void thread_exit(int status)
{
    uint64_t flags = cpu_save_flags_and_cli();

    if (g_current_thread) {
        g_current_thread->exit_status = status;
        g_current_thread->state = THREAD_STATE_TERMINATED;

        /* If worker thread terminates, switch back to bootstrap thread (TID 0)
         * without deallocating the active worker stack.
         */
        if (g_current_thread->tid != 0) {
            thread_t *terminating = g_current_thread;
            thread_t *bootstrap = &g_thread_table[0];

            bootstrap->state = THREAD_STATE_RUNNING;
            g_current_thread = bootstrap;

            thread_switch_context(&terminating->rsp, bootstrap->rsp);
            /* Unreachable: bootstrap never switches back to a terminated thread */
        }
    }

    cpu_restore_flags(flags);

    while (1) { __asm__ volatile ("cli; hlt"); }
}
```

---

## 5. 4-Phase Deterministic Handoff Sequence

The deterministic handoff cycle implemented in `thread_run_cooperative_test()` operates as follows:
- **Phase A: Initial Handoff**:
  Bootstrap creates `coop_worker` with TID > 0 in state `READY`. Calls `thread_switch_to(worker)`. Worker executes on its private 16 KiB stack buffer, receives argument `0x12345678ULL` via `RDI`, and writes a canary `0xDEADC0DEBEEFCAFE` into its stack.
- **Phase B: Voluntary Yield**:
  Worker calls `thread_yield_to(NULL)`. Control transfers back to the bootstrap thread. Bootstrap resumes at the switch call site, confirms worker executed, and verifies worker state is `READY`.
- **Phase C: Worker Resumption**:
  Bootstrap calls `thread_switch_to(worker)` again. Worker resumes at the instruction following its yield call. Worker confirms its local canary `0xDEADC0DEBEEFCAFE` survived suspension with zero corruption.
- **Phase D: Safe Termination**:
  Worker calls `thread_exit(42)`. Control transfers back to the bootstrap thread without freeing the stack while running on it. Bootstrap verifies exit code `42`, confirms worker is `TERMINATED`, and safely calls `thread_destroy(worker->tid)` to deallocate the stack on the bootstrap thread.

---

## 6. Standalone & Live Verification Results

### 1. 21-Point Standalone Unit Test Suite (`scratch/test_thread_standalone.c`)
Executed under GCC in WSL with memory leak auditing:
```
====================================================================
  GMU OS 0.2 MILESTONE 10.2: 21-POINT COOPERATIVE CONTEXT-SWITCH & DEFENSIVE TEST
====================================================================

[PHASE 1 - 10] Running 4-phase deterministic handoff test...
[TEST 01] Main-to-worker context switch: PASS (Worker executed on stack RSP 0x642290c98000)
[TEST 02] Worker-to-main voluntary yielding: PASS (Worker yielded control back to bootstrap thread TID 0)
[TEST 03] Resumption of suspended worker: PASS (Worker successfully resumed at instruction following yield)
[TEST 04] Worker-local execution state survival across suspension: PASS (Canary 0xDEADC0DEBEEFCAFE preserved intact)
[TEST 05] Current-thread identity after handoffs: PASS (g_current_thread is bootstrap TID 0 'kernel_main')
[TEST 06] Correct READY / RUNNING state transitions: PASS (Bootstrap thread is RUNNING; worker transitioned READY->RUNNING->READY->RUNNING->TERMINATED)
[TEST 07] Correct worker entry argument received via RDI: PASS (Argument 0x0000000012345678 received via RDI exactly)
[TEST 08] Correct worker return / exit value: PASS (Exit code 42 recorded in TCB upon thread_exit)
[TEST 09] Safe worker termination (no stack free while executing): PASS (Control transferred to bootstrap stack before worker destruction)
[TEST 10] Safe destruction after termination: PASS (Worker TID 1 cleanly freed from thread table)
[TEST 11] Rejection of NULL target in thread_switch_to: PASS (Correctly rejected with THREAD_ERR_INVALID_PARAM)
[TEST 12] Rejection of unregistered target pointers: PASS (Correctly rejected out-of-table target)
[TEST 13] Rejection of non-READY / terminated targets: PASS (Correctly rejected with THREAD_ERR_STATE)
[TEST 14] Rejection of self-switching: PASS (Correctly rejected with THREAD_ERR_BUSY)
[TEST 15] Repeated multi-roundtrip handoffs (5 yield ping-pongs): PASS (5 ping-pongs executed without stack corruption, final exit 100)
[TEST 16] Repeated create/switch/destroy cycles (10 iterations) & memory leak audit: PASS (10 complete cycles executed, 0 active allocations, net leak = 0 bytes)
[TEST 17] Rejection of before-table pointer: PASS (Correctly rejected with THREAD_ERR_INVALID_PARAM)
[TEST 18] Rejection of one-past-end pointer (&g_thread_table[MAX_THREADS]): PASS (Correctly rejected with THREAD_ERR_INVALID_PARAM)
[TEST 19] Rejection of misaligned pointer inside thread-table range: PASS (Correctly rejected misaligned pointer with THREAD_ERR_INVALID_PARAM)
[TEST 20] Rejection of unused thread-table slot: PASS (Correctly rejected unused slot with THREAD_ERR_NOT_FOUND)
[TEST 21] Acceptance of valid registered READY thread pointer: PASS (Valid target successfully accepted and executed)

====================================================================
  UNIT TEST SUMMARY: 21 / 21 TESTS PASSED (0 FAILED)
====================================================================
```

---

### 2. Live QEMU Regression & Visual Evidence
Verified across 8 checkpoints in QEMU with OVMF firmware:

| Step | Verification Checkpoint | Evidence Artifact | Status |
| :--- | :--- | :--- | :--- |
| **01** | CYBERDSK Desktop Cold Boot | `evidence/milestone10_2/m10_2_01_cyberdsk_boot.png` | **VERIFIED** |
| **02** | Initial `threads` Shell Telemetry (TID 0 RUNNING) | `evidence/milestone10_2/m10_2_02_terminal_threads.png` | **VERIFIED** |
| **03** | Interactive `threadtest` Command (Phase A–D Pass) | `evidence/milestone10_2/m10_2_03_terminal_threadtest.png` | **VERIFIED** |
| **04** | Post-Test `threads` Telemetry (Clean Destruction) | `evidence/milestone10_2/m10_2_04_terminal_threads_post.png` | **VERIFIED** |
| **05** | Terminal Storage Operations (`pwd`, `ls`, `cat`) | `evidence/milestone10_2/m10_2_05_terminal_storage.png` | **VERIFIED** |
| **06** | File Sentinel Subdirectory Navigation | `evidence/milestone10_2/m10_2_06_file_sentinel.png` | **VERIFIED** |
| **07** | CoreWatch Hardware Telemetry & PIT Uptime | `evidence/milestone10_2/m10_2_07_monitor.png` | **VERIFIED** |
| **08** | CyberPong Engine & ResQ Text Editor | `evidence/milestone10_2/m10_2_08_apps.png` | **VERIFIED** |

---

## 7. Build Hashes & Artifact Verification

### 1. Compiled Binaries (SHA-256)
- **`build/KERNEL64.ELF`**:
  `C995F4B2B2ED2CAC20F8803DCA6E9998B6509F32670901403A0B42FEC9AE2FD7`
- **`build/BOOTX64.EFI`**:
  `F8D9B38585A6CA93ED8208D9D01F927E5D1CB7B52EFFA9EBA1DE05BDDB0AD9A4`
- **`disk_images/gmuos2.img`**:
  `47C55843C92AC8F36AFF55A7006B734AF9C1D8462EA2FCACA79DB17AF29E3AD9`

### 2. GMU OS 0.1 Baseline Floppy Image (SHA-256)
- **Path**: `GMU_OS_0.1_C_Oriented/GMU_OS_0.1_C_Oriented/disk_images/gmuos.flp`
- **Hash**: `0D9512E5064967BE3DF0CD3AE09856222C769739079EC30A65B8543ADF6CDA47` (**Unaltered**)

### 3. Backups Created & Preserved
- `GMU_OS_0.2_BACKUP_PRE_M10_2_VERIFIED` (Pre-implementation snapshot)
- `GMU_OS_0.2_BACKUP_M10_2_VERIFIED` (Post-implementation verified milestone)
- `GMU_OS_0.2_BACKUP_PRE_M10_2_CORRECTION_VERIFIED` (Pre-pointer-correction snapshot)
- `GMU_OS_0.2_BACKUP_M10_2_CORRECTED_VERIFIED` (Post-pointer-correction verified milestone)

---

## 8. Files Modified & Added

| File Path | Action | Description |
| :--- | :--- | :--- |
| `kernel/sched/thread.h` | Modified | Added `thread_switch_to`, `thread_yield_to`, test structures, inline CLI/STI helpers |
| `kernel/sched/thread.c` | Modified | Implemented `thread_switch_to`, `thread_yield_to`, `thread_exit` handoff, static assertions |
| `kernel/shell/commands.c` | Modified | Added built-in command `threadtest` for interactive verification |
| `scratch/test_thread_standalone.c` | Modified | Expanded to 21-point unit test suite with handoff, stride, and defensive checks |
| `scratch/test_milestone10_2_qemu.py` | **Created** | QEMU live regression script capturing 8 evidence checkpoints |

---

## 9. Known Limitations & Architectural Scope

1. **Deterministic Direct-Target Only**: In accordance with Milestone 10.2 constraints, no general scheduler exists yet. Switching requires an explicit target thread.
2. **Temporary Termination Policy**: The termination handoff to the bootstrap thread (TID 0) is a deterministic foundation pattern; general runnable-thread selection will be introduced in Milestone 10.3.
3. **No Timer Preemption**: Switching is voluntary (cooperative). Uncooperative threads that do not yield or exit will monopolize CPU execution until preemption is implemented.

---

## 10. Stop Condition & Next Milestone Readiness

All tasks specified for **Milestone 10.2** have been executed, mathematically and empirically proven, verified in standalone tests, and regression-tested in live QEMU. Execution is stopped at the Milestone 10.2 boundary.
Milestone 10.3 (Ready Queue, Cooperative Round-Robin Scheduling & Yield Dispatcher) will commence upon separate user authorization.
