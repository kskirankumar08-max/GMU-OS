#include "pic.h"
#include "arch/x86_64/io.h"

#define ICW1_INIT 0x10
#define ICW1_ICW4 0x01
#define ICW4_8086 0x01

void pic_init(void)
{
    /* 1. Start initialization in cascade mode (ICW1) */
    outb(PIC1_CMD, ICW1_INIT | ICW1_ICW4);
    io_wait();
    outb(PIC2_CMD, ICW1_INIT | ICW1_ICW4);
    io_wait();

    /* 2. Vector remapping (ICW2)
     * Master PIC: IRQ0..IRQ7 -> 0x20..0x27 (vectors 32..39)
     * Slave PIC:  IRQ8..IRQ15 -> 0x28..0x2F (vectors 40..47)
     */
    outb(PIC1_DATA, 0x20);
    io_wait();
    outb(PIC2_DATA, 0x28);
    io_wait();

    /* 3. Cascade configuration (ICW3) */
    outb(PIC1_DATA, 4); /* Slave PIC connected to IRQ2 (0000 0100b) */
    io_wait();
    outb(PIC2_DATA, 2); /* Slave identity cascade line (0000 0010b) */
    io_wait();

    /* 4. Operation Mode (ICW4) */
    outb(PIC1_DATA, ICW4_8086);
    io_wait();
    outb(PIC2_DATA, ICW4_8086);
    io_wait();

    /* 5. Set interrupt masks:
     * Unmask ONLY IRQ0 (Timer, bit 0) and IRQ1 (Keyboard, bit 1) on Master.
     * Mask all other Master lines: 1111 1100b = 0xFC.
     * Mask all Slave lines: 1111 1111b = 0xFF.
     */
    outb(PIC1_DATA, 0xFC);
    outb(PIC2_DATA, 0xFF);
}

void pic_send_eoi(uint8_t irq)
{
    if (irq >= 8) {
        outb(PIC2_CMD, PIC_EOI);
    }
    outb(PIC1_CMD, PIC_EOI);
}

void pic_mask_irq(uint8_t irq)
{
    uint16_t port;
    uint8_t value;

    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        port = PIC2_DATA;
        irq -= 8;
    }
    value = inb(port) | (1 << irq);
    outb(port, value);
}

void pic_unmask_irq(uint8_t irq)
{
    uint16_t port;
    uint8_t value;

    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        port = PIC2_DATA;
        irq -= 8;
    }
    value = inb(port) & ~(1 << irq);
    outb(port, value);
}

void pic_disable(void)
{
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

uint16_t pic_get_isr(void)
{
    outb(PIC1_CMD, PIC_READ_ISR);
    outb(PIC2_CMD, PIC_READ_ISR);
    return (inb(PIC2_CMD) << 8) | inb(PIC1_CMD);
}

uint16_t pic_get_irr(void)
{
    outb(PIC1_CMD, PIC_READ_IRR);
    outb(PIC2_CMD, PIC_READ_IRR);
    return (inb(PIC2_CMD) << 8) | inb(PIC1_CMD);
}
