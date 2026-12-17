#ifndef GMU_KERNEL_TIMER_H
#define GMU_KERNEL_TIMER_H

#include <stdint.h>

#define PIT_CHANNEL0_DATA 0x40
#define PIT_COMMAND_PORT  0x43
#define PIT_BASE_FREQUENCY 1193182ULL
#define PIT_DEFAULT_HZ    100

void timer_init(uint32_t frequency_hz);
void timer_irq_handler(void);
void timer_irq_handler_frame(void *frame);
uint64_t timer_get_ticks(void);
void timer_sleep_ticks(uint64_t ticks);

#endif /* GMU_KERNEL_TIMER_H */
