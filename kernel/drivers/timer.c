#include "timer.h"
#include "pic.h"
#include "arch/x86_64/io.h"
#include "sched/thread.h"

static volatile uint64_t g_timer_ticks = 0;

void timer_init(uint32_t frequency_hz)
{
    if (frequency_hz == 0) {
        frequency_hz = PIT_DEFAULT_HZ;
    }

    uint32_t divisor = (uint32_t)(PIT_BASE_FREQUENCY / frequency_hz);
    if (divisor > 65535) {
        divisor = 65535;
    }
    if (divisor < 1) {
        divisor = 1;
    }

    /* Command 0x36: Channel 0, Lobyle/Hibyte, Mode 3 (Square Wave), 16-bit binary */
    outb(PIT_COMMAND_PORT, 0x36);
    io_wait();

    outb(PIT_CHANNEL0_DATA, (uint8_t)(divisor & 0xFF));
    io_wait();
    outb(PIT_CHANNEL0_DATA, (uint8_t)((divisor >> 8) & 0xFF));
    io_wait();
}

void timer_irq_handler_frame(void *frame)
{
    g_timer_ticks++;

    /* Hook into Milestone 10.4 Preemption & Quantum Accounting */
    if (frame) {
        int preempted = sched_timer_tick(frame);
        if (preempted) {
            /* If preemption took place, sched_timer_tick acknowledged the PIC IRQ0
             * and restored the incoming thread, so this path is never reached. */
            return;
        }
    }

    /* Send EOI for IRQ0 if no preemption occurred */
    pic_send_eoi(0);
}

void timer_irq_handler(void)
{
    timer_irq_handler_frame(0);
}

uint64_t timer_get_ticks(void)
{
    return g_timer_ticks;
}

void timer_sleep_ticks(uint64_t ticks)
{
    uint64_t target = g_timer_ticks + ticks;
    while (g_timer_ticks < target) {
        __asm__ volatile ("hlt");
    }
}
