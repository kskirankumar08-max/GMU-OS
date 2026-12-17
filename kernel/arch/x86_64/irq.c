#include "irq.h"
#include "idt.h"
#include "drivers/pic.h"
#include "drivers/timer.h"
#include "drivers/keyboard.h"

extern void irq0(void);
extern void irq1(void);
extern void irq2(void);
extern void irq3(void);
extern void irq4(void);
extern void irq5(void);
extern void irq6(void);
extern void irq7(void);
extern void irq8(void);
extern void irq9(void);
extern void irq10(void);
extern void irq11(void);
extern void irq12(void);
extern void irq13(void);
extern void irq14(void);
extern void irq15(void);

void irq_init(void)
{
    void *irq_table[16] = {
        irq0, irq1, irq2,  irq3,  irq4,  irq5,  irq6,  irq7,
        irq8, irq9, irq10, irq11, irq12, irq13, irq14, irq15
    };

    /* Register IRQ vectors 32 .. 47 (0x20 .. 0x2F) in IDT */
    for (int i = 0; i < 16; i++) {
        idt_set_gate((uint8_t)(32 + i), irq_table[i], IDT_GATE_INTERRUPT);
    }
}

void c_irq_handler(irq_frame_t *frame)
{
    uint8_t irq = (uint8_t)(frame->vector - 32);

    if (irq == 0) {
        timer_irq_handler_frame(frame);
    } else if (irq == 1) {
        keyboard_irq_handler();
    } else if (irq == 7) {
        /* Master spurious interrupt handling */
        if (!(pic_get_isr() & (1 << 7))) {
            return; /* Spurious: do not send EOI */
        }
        pic_send_eoi(7);
    } else if (irq == 15) {
        /* Slave spurious interrupt handling */
        if (!(pic_get_isr() & (1 << 15))) {
            pic_send_eoi(2); /* Send EOI only to master cascade */
            return;
        }
        pic_send_eoi(15);
    } else {
        /* Other hardware IRQ */
        pic_send_eoi(irq);
    }
}
