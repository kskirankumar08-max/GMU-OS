# GMU OS 0.2 — MILESTONE 10.4 FINAL ARCHITECTURAL HARDENING REPORT
**Resolution of F-07 (Extended Register Safety) and Documentation Findings**

**Date:** November 19, 2026  
**Status:** **100% RESOLVED, AUDITED, VERIFIED, AND FROZEN**  
**Active Workspace:** `C:\Users\kiran_u0n5yyh\Downloads\os_pbl\GMU_OS_0.2_64BIT`  
**Verified Pre-Hardening Backup:** `C:\Users\kiran_u0n5yyh\Downloads\os_pbl\GMU_OS_0.2_BACKUP_PRE_M10_4_HARDENING_VERIFIED`  
**Verified Hardened Backup:** `C:\Users\kiran_u0n5yyh\Downloads\os_pbl\GMU_OS_0.2_BACKUP_M10_4_HARDENED_VERIFIED`  
**Original M10.4 Backup (Preserved):** `C:\Users\kiran_u0n5yyh\Downloads\os_pbl\GMU_OS_0.2_BACKUP_M10_4_VERIFIED`  

---

## 1. Executive Summary

Following the comprehensive independent source audit of Milestone 10.4, three findings were targeted for final architectural hardening within Milestone 10.4:
1. **Finding F-07 (Architectural Defect — Extended CPU Register Safety)**: Resolving the potential clobbering of unpreserved 128-bit XMM registers by enforcing a strict compiler-level general-purpose-register-only policy.
2. **Finding F-01 (Documentation Error — Cooperative Assembly Snippet)**: Reconciling the inverted push sequence in the M10.4 milestone report with the actual source code and verified stack offsets.
3. **Finding F-10 (Documentation Error — Standalone Test Banner Title)**: Updating the standalone unit test banner string to accurately identify Milestone 10.4.

All three findings have been completely resolved, mathematically audited across all translation units, and validated via 50 standalone tests and 10 live QEMU/OVMF visual checkpoints.

---

## 2. Root Cause & Resolution of F-07 (Extended Register Safety)

### 2.1 Technical Root Cause
The freestanding kernel context-switch engine preserves all 16 64-bit General-Purpose Registers (RAX–R15), RFLAGS, and the CPU return frame (SS, RSP, CS, RIP). However, neither the cooperative switch frame (64 bytes) nor the timer interrupt frame (176 bytes) executes `fxsave64`/`fxrstor64` or `xsave`/`xrstor` to save the 512-byte FPU/SSE extended state.

In `build_uefi.sh`, the kernel compilation flags were previously configured as:
```bash
K_CFLAGS="-m64 -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-stack-check -mno-red-zone -nostdlib -Wall -Wextra -Os -Ikernel"
```
Because `-mno-sse` or `-mgeneral-regs-only` was not specified, GCC 15.2.0 under `-Os` optimization recognized 16-byte string literal initializations (`"0123456789ABCDEF"`) and emitted 128-bit vector instructions (`movaps %xmm0`, `movups %xmm0`) in three functions:
- `hex_to_str` in `kernel/arch/x86_64/exceptions.c` (address `0x200418`)
- `term_print_hex` in `kernel/shell/term.c` (address `0x204e62`)
- `hex_to_str` in `kernel/ui/desktop.c` (address `0x207d34`)

If a thread executing `term_print_hex` were preempted by the PIT timer while `%xmm0` held active data, any subsequent operation utilizing `%xmm0` would clobber the interrupted thread's extended state.

### 2.2 Compiler & Target Verification
The cross-compilation toolchain was inspected:
- **Compiler**: GCC 15.2.0 (`gcc version 15.2.0 (Ubuntu 15.2.0-16ubuntu1)`)
- **Target**: `x86_64-linux-gnu`
- **Option Support**: Verified that GCC supports `-mgeneral-regs-only`. A probe compilation confirmed clean compilation without warnings or errors.

### 2.3 Corrected Compilation Policy
`-mgeneral-regs-only` was added to `K_CFLAGS` in `build_uefi.sh` (line 19):
```bash
K_CFLAGS="-m64 -mgeneral-regs-only -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-stack-check -mno-red-zone -nostdlib -Wall -Wextra -Os -Ikernel"
```
This flag explicitly instructs the code generator:
1. To use **only** general-purpose integer registers (RAX, RBX, RCX, RDX, RSI, RDI, RBP, RSP, R8–R15).
2. To strictly **forbid** the generation of SSE, SSE2, AVX, MMX, x87 FPU, and vector mask instructions.
3. To preserve the mandatory `-mno-red-zone` flag, ensuring the 128-byte red zone remains disabled.

---

## 3. Complete Instruction Audit Results

Following kernel rebuild with `-mgeneral-regs-only`, an exhaustive binary and source audit was conducted using `scratch/audit_simd.sh`:

### 3.1 Object File & Final ELF Disassembly Scan
Every compiled object file in `build/` and the final kernel binary `build/KERNEL64.ELF` was scanned via `objdump -d` for any occurrence of:
`xmm[0-9]`, `ymm[0-9]`, `zmm[0-9]`, `mm[0-9]`, `k[0-7]`, `movaps`, `movups`, `movdqa`, `movdqu`, `addps`, `subps`, `mulps`, `divps`, `xorps`, `andps`, `movss`, `addss`, `subss`, `mulss`, `divss`, `fld`, `fst`, `fadd`, `fsub`, `fxsave`, `fxrstor`, `xsave`, `xrstor`.

#### Per-Object Results:
```
build/app_registry.o: CLEAN
build/ata.o:          CLEAN
build/block_dev.o:    CLEAN
build/commands.o:     CLEAN
build/desktop.o:      CLEAN
build/dock.o:         CLEAN
build/entry.o:        CLEAN
build/exceptions.o:   CLEAN
build/fat32.o:        CLEAN
build/fb.o:           CLEAN
build/font.o:         CLEAN
build/gdt.o:          CLEAN
build/gmu_gop.o:      CLEAN
build/heap.o:         CLEAN
build/history.o:      CLEAN
build/idt.o:          CLEAN
build/interrupts.o:   CLEAN
build/irq.o:          CLEAN
build/kernel_main.o:  CLEAN
build/keyboard.o:     CLEAN
build/line_editor.o:  CLEAN
build/main.o:         CLEAN
build/parser.o:       CLEAN
build/pic.o:          CLEAN
build/pmm.o:          CLEAN
build/renderer.o:     CLEAN
build/shell.o:        CLEAN
build/term.o:         CLEAN
build/thread.o:       CLEAN
build/thread_asm.o:   CLEAN
build/timer.o:        CLEAN
build/vmm.o:          CLEAN
build/KERNEL64.ELF:   CLEAN (100% of SIMD/FPU instructions eliminated)
```

### 3.2 Hand-Written Assembly & Inline Assembly Audit
- **Hand-written assembly** (`kernel/arch/x86_64/entry.asm`, `interrupts.asm`, `thread_asm.asm`): Scanned for vector/FPU mnemonics. **Result: 100% CLEAN.**
- **Inline assembly in C files** (`kernel/**/*.c`): Scanned for `__asm__` blocks using vector registers. **Result: 100% CLEAN.**

**Conclusion on F-07**: Finding F-07 is **100% RESOLVED**. Because compiler-generated code and handwritten assembly are verified to never use extended registers, preserving general-purpose registers (RAX–R15) guarantees complete, uncompromised CPU context preservation across all preemptions.

---

## 4. Resolution of Documentation Findings (F-01 and F-10)

### 4.1 Resolution of F-01 (Inverted Cooperative Assembly Snippet)
- **Files Corrected**:
  - `reports/milestone_10_4/GMU_OS_0.2_MILESTONE_10_4_REPORT.md` (lines 111–140)
  - `GMU_OS_0.2_MILESTONE_10_4_REPORT.md` (lines 111–140)
- **Correction Applied**: The code snippet was updated to mirror the exact source code in `kernel/arch/x86_64/thread_asm.asm` (lines 41–47 and 60–67):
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
  ```
- **Status**: **RESOLVED (PASS)**.

### 4.2 Resolution of F-10 (Standalone Test Banner Title)
- **File Corrected**: `scratch/test_thread_standalone.c` (line 71)
- **Correction Applied**:
  - Changed from: `printf("  GMU OS 0.2 MILESTONE 10.3: READY QUEUE & ROUND-ROBIN SCHEDULER TEST\n");`
  - Changed to: `printf("  GMU OS 0.2 MILESTONE 10.4: PREEMPTIVE SCHEDULING & QUANTUM TEST\n");`
- **Status**: **RESOLVED (PASS)**.

---

## 5. Comprehensive Regression Results

### 5.1 Standalone Unit Test Suite (50 / 50 PASS)
Execution of `scratch/test_thread_standalone` verified all 50 unit tests:
```
====================================================================
  GMU OS 0.2 MILESTONE 10.4: PREEMPTIVE SCHEDULING & QUANTUM TEST
====================================================================

--- PART 1: READY QUEUE PRIMITIVES & DEFENSIVE TESTS ---
[TEST 01] Ready queue initialization (sched_init): PASS
[TEST 02] Empty queue dequeue (sched_dequeue): PASS
[TEST 03] Single-thread enqueue and dequeue: PASS
[TEST 04] FIFO queue ordering verification (A -> B -> C): PASS
[TEST 05] Multiple-thread enqueue/dequeue and count tracking: PASS
[TEST 06] Duplicate entry rejection (THREAD_ERR_BUSY): PASS
[TEST 07] Invalid thread pointer validation in sched_enqueue/remove: PASS
[TEST 08] Non-READY thread rejection in sched_enqueue: PASS
[TEST 09] Queue removal (sched_remove) on head, middle, and tail: PASS
[TEST 10] Queue count tracking accuracy against actual node traversal: PASS
[TEST 11] Queue link symmetry and integrity across churn: PASS

--- PART 2: ROUND-ROBIN SCHEDULER & CONCURRENCY TESTS ---
[TEST 12] Automatic next-runnable-thread selection via thread_yield(): PASS
[TEST 13] Bootstrap and worker bidirectional cooperative scheduling: PASS
[TEST 14] 3-Worker round-robin interleaving sequence (9 steps): PASS
[TEST 15] Worker resumption and stack canary preservation: PASS
[TEST 16] Worker termination via thread_exit(): PASS
[TEST 17] Safe stack reclamation via thread_reap_terminated(): PASS
[TEST 18] Empty queue handling in thread_yield(): PASS
[TEST 19] Repeated scheduling cycles (5 rounds of 3 workers): PASS
[TEST 20] Memory leak audit across repeated create/run/exit/reap cycles: PASS

--- PART 3: M10.2 REGRESSION & POINTER DEFENSIVE TESTS ---
[TEST 21] M10.2 4-Phase deterministic handoff test: PASS
[TEST 22] Target pointer validation in thread_switch_to: PASS
[TEST 23] Rejection of self-switch and non-READY targets: PASS
[TEST 24] Direct yield fallback to bootstrap (thread_yield_to(NULL)): PASS

--- PART 4: M10.4 PREEMPTION, QUANTUM & TELEMETRY TESTS ---
[TEST 25] Default quantum initialization (SCHED_DEFAULT_QUANTUM_TICKS = 5): PASS
[TEST 26] Configurable default quantum: PASS
[TEST 27] Per-thread quantum configuration (sched_set_thread_quantum): PASS
[TEST 28] Quantum countdown across timer ticks: PASS
[TEST 29] Quantum expiration detection at tick zero: PASS
[TEST 30] Quantum reload on turn renewal: PASS
[TEST 31] No-switch behavior when ready queue is empty: PASS
[TEST 32] FIFO queue rotation upon quantum expiration: PASS
[TEST 33] State transition: RUNNING -> READY on preempted thread: PASS
[TEST 34] State transition: READY -> RUNNING on selected incoming thread: PASS
[TEST 35] Context kind saved as THREAD_CONTEXT_INTERRUPT on preempted thread: PASS
[TEST 36] Context kind saved as THREAD_CONTEXT_COOPERATIVE on yielding thread: PASS
[TEST 37] Timer-driven preemption counter accounting: PASS
[TEST 38] Cooperative context switch counter accounting: PASS
[TEST 39] Total context switch accounting invariant (total == coop + preempt): PASS
[TEST 40] Global quantum expiration accounting counter: PASS
[TEST 41] Per-thread preemption counter tracking: PASS
[TEST 42] Mixed context kind dispatch (INTERRUPT and COOPERATIVE in queue): PASS
[TEST 43] Initial worker context compatibility (THREAD_CONTEXT_INITIAL): PASS
[TEST 44] Bootstrap thread preemption compatibility: PASS
[TEST 45] Queue link symmetry and count integrity after preemption: PASS
[TEST 46] Duplicate ready queue insertion prevention after preemption: PASS
[TEST 47] Terminated thread exclusion from preemption dispatch: PASS
[TEST 48] Safe stack reclamation for preempted-then-terminated workers: PASS
[TEST 49] Repeated preemption and quantum expiration cycles (5 rounds of 3 threads): PASS
[TEST 50] Memory leak audit across repeated creation, preemption and reaping cycles: PASS

====================================================================
  UNIT TEST SUMMARY: 50 / 50 TESTS PASSED (0 FAILED)
====================================================================
```

### 5.2 Live QEMU / OVMF Verification on Hardened Kernel
The hardened kernel was executed in QEMU with OVMF firmware, capturing all 10 checkpoints in `evidence/milestone10_4/`:
1. `m10_4_01_cyberdsk_boot.png`: CYBERDSK desktop boot ($1280 \times 800$, RGB)
2. `m10_4_02_terminal_preemptinfo_init.png`: Initial telemetry: 100 Hz, 5 ticks, 0 switches
3. `m10_4_03_terminal_preempttest.png`: **Preemption Verification**: 9 timer preemptions logged across 3 CPU-bound workers; all 5 checkpoints PASS
4. `m10_4_04_terminal_preemptinfo_post.png`: Switch accounting invariant: Total == Coop + Preempt VALID
5. `m10_4_05_terminal_threads.png`: Registered threads TCB contexts and quantum telemetry
6. `m10_4_06_terminal_schedtest_regression.png`: M10.3 cooperative round-robin regression PASS
7. `m10_4_07_terminal_threadtest_regression.png`: M10.2 4-phase handoff regression PASS (exit code 42)
8. `m10_4_08_terminal_storage.png`: Storage regression: `pwd` (`/`), `ls` (6 entries), `cat hello.txt` output verified
9. `m10_4_09_monitor.png`: CoreWatch monitor desktop app active
10. `m10_4_10_file_sentinel.png`: File Sentinel FAT32 explorer desktop app active

---

## 6. Binary Hashes & Build Reproducibility

The final hardened binaries were generated by the cross-toolchain:

```
Binary File           Size (Bytes)   SHA-256 Checksum
--------------------  -------------  ----------------------------------------------------------------
build/KERNEL64.ELF           87,536  30447DBF931F6FFCFF1AFE9F90A5D71CFDE81E2E91714FD13CD34A2888D90DE4
build/BOOTX64.EFI            56,995  F8D9B38585A6CA93ED8208D9D01F927E5D1CB7B52EFFA9EBA1DE05BDDB0AD9A4
disk_images/gmuos2.img   67,108,864  C3EFB3549A2C06D63BC1506217E7960B6398E13002D488A9B271AE0074208AB9
```

---

## 7. Backup Verification & Relationship

To maintain strict provenance across all stages of M10.4, three distinct verified backups exist:
1. **Pre-Implementation Baseline Backup**:  
   `GMU_OS_0.2_BACKUP_PRE_M10_4_VERIFIED`  
   Captures the workspace immediately after freezing M10.3 (241 files, 98,414,270 bytes).
2. **Initial M10.4 Implementation Backup (Preserved Unchanged)**:  
   `GMU_OS_0.2_BACKUP_M10_4_VERIFIED`  
   Captures M10.4 prior to architectural hardening (280 files, 129,720,934 bytes).
3. **Pre-Hardening Snapshot Backup**:  
   `GMU_OS_0.2_BACKUP_PRE_M10_4_HARDENING_VERIFIED`  
   Captures the workspace prior to adding `-mgeneral-regs-only` (282 files, 129,753,959 bytes).
4. **Final Hardened Backup**:  
   `GMU_OS_0.2_BACKUP_M10_4_HARDENED_VERIFIED`  
   Captures the hardened, audited, and verified baseline with `-mgeneral-regs-only` and all findings resolved.

---

## 8. Resolution Status of Independent Audit Findings

| Audit Finding ID | Description | Initial Classification | Hardened Classification | Resolution Summary |
|:----------------:|:------------|:----------------------:|:-----------------------:|:-------------------|
| **F-01** | Cooperative push snippet inversion | DOCUMENTATION ERROR | **RESOLVED (PASS)** | Report Section 2.4 updated to match `thread_asm.asm` push sequence. |
| **F-02** | 176-byte interrupt frame & `iretq` order | PASS | **PASS** | Re-verified; mathematically exact. |
| **F-03** | Interrupt RSP pointer authenticity | PASS | **PASS** | Re-verified; points to original frame on thread stack. |
| **F-04** | PIC EOI sequencing before dispatch | PASS | **PASS** | Re-verified; executed prior to `thread_restore_context()`. |
| **F-05** | SysV AMD64 16-byte alignment | PASS | **PASS** | Re-verified; `cld` and alignment invariant maintained. |
| **F-06** | `-mno-red-zone` enforcement | PASS | **PASS** | Re-verified; active across all compilation units. |
| **F-07** | Extended register preservation safety | FAIL | **RESOLVED (PASS)** | Added `-mgeneral-regs-only` to `K_CFLAGS`; 100% of SIMD/FPU instructions eliminated from kernel. |
| **F-08** | Scheduler state transitions & FIFO queue | PASS | **PASS** | Re-verified across all 50 standalone tests. |
| **F-09** | Genuine preemption without voluntary yields | PASS | **PASS** | Re-verified via worker disassembly; 9 timer preemptions logged. |
| **F-10** | Standalone test banner title string | DOCUMENTATION ERROR | **RESOLVED (PASS)** | Banner title updated to identify Milestone 10.4. |
| **F-11** | Live QEMU screenshots ($1280 \times 800$, RGB) | PASS | **PASS** | All 10 screenshots re-captured and validated on hardened build. |
| **F-12** | Backup SHA-256 integrity | PASS | **PASS** | All backups verified with 0 missing, 0 unexpected, 0 mismatches. |

---

## 9. Final Conclusion

With the complete resolution of F-07 (`-mgeneral-regs-only` enforced, 0 vector instructions present), F-01 (assembly documentation reconciled), and F-10 (test banner updated), Milestone 10.4 is declared:

### **FULLY CLOSED AND VERIFIED**

Development has ceased. No changes to scheduling algorithms or additional features have been introduced. Milestone 10.5 has not been started. Awaiting explicit authorization.
