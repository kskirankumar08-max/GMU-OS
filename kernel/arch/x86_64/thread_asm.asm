; ====================================================================
; GMU OS 0.2 -- 64-Bit Preemptive & Cooperative Context Switch
; Milestone 10.4: Unified Context Restoration (Cooperative + Interrupt)
; ====================================================================

bits 64
default rel

global thread_switch_context
global thread_switch_context_ex
global thread_restore_context
global thread_entry_trampoline
extern thread_exit

section .text

; --------------------------------------------------------------------
; void thread_switch_context(void **old_rsp, void *new_rsp);
; Backwards-compatible cooperative switch (defaults to COOPERATIVE restore)
; System V AMD64 ABI:
;   RDI = old_rsp (pointer to uint64_t where current RSP will be saved)
;   RSI = new_rsp (pointer to new thread's saved RSP)
; --------------------------------------------------------------------
thread_switch_context:
    mov edx, 1                  ; THREAD_CONTEXT_COOPERATIVE = 1
    ; Fall through to thread_switch_context_ex

; --------------------------------------------------------------------
; void thread_switch_context_ex(void **old_rsp, void *new_rsp, uint32_t new_context_type);
; System V AMD64 ABI:
;   RDI = old_rsp (pointer to uint64_t where current RSP will be saved)
;   RSI = new_rsp (pointer to new thread's saved RSP)
;   EDX = new_context_type (0 = INITIAL, 1 = COOPERATIVE, 2 = INTERRUPT)
;
; Saves the current thread's cooperative CPU context (callee-saved regs +
; RFLAGS + return RIP) onto its own stack, switches RSP to new_rsp,
; and restores the incoming thread's context using the appropriate ABI path.
; --------------------------------------------------------------------
thread_switch_context_ex:
    ; 1. Push RFLAGS and callee-saved registers to outgoing thread stack
    pushfq
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15

    ; 2. Save current stack pointer to *old_rsp
    mov [rdi], rsp

    ; 3. Switch stack pointer to new_rsp
    mov rsp, rsi

    ; 4. Restore new thread based on its context type
    cmp edx, 2                  ; THREAD_CONTEXT_INTERRUPT = 2
    je .restore_from_interrupt

.restore_from_cooperative:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    popfq
    ret

.restore_from_interrupt:
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    pop rdx
    pop rcx
    pop rax
    add rsp, 16                 ; Discard vector and dummy error code
    iretq

; --------------------------------------------------------------------
; void thread_restore_context(void *target_rsp, uint32_t context_type);
; System V AMD64 ABI:
;   RDI = target_rsp (pointer to target thread's saved RSP)
;   ESI = context_type (0 = INITIAL, 1 = COOPERATIVE, 2 = INTERRUPT)
;
; Switches RSP directly to target_rsp without saving any outgoing state.
; Used by the timer interrupt preemption path and thread_exit().
; --------------------------------------------------------------------
thread_restore_context:
    mov rsp, rdi
    cmp esi, 2                  ; THREAD_CONTEXT_INTERRUPT = 2
    je .restore_interrupt

.restore_cooperative:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    popfq
    ret

.restore_interrupt:
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    pop rdx
    pop rcx
    pop rax
    add rsp, 16                 ; Discard vector and dummy error code
    iretq

; --------------------------------------------------------------------
; Initial Thread Entry Trampoline
; Entered via 'ret' when a newly created thread context is first restored.
; Upon entry:
;   R12 = thread entry function pointer
;   R13 = thread argument pointer
; Stack is 16-byte aligned per System V ABI at function call boundary.
; --------------------------------------------------------------------
thread_entry_trampoline:
    ; Clear direction flag per System V AMD64 ABI
    cld

    ; First argument to thread entry function: entry(arg)
    mov rdi, r13
    call r12

    ; If entry function returns, pass return value in RAX to thread_exit(status)
    mov rdi, rax
    call thread_exit

    ; Safety halt if thread_exit somehow returns
.halt_loop:
    cli
    hlt
    jmp .halt_loop
