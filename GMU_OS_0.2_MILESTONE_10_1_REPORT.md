# GMU OS 0.2 — MILESTONE 10.1 REPORT
**CPU Context Architecture & Kernel Thread Foundation**

---

## 1. Executive Summary

Milestone 10.1 establishes the foundational architecture and runtime structures required for kernel multitasking in GMU OS 0.2. In strict compliance with the milestone requirements, no preemptive scheduling or cooperative task switching has been activated in normal execution yet. The objective was to build a rigorous, leak-free, and mathematically sound thread foundation before introducing multitasking mechanisms.

### Key Milestones Achieved
1. **CPU Context Architecture**: Designed an x86-64 System V AMD64 ABI compliant cooperative context frame (`cpu_context_t`) preserving callee-saved registers (`R15`, `R14`, `R13`, `R12`, `RBX`, `RBP`), `RFLAGS`, and `RIP` with guaranteed 16-byte stack alignment.
2. **Thread Control Block (TCB)**: Implemented `thread_t` containing unique monotonic thread IDs, lifecycle state flags (`UNUSED`, `NEW`, `READY`, `RUNNING`, `BLOCKED`, `TERMINATED`), stack tracking, saved context pointer (`rsp`), entry function, arguments, exit status, and reserved scheduling metadata.
3. **Kernel Thread Stack Management**: Implemented safe, bounded stack allocation via `kmalloc()` with strict size enforcement (4 KiB minimum, 64 KiB maximum, 16 KiB default), 16-byte alignment enforcement, OOM detection with zero leaks, and running stack protection.
4. **Thread Lifecycle Management**: Created `thread_init()`, `thread_create()`, `thread_destroy()`, `thread_get_current()`, `thread_get_by_id()`, `thread_get_at_index()`, and `thread_exit()`. Automatically registers the executing kernel main thread as TID 0 (`kernel_main`, `THREAD_STATE_RUNNING`).
5. **Assembly Integration Preparation**: Created `thread_switch_context` and `thread_entry_trampoline` in `kernel/arch/x86_64/thread_asm.asm` establishing the exact register save/restore order and trampoline entry contract.
6. **Telemetry & Verification**: Added built-in shell command `threads` to inspect live TCBs and context frames; passed a 14-point standalone unit test suite with 100% success; verified live kernel stability and application functionality in QEMU/OVMF.

---

## 2. Architecture Investigation

Prior to implementation, the existing CPU execution model and subsystem interfaces were audited:

### 1. Existing CPU Execution Model & Stack Layout
- **Kernel Entry** (`kernel/arch/x86_64/entry.asm`):
  The bootloader hands off to `_start` in 64-bit long mode. `entry.asm` establishes a static 64 KiB kernel stack (`kernel_stack` in `.bss`) with 16-byte alignment (`and rsp, -16`), clears the direction flag (`cld`), and invokes `kernel_main`.
- **GDT & Segments** (`kernel/arch/x86_64/gdt.c`):
  The kernel operates in a flat 64-bit Ring 0 address space. Segment descriptors:
  - Selector `0x08`: 64-bit Kernel Code Segment (`KERNEL_CS`, Long Mode L=1, D=0).
  - Selector `0x10`: 64-bit Kernel Data Segment (`KERNEL_DS`, Read/Write).
  - Data segments `DS`, `ES`, `SS`, `FS`, `GS` are loaded with `0x10`.
  - No user-mode (Ring 3) or TSS segment currently exists or is needed for kernel threads.
- **IDT & Hardware Interrupts** (`kernel/arch/x86_64/interrupts.asm`):
  On hardware interrupt (IRQ), the CPU hardware automatically pushes:
  `SS` -> `RSP` -> `RFLAGS` -> `CS` -> `RIP` (and dummy/real error code).
  `interrupts.asm` saves all general-purpose registers (`RAX` through `R15`) to construct `irq_frame_t`.
- **Timer Interrupt (PIT)** (`kernel/drivers/timer.c`):
  Configured for 100 Hz. Vector 32 (IRQ0) increments `g_timer_ticks` and sends PIC EOI. Does not switch stacks or invoke scheduling.

### 2. What Must Be Preserved During a Context Switch
A clear architectural distinction exists between **interrupt frames** and **cooperative context-switch frames**:
- **Interrupt Frame** (Asynchronous): Triggered by external hardware at arbitrary instructions. Must preserve *all* volatile and non-volatile registers (`RAX`, `RCX`, `RDX`, `RBX`, `RSP`, `RBP`, `RSI`, `RDI`, `R8`–`R15`, `RFLAGS`, `RIP`).
- **Cooperative Context Switch** (Synchronous): Triggered when a thread voluntarily yields or blocks via a C function call `thread_switch_context(old_rsp, new_rsp)`.
  Per the **System V AMD64 ABI**:
  - Caller-saved (scratch) registers (`RAX`, `RCX`, `RDX`, `RSI`, `RDI`, `R8`–`R11`) are discarded or saved by the caller across function calls.
  - Callee-saved (non-volatile) registers (`RBX`, `RBP`, `R12`, `R13`, `R14`, `R15`) **must** be preserved by the callee.
  - `RFLAGS` must be saved to preserve the interrupt enable flag (`IF`) and arithmetic status across task boundaries.
  - Return `RIP` is placed on the stack by the `call` instruction.
  - Stack pointer `RSP` is swapped to the target thread's stack.

---

## 3. CPU Context Structure Design

**Source Header**: `kernel/sched/thread.h`

```c
typedef struct cpu_context {
    uint64_t r15;       /* Stack offset 0  (top of saved stack / thread->rsp) */
    uint64_t r14;       /* Stack offset 8  */
    uint64_t r13;       /* Stack offset 16 (Initial frame: argument 'arg')     */
    uint64_t r12;       /* Stack offset 24 (Initial frame: function 'entry')   */
    uint64_t rbx;       /* Stack offset 32 */
    uint64_t rbp;       /* Stack offset 40 (Frame pointer base = 0)           */
    uint64_t rflags;    /* Stack offset 48 (Saved flags; 0x202 = IF enabled)   */
    uint64_t rip;       /* Stack offset 56 (Instruction pointer / trampoline)  */
} __attribute__((packed)) cpu_context_t;
```

### ABI & Alignment Contract
1. **Size**: Exactly 64 bytes (8 x 8 bytes). Because 64 is a multiple of 16, allocating this frame preserves 16-byte stack alignment.
2. **Alignment Math**:
   - Stack top: `stack_top = (stack_base + stack_size) & ~0xFULL`.
   - Frame position: `ctx = (cpu_context_t *)(stack_top - sizeof(cpu_context_t))`.
   - Since `stack_top % 16 == 0` and `sizeof(cpu_context_t) == 64`, `((uintptr_t)ctx) % 16 == 0`.
   - When `thread_switch_context` returns (`ret`), it pops `RIP` (8 bytes), leaving RSP = 8 (mod 16) upon entering `thread_entry_trampoline`. When the trampoline calls `entry(arg)` via `call r12`, the `call` instruction pushes the 8-byte return address, restoring RSP = 0 (mod 16) inside the thread entry function in exact conformance with the System V ABI.

---

## 4. Thread Control Block (TCB) Design

**Source Header**: `kernel/sched/thread.h`

```c
typedef struct thread {
    uint32_t        tid;                   /* Unique thread ID (0 = kernel_main) */
    char            name[THREAD_NAME_MAX]; /* Descriptive name (max 32 chars)   */
    thread_state_t  state;                 /* Current lifecycle state            */

    void           *stack_base;            /* Base of allocated kernel stack     */
    size_t          stack_size;            /* Allocated stack size in bytes      */
    void           *rsp;                   /* Saved stack pointer                */

    thread_entry_t  entry;                 /* Thread entry function pointer      */
    void           *arg;                   /* Argument passed to entry           */
    int             exit_status;           /* Thread exit code                   */

    /* Reserved metadata for future scheduling milestones */
    uint32_t        priority;              /* Thread priority (default 0)        */
    uint64_t        ticks_spent;           /* Total execution tick accounting    */
    uint64_t        sleep_until_tick;      /* Timer sleep wake target            */
    struct thread  *next;                  /* Scheduler runqueue link            */
    struct thread  *prev;                  /* Scheduler runqueue link            */
} thread_t;
```

### Lifecycle States & Transitions
- `thread_init()` initializes TID 0 as `THREAD_STATE_RUNNING` (active kernel main thread).
- `thread_create()` initializes new threads as `THREAD_STATE_READY` (prepared context, but not executed).
- `thread_destroy()` frees the stack and returns the TCB to `THREAD_STATE_UNUSED`.
- A thread currently in `THREAD_STATE_RUNNING` cannot be destroyed (`THREAD_ERR_BUSY`).

---

## 5. Kernel Thread Stack Management

**Source Implementation**: `kernel/sched/thread.c`

1. **Size Validation & Bounding**:
   - Minimum stack: 4096 bytes (4 KiB).
   - Maximum stack: 65536 bytes (64 KiB).
   - Default stack: 16384 bytes (16 KiB).
   - Stacks smaller than 4 KiB or larger than 64 KiB are rejected with `NULL`.
   - Stack sizes are aligned up to 16 bytes: `stack_size = (stack_size + 15) & ~15ULL`.
2. **Allocation & Heap Integration**:
   - Allocated dynamically via `kmalloc(stack_size)`.
   - In GMU OS 0.2, the kernel heap at `0x40000000` (1 GiB) is mapped into the kernel PML4 page tables. Virtual addresses within allocated blocks are contiguous and backed by physical memory.
3. **Safety & Zero-Leak Guarantees**:
   - If `kmalloc()` fails (e.g. out of memory), the TCB slot is immediately reset to `THREAD_STATE_UNUSED` and `NULL` is returned without leaking table slots.
   - The stack is zeroed upon allocation.
   - Attempting to destroy the currently running thread (`tid == 0` or `g_current_thread`) is blocked with `THREAD_ERR_BUSY` to prevent deallocating active stacks.

---

## 6. Assembly Integration Preparation

**Source Assembly**: `kernel/arch/x86_64/thread_asm.asm`

### 1. Context Switch Routine (`thread_switch_context`)
Follows System V AMD64 ABI calling convention:
- **Argument 1 (`RDI`)**: `old_rsp` (`void **`) — address where current `RSP` is saved.
- **Argument 2 (`RSI`)**: `new_rsp` (`void *`) — address of target thread's saved `RSP`.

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

    ; 5. Return to new thread's execution point
    ret
```

### 2. Thread Entry Trampoline (`thread_entry_trampoline`)
When a new thread is activated, `ret` pops `ctx->rip` pointing to `thread_entry_trampoline`:
```nasm
thread_entry_trampoline:
    cld                     ; Clear direction flag per ABI
    mov rdi, r13            ; Pass arg (stored in R13) to entry in RDI
    call r12                ; Call entry(arg)
    mov rdi, rax            ; Pass return code to thread_exit
    call thread_exit
.halt_loop:
    cli
    hlt
    jmp .halt_loop
```

---

## 7. Verification Suite Results

### 1. 14-Point Standalone Unit Test Suite (`scratch/test_thread_standalone.c`)
Executed under GCC with mock tracked memory management:
```
====================================================================
  GMU OS 0.2 MILESTONE 10.1: 14-POINT THREAD FOUNDATION TEST SUITE
====================================================================

[TEST 01] TCB & subsystem initialization: PASS (TID 0 'kernel_main' RUNNING, stack: 0x5b1b78f2b040, sz: 65536)
[TEST 02] Unique monotonic thread IDs: PASS (Generated sequential unique TIDs: 1, 2, 3)
[TEST 03] Valid thread creation: PASS (Created thread TID 4 with state READY, sz 16384 B)
[TEST 04] Invalid stack size rejection: PASS (Properly rejected <4 KiB and >64 KiB stacks)
[TEST 05] Allocation failure handling (OOM detection): PASS (Gracefully returned NULL with no memory or slot leak)
[TEST 06] 16-Byte stack alignment verification: PASS (stack_base % 16 == 0, rsp % 16 == 0)
[TEST 07] Initial CPU context frame layout: PASS (RIP=trampoline, RFLAGS=0x202, R12=entry, R13=arg, RBP=0)
[TEST 08] Thread lookup by valid TID: PASS (Lookup TID 4 returned exact TCB 'calc_thread')
[TEST 09] Invalid thread lookup rejection: PASS (Non-existent TIDs correctly returned NULL)
[TEST 10] Thread state transition validation: PASS (Main thread is RUNNING; new thread is READY)
[TEST 11] Thread destruction & running stack protection: PASS (Running thread protected with THREAD_ERR_BUSY, valid thread destroyed)
[TEST 12] Repeated create/destroy cycles (32 iterations): PASS (Successfully churned 32 thread create/destroy cycles)
[TEST 13] Memory leak verification: PASS (0 active allocations, total alloc=327680 B == freed=327680 B)
[TEST 14] CPU context structure size & assembly contract: PASS (Size: 64 B [16-byte aligned], all 8 register offsets match assembly 1:1)

====================================================================
  UNIT TEST SUMMARY: 14 / 14 TESTS PASSED (0 FAILED)
====================================================================
```

---

### 2. Live QEMU Regression & Visual Evidence
Verified across 8 checkpoints in QEMU with OVMF firmware:

| Step | Verification Checkpoint | Evidence Artifact | Status |
| :--- | :--- | :--- | :--- |
| **01** | CYBERDSK Desktop Cold Boot | `evidence/milestone10_1/m10_1_01_cyberdsk_boot.png` | **VERIFIED** |
| **02** | Terminal `threads` Telemetry Command | `evidence/milestone10_1/m10_1_02_terminal_threads.png` | **VERIFIED** |
| **03** | Terminal `help` Built-in Command List | `evidence/milestone10_1/m10_1_03_terminal_help.png` | **VERIFIED** |
| **04** | Terminal Storage Operations (`pwd`, `ls`, `cat`) | `evidence/milestone10_1/m10_1_04_terminal_storage.png` | **VERIFIED** |
| **05** | Return to CYBERDSK Desktop (`desktop`) | `evidence/milestone10_1/m10_1_05_desktop_returned.png` | **VERIFIED** |
| **06** | File Sentinel Directory Browsing & Navigation | `evidence/milestone10_1/m10_1_06_file_sentinel.png` | **VERIFIED** |
| **07** | CoreWatch Hardware Monitor & Live Uptime | `evidence/milestone10_1/m10_1_07_monitor.png` | **VERIFIED** |
| **08** | CyberPong Engine & ResQ Text Editor | `evidence/milestone10_1/m10_1_08_apps.png` | **VERIFIED** |

---

## 8. Build Hashes & Artifact Verification

### 1. Compiled Binaries (SHA-256)
- **`build/KERNEL64.ELF`**:
  `49D501BFE3C9D45CB683BC10975FAF13B049FD01502DC842208A1578C9031AA7`
- **`build/BOOTX64.EFI`**:
  `F8D9B38585A6CA93ED8208D9D01F927E5D1CB7B52EFFA9EBA1DE05BDDB0AD9A4`
- **`disk_images/gmuos2.img`**:
  `6EBBB15624F622F9488B3F3752892E3550B6DD594979B7EBFB5DC9E6B9FE6F77`

### 2. GMU OS 0.1 Baseline Floppy Image (SHA-256)
- **Path**: `GMU_OS_0.1_C_Oriented/GMU_OS_0.1_C_Oriented/disk_images/gmuos.flp`
- **Hash**: `0D9512E5064967BE3DF0CD3AE09856222C769739079EC30A65B8543ADF6CDA47` (**Unaltered**)

### 3. Backups Created & Preserved
- `GMU_OS_0.2_BACKUP_PRE_M10_1_VERIFIED` (Pre-implementation snapshot)
- `GMU_OS_0.2_BACKUP_M10_1_VERIFIED` (Post-implementation verified milestone)

---

## 9. Files Modified & Added

| File Path | Action | Description |
| :--- | :--- | :--- |
| `kernel/sched/thread.h` | **Created** | CPU context structure, TCB definition, state enums, lifecycle prototypes |
| `kernel/sched/thread.c` | **Created** | Thread lifecycle implementation (`init`, `create`, `destroy`, `lookup`, `exit`) |
| `kernel/arch/x86_64/thread_asm.asm` | **Created** | Low-level context switch (`thread_switch_context`) & trampoline |
| `kernel/arch/x86_64/entry.asm` | Modified | Exported `kernel_stack` and `kernel_stack_top` symbols |
| `kernel/kernel_main.c` | Modified | Integrated `thread_init()` call after heap initialization |
| `kernel/shell/commands.c` | Modified | Added `threads` command for thread table telemetry |
| `build_uefi.sh` | Modified | Added compilation and linking of `thread_asm.o` and `thread.o` |
| `scratch/test_thread_standalone.c` | **Created** | 14-point standalone unit test suite |
| `scratch/test_milestone10_1_qemu.py` | **Created** | Live QEMU automation & visual evidence capture script |

---

## 10. Known Limitations & Architectural Scope

1. **Pre-Scheduling State**: As required by Milestone 10.1, no scheduler (cooperative or preemptive) has been activated. Newly created threads remain in `THREAD_STATE_READY` and are not scheduled or executed concurrently.
2. **Cooperative Switching Preparation**: The assembly context switch routine `thread_switch_context` is implemented and verified for structure alignment, but not wired into timer interrupts or idle loops until Milestone 10.2.
3. **No User-Mode (Ring 3)**: Threads run purely in 64-bit kernel mode (Ring 0) with supervisor privileges.

---

## 11. Stop Condition & Next Milestone Readiness

All tasks specified for **Milestone 10.1** have been completed, verified by standalone tests, and regression-tested in live QEMU. Execution is stopped at the Milestone 10.1 boundary.
Milestone 10.2 (Cooperative Context Switching & Yield Mechanism) will begin upon separate user authorization.
