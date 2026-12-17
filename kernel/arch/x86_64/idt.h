#ifndef GMU_KERNEL_IDT_H
#define GMU_KERNEL_IDT_H

#include <stdint.h>

#define IDT_MAX_DESCRIPTORS 256
#define IDT_GATE_INTERRUPT  0x8E   /* Present, Ring 0, 64-bit Interrupt Gate */
#define IDT_GATE_TRAP       0x8F   /* Present, Ring 0, 64-bit Trap Gate */

typedef struct {
    uint16_t isr_low;      /* Lower 16 bits of ISR function address */
    uint16_t selector;     /* Kernel CS selector (0x08) */
    uint8_t  ist;          /* Interrupt Stack Table offset (0 = normal stack) */
    uint8_t  type_attr;    /* Type and attributes (0x8E = Interrupt Gate) */
    uint16_t isr_mid;      /* Middle 16 bits of ISR function address */
    uint32_t isr_high;     /* Upper 32 bits of ISR function address */
    uint32_t reserved;     /* Reserved, must be zero */
} __attribute__((packed)) idt_entry_t;

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) idt_ptr_t;

void idt_set_gate(uint8_t vector, void *isr, uint8_t flags);
void idt_init(void);

#endif /* GMU_KERNEL_IDT_H */
