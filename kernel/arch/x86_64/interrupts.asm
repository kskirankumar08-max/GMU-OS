; ====================================================================
; GMU OS 0.2 -- 64-Bit Exception and Interrupt Entry Stubs
; ====================================================================

bits 64
default rel

extern c_exception_handler
extern c_irq_handler

section .text

%macro ISR_NOERRCODE 1
global isr%1
isr%1:
    push qword 0                ; Dummy error code
    push qword %1               ; Exception vector
    jmp isr_common
%endmacro

%macro ISR_ERRCODE 1
global isr%1
isr%1:
    push qword %1               ; Exception vector (error code already pushed by CPU)
    jmp isr_common
%endmacro

; --- Exceptions 0 .. 31 ---
ISR_NOERRCODE 0     ; #DE Divide Error
ISR_NOERRCODE 1     ; #DB Debug
ISR_NOERRCODE 2     ; NMI
ISR_NOERRCODE 3     ; #BP Breakpoint
ISR_NOERRCODE 4     ; #OF Overflow
ISR_NOERRCODE 5     ; #BR BOUND Range Exceeded
ISR_NOERRCODE 6     ; #UD Invalid Opcode
ISR_NOERRCODE 7     ; #NM Device Not Available
ISR_ERRCODE   8     ; #DF Double Fault
ISR_NOERRCODE 9     ; Coprocessor Segment Overrun
ISR_ERRCODE   10    ; #TS Invalid TSS
ISR_ERRCODE   11    ; #NP Segment Not Present
ISR_ERRCODE   12    ; #SS Stack-Segment Fault
ISR_ERRCODE   13    ; #GP General Protection Fault
ISR_ERRCODE   14    ; #PF Page Fault
ISR_NOERRCODE 15    ; Reserved
ISR_NOERRCODE 16    ; #MF x87 FPU Error
ISR_ERRCODE   17    ; #AC Alignment Check
ISR_NOERRCODE 18    ; #MC Machine Check
ISR_NOERRCODE 19    ; #XM SIMD Floating-Point Exception
ISR_NOERRCODE 20    ; #VE Virtualization Exception
ISR_ERRCODE   21    ; #CP Control Protection Exception
ISR_NOERRCODE 22    ; Reserved
ISR_NOERRCODE 23    ; Reserved
ISR_NOERRCODE 24    ; Reserved
ISR_NOERRCODE 25    ; Reserved
ISR_NOERRCODE 26    ; Reserved
ISR_NOERRCODE 27    ; Reserved
ISR_NOERRCODE 28    ; Reserved
ISR_NOERRCODE 29    ; Reserved
ISR_ERRCODE   30    ; #SX Security Exception
ISR_NOERRCODE 31    ; Reserved

; --- Hardware IRQ Stubs 0 .. 15 (Vectors 32 .. 47) ---
%macro IRQ_STUB 2
global irq%1
irq%1:
    push qword 0                ; Dummy error code for stack uniformity
    push qword %2               ; Vector number (32 + %1)
    jmp irq_common
%endmacro

IRQ_STUB 0, 32      ; PIT Timer
IRQ_STUB 1, 33      ; PS/2 Keyboard
IRQ_STUB 2, 34      ; Cascade
IRQ_STUB 3, 35      ; COM2
IRQ_STUB 4, 36      ; COM1
IRQ_STUB 5, 37      ; LPT2
IRQ_STUB 6, 38      ; Floppy
IRQ_STUB 7, 39      ; LPT1 / Spurious Master
IRQ_STUB 8, 40      ; RTC
IRQ_STUB 9, 41      ; ACPI
IRQ_STUB 10, 42     ; Available
IRQ_STUB 11, 43     ; Available
IRQ_STUB 12, 44     ; PS/2 Mouse
IRQ_STUB 13, 45     ; FPU
IRQ_STUB 14, 46     ; Primary ATA
IRQ_STUB 15, 47     ; Secondary ATA / Spurious Slave

isr_common:
    ; Preserve all 64-bit general purpose registers
    push rax
    push rcx
    push rdx
    push rbx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; Read CR2 (page fault linear address)
    mov rax, cr2
    push rax

    ; First argument to c_exception_handler(interrupt_frame_t *frame) in RDI (System V AMD64 ABI)
    mov rdi, rsp

    ; Ensure direction flag is clear
    cld

    call c_exception_handler

    ; Restore registers
    pop rax                 ; Discard saved CR2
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

    ; Discard vector and error_code
    add rsp, 16

    iretq

irq_common:
    push rax
    push rcx
    push rdx
    push rbx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rdi, rsp            ; Pass frame pointer to c_irq_handler
    cld
    call c_irq_handler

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

    add rsp, 16             ; Discard vector and dummy error code
    iretq
