; ====================================================================
; GMU OS 0.2 -- 64-Bit x86-64 Kernel Entry Point
; ====================================================================

bits 64
default rel

global _start
global kernel_stack
global kernel_stack_top
extern kernel_main

section .text.entry
_start:
    ; Disable interrupts immediately
    cli

    ; Check if RDI or RCX holds boot_info pointer with valid magic (0x474D5536344F5332)
    mov rbx, rdi
    test rbx, rbx
    jz .check_rcx
    mov rax, [rbx]
    mov rdx, 0x474D5536344F5332
    cmp rax, rdx
    je .have_info

.check_rcx:
    mov rbx, rcx
    test rbx, rbx
    jz .fallback
    mov rax, [rbx]
    mov rdx, 0x474D5536344F5332
    cmp rax, rdx
    je .have_info

.fallback:
    ; If magic didn't match, pick whichever is non-zero
    mov rbx, rdi
    test rbx, rbx
    jnz .have_info
    mov rbx, rcx

.have_info:
    ; Set up dedicated 64-bit kernel stack (64 KiB)
    lea rsp, [kernel_stack_top]
    and rsp, -16                    ; Ensure 16-byte stack alignment per x86-64 ABI

    ; Clear direction flag
    cld

    ; Call 64-bit C kernel_main(gmu_boot_info_t *boot_info)
    mov rdi, rbx                    ; Arg 1 in RDI (System V ABI)
    mov rcx, rbx                    ; Arg 1 in RCX (MS ABI compatibility)
    call kernel_main

.halt:
    cli
    hlt
    jmp .halt

section .bss
align 16
kernel_stack:
    resb 65536                      ; 64 KiB kernel stack
kernel_stack_top:
