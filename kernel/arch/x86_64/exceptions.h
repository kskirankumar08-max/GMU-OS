#ifndef GMU_KERNEL_EXCEPTIONS_H
#define GMU_KERNEL_EXCEPTIONS_H

#include <stdint.h>

typedef struct {
    uint64_t cr2;
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rbp;
    uint64_t rbx;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rax;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} __attribute__((packed)) interrupt_frame_t;

void exceptions_init(void);
void c_exception_handler(interrupt_frame_t *frame);

/* Controlled exception test hooks */
void exception_set_test_mode(int enabled);
int exception_get_last_vector(void);
uint64_t exception_get_last_rip(void);
uint64_t exception_get_last_error_code(void);

#endif /* GMU_KERNEL_EXCEPTIONS_H */
