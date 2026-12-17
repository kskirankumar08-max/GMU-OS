# GMU OS 0.2 — M10.3 BOOTSTRAP RESUMPTION TRACE RECONCILIATION
**Full CPU Context-Switch Chronology, Queue Dynamics, and Worker-Log Disambiguation**

---

## 1. Executive Summary & Audit Resolution

This investigation performs a rigorous, read-only reconciliation of the thread scheduling and context-switch trace in Milestone 10.3.

### The Question Under Investigation:
The user correctly identified a fundamental scheduler mechanic:
When Bootstrap thread (TID 0) is executing in `sched_run_concurrency_test()` and calls `thread_yield()`, does TID 0 get appended to the ready queue tail like any other `RUNNING` thread? If so, does the ready queue rotate TID 0 into execution after each full cycle of workers ($A \rightarrow B \rightarrow C$), and did the previous audit trace omit these intermediate Bootstrap resumptions?

### Key Findings & Verdict:
1. **Bootstrap Is Symmetrically Enqueued**: **CONFIRMED**. `thread_yield()` contains **no exception or exclusion check** for TID 0. When Bootstrap (TID 0) yields while `THREAD_STATE_RUNNING`, line 568 unconditionally executes:
   ```c
   curr->state = THREAD_STATE_READY;
   sched_enqueue(curr);
   ```
   `sched_enqueue()` validates `&g_thread_table[0]` as a legitimate slot and appends TID 0 to the tail of the ready queue.
2. **Bootstrap Resumes After Every Worker Cycle**: **CONFIRMED**. In the 3-worker test, the ready queue contains 4 runnable threads: `A`, `B`, `C`, and `0`. Because scheduling is strictly FIFO round-robin, the CPU context-switch sequence is:
   $$\text{TID 0} \rightarrow \text{A} \rightarrow \text{B} \rightarrow \text{C} \rightarrow \mathbf{\text{TID 0}} \rightarrow \text{A} \rightarrow \text{B} \rightarrow \text{C} \rightarrow \mathbf{\text{TID 0}} \rightarrow \text{A} \rightarrow \text{B} \rightarrow \text{C} \rightarrow \mathbf{\text{TID 0}} \dots$$
3. **Reconciliation of the 9-Step Log**:
   - The reported sequence $\text{A1} \rightarrow \text{B1} \rightarrow \text{C1} \rightarrow \text{A2} \rightarrow \text{B2} \rightarrow \text{C2} \rightarrow \text{A3} \rightarrow \text{B3} \rightarrow \text{C3}$ represents the **Worker-Only Telemetry Log** recorded in `step_tids[]` by `sched_concurrency_worker_entry()`.
   - Bootstrap TID 0 executes the test harness loop in `sched_run_concurrency_test()`, which checks termination conditions and immediately yields without recording a step in `step_tids[]`.
   - The **Complete Hardware CPU Context-Switch Sequence** comprises **16 discrete context switches**, including **4 intermediate returns to Bootstrap TID 0**.
4. **Correction of Previous Audit**: The earlier audit trace in Part A focused exclusively on worker-to-worker handoffs and omitted the intermediate Bootstrap thread resumptions. This document provides the complete, authoritative 16-switch chronology.

---

## 2. Source-Level Mechanics of Bootstrap Participation

### 2.1 The Dispatcher: `thread_yield()`
From [kernel/sched/thread.c](file:///C:/Users/kiran_u0n5yyh/Downloads/os_pbl/GMU_OS_0.2_64BIT/kernel/sched/thread.c#L565-L584):
```c
565:     if (next && next != curr) {
566:         /* If outgoing thread is RUNNING, transition to READY and append to ready queue tail */
567:         if (curr->state == THREAD_STATE_RUNNING) {
568:             curr->state = THREAD_STATE_READY;
569:             sched_enqueue(curr);
570:         }
571: 
572:         /* Transition incoming thread to RUNNING */
573:         next->state = THREAD_STATE_RUNNING;
574:         g_current_thread = next;
575:         g_sched_switch_count++;
576: 
577:         /* Architecture context switch */
578:         thread_switch_context(&curr->rsp, next->rsp);
579: 
580:         /* When execution resumes here, this thread has been switched back to */
581:         g_current_thread = curr;
582:         curr->state = THREAD_STATE_RUNNING;
583:     }
```
**Key Observation**:
- There is **no condition** `if (curr->tid != 0)`.
- When Bootstrap TID 0 calls `thread_yield()`, `curr == &g_thread_table[0]` and `curr->state == THREAD_STATE_RUNNING`.
- TID 0 is transitioned to `THREAD_STATE_READY` and enqueued via `sched_enqueue(&g_thread_table[0])`.

### 2.2 Ready Queue Admission: `sched_enqueue()`
From [kernel/sched/thread.c](file:///C:/Users/kiran_u0n5yyh/Downloads/os_pbl/GMU_OS_0.2_64BIT/kernel/sched/thread.c#L81-L122):
- `table_start = (uintptr_t)&g_thread_table[0];`
- For TID 0, `addr == table_start`.
- Bound check: `addr >= table_start && addr < table_end` evaluates **TRUE**.
- Stride check: `(addr - table_start) % sizeof(thread_t) == 0` evaluates **TRUE**.
- State check: `thread->state == THREAD_STATE_READY` evaluates **TRUE**.
- Duplicate check: TID 0 is not yet in the ready queue, so the duplicate traversal passes.
- **Result**: TID 0 is appended to `g_ready_tail`. `g_ready_count` increments.

### 2.3 The Test Harness: `sched_run_concurrency_test()`
From [kernel/sched/thread.c](file:///C:/Users/kiran_u0n5yyh/Downloads/os_pbl/GMU_OS_0.2_64BIT/kernel/sched/thread.c#L884-L892):
```c
884:     /* 2. Bootstrap thread yields to let workers run in round-robin order */
885:     for (int y = 0; y < 10; y++) {
886:         if (wA->state == THREAD_STATE_TERMINATED &&
887:             wB->state == THREAD_STATE_TERMINATED &&
888:             wC->state == THREAD_STATE_TERMINATED) {
889:             break;
890:         }
891:         thread_yield();
892:     }
```
**Key Observation**:
- Bootstrap TID 0 executes this loop on its static kernel stack.
- Whenever Bootstrap resumes from `thread_yield()` at line 891:
  1. It checks whether workers A, B, and C have reached `THREAD_STATE_TERMINATED`.
  2. If they have not, it advances loop index `y` and immediately invokes `thread_yield()` again at line 891.
  3. **It does NOT log an entry into `g_sched_test_result.step_tids[]`**.

### 2.4 The Worker Entry: `sched_concurrency_worker_entry()`
From [kernel/sched/thread.c](file:///C:/Users/kiran_u0n5yyh/Downloads/os_pbl/GMU_OS_0.2_64BIT/kernel/sched/thread.c#L820-L843):
```c
820:     for (int iter = 1; iter <= 3; iter++) {
821:         /* Record step inside critical section */
822:         uint64_t flags = cpu_save_flags_and_cli();
823:         int s = g_sched_test_step;
824:         if (s < SCHED_MAX_CONCURRENCY_STEPS) {
825:             g_sched_test_result.step_tids[s] = tid;
826:             g_sched_test_result.step_iters[s] = iter;
827:             g_sched_test_step++;
828:             g_sched_test_result.total_steps = g_sched_test_step;
829:         }
830:         cpu_restore_flags(flags);
831: 
832:         /* Voluntarily yield using round-robin scheduler */
833:         thread_yield();
834: 
835:         /* Resumed: check canary */
836:         if (canary != (0xAA000000ULL | (worker_id << 16) | (tid & 0xFFFF))) {
837:             g_sched_test_result.canaries_verified = 0;
838:         }
839:     }
840: 
841:     /* Exit cleanly */
842:     thread_exit(100 + (int)worker_id);
```
**Key Observation**:
- Only the 3 workers execute lines 825–828, recording exactly 9 steps:
  3 workers $\times$ 3 iterations = 9 steps.
- The 9 logged steps in `schedtest` represent the **worker-level interleaved progress**, while the CPU seamlessly executes 16 context switches that include Bootstrap supervision.

---

## 3. Complete Chronological CPU Context-Switch Trace (16 Switches)

Below is the complete, unbroken hardware CPU execution trace from test start to final stack reaping.

### Initial State
- **Bootstrap TID 0**: `THREAD_STATE_RUNNING`, active stack `kernel_stack` in CPU `RSP`.
- **Worker A (TID 1)**: `THREAD_STATE_READY`, stack allocated at heap, initial context frame at `top - 64`.
- **Worker B (TID 2)**: `THREAD_STATE_READY`, stack allocated at heap, initial context frame at `top - 64`.
- **Worker C (TID 3)**: `THREAD_STATE_READY`, stack allocated at heap, initial context frame at `top - 64`.
- **Ready Queue**: `[ Head: A -> B -> C : Tail ]` (`g_ready_count = 3`).
- **`g_current_thread`**: `&g_thread_table[0]` (TID 0).

---

### Detailed Switch Table (16 Context Switches)

| Switch # | Outgoing TID | Incoming TID | Outgoing State | Incoming State | Ready Queue Before Switch | Ready Queue After Switch | Resumption Execution Point |
| :---: | :---: | :---: | :---: | :---: | :--- | :--- | :--- |
| **01** | **0** | **A (1)** | `READY` (568) | `RUNNING` (573) | `[ A -> B -> C ]` | `[ B -> C -> 0 ]` | `thread_entry_trampoline` (`thread_asm.asm:56`) |
| **02** | **A (1)** | **B (2)** | `READY` (568) | `RUNNING` (573) | `[ B -> C -> 0 ]` | `[ C -> 0 -> A ]` | `thread_entry_trampoline` (`thread_asm.asm:56`) |
| **03** | **B (2)** | **C (3)** | `READY` (568) | `RUNNING` (573) | `[ C -> 0 -> A ]` | `[ 0 -> A -> B ]` | `thread_entry_trampoline` (`thread_asm.asm:56`) |
| **04** | **C (3)** | **0** | `READY` (568) | `RUNNING` (573) | `[ 0 -> A -> B ]` | `[ A -> B -> C ]` | `thread_yield()` line 581 (Bootstrap on `kernel_stack`) |
| **05** | **0** | **A (1)** | `READY` (568) | `RUNNING` (573) | `[ A -> B -> C ]` | `[ B -> C -> 0 ]` | `thread_yield()` line 581 (Worker A on heap stack) |
| **06** | **A (1)** | **B (2)** | `READY` (568) | `RUNNING` (573) | `[ B -> C -> 0 ]` | `[ C -> 0 -> A ]` | `thread_yield()` line 581 (Worker B on heap stack) |
| **07** | **B (2)** | **C (3)** | `READY` (568) | `RUNNING` (573) | `[ C -> 0 -> A ]` | `[ 0 -> A -> B ]` | `thread_yield()` line 581 (Worker C on heap stack) |
| **08** | **C (3)** | **0** | `READY` (568) | `RUNNING` (573) | `[ 0 -> A -> B ]` | `[ A -> B -> C ]` | `thread_yield()` line 581 (Bootstrap on `kernel_stack`) |
| **09** | **0** | **A (1)** | `READY` (568) | `RUNNING` (573) | `[ A -> B -> C ]` | `[ B -> C -> 0 ]` | `thread_yield()` line 581 (Worker A on heap stack) |
| **10** | **A (1)** | **B (2)** | `READY` (568) | `RUNNING` (573) | `[ B -> C -> 0 ]` | `[ C -> 0 -> A ]` | `thread_yield()` line 581 (Worker B on heap stack) |
| **11** | **B (2)** | **C (3)** | `READY` (568) | `RUNNING` (573) | `[ C -> 0 -> A ]` | `[ 0 -> A -> B ]` | `thread_yield()` line 581 (Worker C on heap stack) |
| **12** | **C (3)** | **0** | `READY` (568) | `RUNNING` (573) | `[ 0 -> A -> B ]` | `[ A -> B -> C ]` | `thread_yield()` line 581 (Bootstrap on `kernel_stack`) |
| **13** | **0** | **A (1)** | `READY` (568) | `RUNNING` (573) | `[ A -> B -> C ]` | `[ B -> C -> 0 ]` | `thread_yield()` line 581 (Worker A completes loop) |
| **14** | **A (1)** | **B (2)** | `TERMINATED` (595) | `RUNNING` (611) | `[ B -> C -> 0 ]` | `[ C -> 0 ]` *(A unlinked)* | `thread_yield()` line 581 (Worker B completes loop) |
| **15** | **B (2)** | **C (3)** | `TERMINATED` (595) | `RUNNING` (611) | `[ C -> 0 ]` | `[ 0 ]` *(B unlinked)* | `thread_yield()` line 581 (Worker C completes loop) |
| **16** | **C (3)** | **0** | `TERMINATED` (595) | `RUNNING` (611) | `[ 0 ]` | `[ EMPTY ]` *(C unlinked)* | `thread_yield()` line 581 (Bootstrap breaks loop & reaps) |

---

## 4. Disambiguation of Execution Layers

To eliminate all ambiguity, three distinct layers of activity are distinguished:

```
+---------------------------------------------------------------------------------------------------+
| LAYER 1: CPU CONTEXT SWITCHES (Hardware Context Switches via thread_switch_context)               |
|  0->A | A->B | B->C | C->0 | 0->A | A->B | B->C | C->0 | 0->A | A->B | B->C | C->0 | 0->A | A->B | B->C | C->0 |
|   (1)    (2)    (3)    (4)    (5)    (6)    (7)    (8)    (9)   (10)   (11)   (12)   (13)  (14)  (15)  (16) |
+---------------------------------------------------------------------------------------------------+
| LAYER 2: WORKER-LEVEL TELEMETRY LOG (g_sched_test_result.step_tids[])                             |
|  [Step 1: A1] [Step 2: B1] [Step 3: C1]                                                          |
|  [Step 4: A2] [Step 5: B2] [Step 6: C2]                                                          |
|  [Step 7: A3] [Step 8: B3] [Step 9: C3]                                                          |
|  (Total: Exactly 9 steps recorded, strictly verifying A->B->C worker interleaving)                 |
+---------------------------------------------------------------------------------------------------+
| LAYER 3: TEST-HARNESS SUPERVISOR ON TID 0 (sched_run_concurrency_test)                            |
|  y=0: yields to A                                                                                 |
|  y=1: resumed by C, checks termination (False), yields to A                                       |
|  y=2: resumed by C, checks termination (False), yields to A                                       |
|  y=3: resumed by C, checks termination (False), yields to A                                       |
|  y=4: resumed by C (exit), checks termination (All Terminated: TRUE), breaks loop, calls reap()   |
+---------------------------------------------------------------------------------------------------+
```

---

## 5. Walkthrough of Detailed Phases

### Phase 1: Iteration 1 Cycle (Switches 01 to 04)
1. **Switch 01 (0 $\rightarrow$ A)**: Bootstrap yields in loop $y=0$. `A` is dequeued. Bootstrap is appended to tail. Queue: `[B, C, 0]`. Worker A starts at `thread_entry_trampoline`, enters iteration 1, logs **Step 1 (TID 1, Iter 1)**, and calls `thread_yield()`.
2. **Switch 02 (A $\rightarrow$ B)**: `B` is dequeued. `A` is appended to tail. Queue: `[C, 0, A]`. Worker B starts at trampoline, enters iteration 1, logs **Step 2 (TID 2, Iter 1)**, and calls `thread_yield()`.
3. **Switch 03 (B $\rightarrow$ C)**: `C` is dequeued. `B` is appended to tail. Queue: `[0, A, B]`. Worker C starts at trampoline, enters iteration 1, logs **Step 3 (TID 3, Iter 1)**, and calls `thread_yield()`.
4. **Switch 04 (C $\rightarrow$ 0)**: Head of queue is TID 0! `0` is dequeued. `C` is appended to tail. Queue: `[A, B, C]`.
   - **Bootstrap Resumption #1**: Bootstrap resumes at `thread.c:581` on `kernel_stack`.
   - `g_current_thread = curr; curr->state = RUNNING;`
   - Loop $y=0$ ends, advances to $y=1$.
   - Evaluates `if (wA->state == TERMINATED && ...)` $\rightarrow$ **FALSE**.
   - Bootstrap immediately calls `thread_yield()` at line 891!

### Phase 2: Iteration 2 Cycle (Switches 05 to 08)
5. **Switch 05 (0 $\rightarrow$ A)**: `A` is dequeued. `0` appended. Queue: `[B, C, 0]`. Worker A resumes at `thread.c:581`, checks canary, logs **Step 4 (TID 1, Iter 2)**, yields.
6. **Switch 06 (A $\rightarrow$ B)**: `B` is dequeued. `A` appended. Queue: `[C, 0, A]`. Worker B resumes, checks canary, logs **Step 5 (TID 2, Iter 2)**, yields.
7. **Switch 07 (B $\rightarrow$ C)**: `C` is dequeued. `B` appended. Queue: `[0, A, B]`. Worker C resumes, checks canary, logs **Step 6 (TID 3, Iter 2)**, yields.
8. **Switch 08 (C $\rightarrow$ 0)**: `0` is dequeued. `C` appended. Queue: `[A, B, C]`.
   - **Bootstrap Resumption #2**: Bootstrap resumes, advances loop to $y=2$. Checks termination $\rightarrow$ **FALSE**. Calls `thread_yield()`.

### Phase 3: Iteration 3 Cycle (Switches 09 to 12)
9. **Switch 09 (0 $\rightarrow$ A)**: `A` dequeued. `0` appended. Queue: `[B, C, 0]`. Worker A resumes, checks canary, logs **Step 7 (TID 1, Iter 3)**, yields.
10. **Switch 10 (A $\rightarrow$ B)**: `B` dequeued. `A` appended. Queue: `[C, 0, A]`. Worker B resumes, checks canary, logs **Step 8 (TID 2, Iter 3)**, yields.
11. **Switch 11 (B $\rightarrow$ C)**: `C` dequeued. `B` appended. Queue: `[0, A, B]`. Worker C resumes, checks canary, logs **Step 9 (TID 3, Iter 3)**, yields.
12. **Switch 12 (C $\rightarrow$ 0)**: `0` dequeued. `C` appended. Queue: `[A, B, C]`.
    - **Bootstrap Resumption #3**: Bootstrap resumes, advances loop to $y=3$.
    - Workers have finished iteration 3, but have not yet executed `thread_exit()`.
    - Termination check evaluates **FALSE**.
    - Bootstrap calls `thread_yield()` to allow workers to exit!

### Phase 4: Termination & Cascade Exit (Switches 13 to 16)
13. **Switch 13 (0 $\rightarrow$ A)**: `A` dequeued. `0` appended. Queue: `[B, C, 0]`.
    - Worker A resumes at `thread.c:581`.
    - Worker A exits its iteration loop (`iter > 3`) and reaches line 842: `thread_exit(101)`.
    - Inside `thread_exit()`:
      - `A->state = THREAD_STATE_TERMINATED;`
      - `sched_remove(A);` unlinks A from queue.
      - `next = sched_dequeue();` $\rightarrow$ dequeues `B`.
      - Ready queue contains: `[C, 0]`.
      - `thread_switch_context(&A->rsp, B->rsp);` switches directly from terminating A to B!
14. **Switch 14 (A $\rightarrow$ B)**: Worker B resumes at `thread.c:581`.
    - Worker B exits loop and reaches `thread_exit(102)`.
    - `B->state = THREAD_STATE_TERMINATED;`
    - `sched_remove(B);` unlinks B.
    - `next = sched_dequeue();` $\rightarrow$ dequeues `C`.
    - Ready queue contains: `[0]`.
    - `thread_switch_context(&B->rsp, C->rsp);` switches directly from terminating B to C!
15. **Switch 15 (B $\rightarrow$ C)**: Worker C resumes at `thread.c:581`.
    - Worker C exits loop and reaches `thread_exit(103)`.
    - `C->state = THREAD_STATE_TERMINATED;`
    - `sched_remove(C);` unlinks C.
    - `next = sched_dequeue();` $\rightarrow$ dequeues `0` (Bootstrap).
    - Ready queue is now **EMPTY** (`count = 0`).
    - `thread_switch_context(&C->rsp, 0->rsp);` switches from terminating C to Bootstrap!
16. **Switch 16 (C $\rightarrow$ 0)**:
    - **Bootstrap Final Resumption**: Bootstrap resumes at `thread.c:581` on `kernel_stack`.
    - Loop advances to $y=4$.
    - Evaluates termination check:
      `wA->state == TERMINATED && wB->state == TERMINATED && wC->state == TERMINATED` $\rightarrow$ **TRUE!**
    - Loop breaks immediately.
    - Bootstrap calls `thread_reap_terminated()`, safely deallocating all 3 worker stacks via `kfree()`.

---

## 6. Audit Conclusion & Reconciliation Summary

1. **Mathematical & Architectural Harmony**:
   - The scheduler operates with complete symmetry: Bootstrap TID 0 is enqueued, dequeued, and scheduled using identical FIFO rules as any worker thread.
   - The observed sequence of 9 logged worker steps ($A1 \rightarrow B1 \rightarrow C1 \rightarrow \dots$) is the projected view of worker progress, completely compatible with the 16 full CPU context switches that coordinate both workers and the test harness supervisor.
2. **Safety Verified**:
   - At every resumption, `g_current_thread` and `THREAD_STATE_RUNNING` are maintained authoritatively.
   - Terminated worker stacks are never touched while executing; final control returns to Bootstrap, which cleanly reaps the 3 workers.
3. **Audit Complete**:
   - The trace reconciliation is verified and closed.
