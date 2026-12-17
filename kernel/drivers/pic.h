#ifndef GMU_KERNEL_PIC_H
#define GMU_KERNEL_PIC_H

#include <stdint.h>

#define PIC1_CMD    0x20
#define PIC1_DATA   0x21
#define PIC2_CMD    0xA0
#define PIC2_DATA   0xA1

#define PIC_EOI     0x20

#define PIC_READ_IRR 0x0A
#define PIC_READ_ISR 0x0B

void pic_init(void);
void pic_send_eoi(uint8_t irq);
void pic_mask_irq(uint8_t irq);
void pic_unmask_irq(uint8_t irq);
void pic_disable(void);
uint16_t pic_get_isr(void);
uint16_t pic_get_irr(void);

#endif /* GMU_KERNEL_PIC_H */
