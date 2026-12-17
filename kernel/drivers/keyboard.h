#ifndef GMU_KERNEL_KEYBOARD_H
#define GMU_KERNEL_KEYBOARD_H

#include <stdint.h>

#define KBD_BUFFER_CAPACITY 128

/* Special Non-ASCII Virtual Keys */
#define KEY_UP       0x80
#define KEY_DOWN     0x81
#define KEY_LEFT     0x82
#define KEY_RIGHT    0x83
#define KEY_HOME     0x84
#define KEY_END      0x85
#define KEY_DELETE   0x86

typedef struct {
    uint8_t  buffer[KBD_BUFFER_CAPACITY];
    volatile uint16_t head;
    volatile uint16_t tail;
    volatile uint32_t overflow_count;
    volatile uint32_t key_press_count;
    volatile uint32_t key_release_count;
    volatile uint8_t  last_scancode;
    volatile uint8_t  shift_active;
    volatile uint8_t  caps_active;
} kbd_state_t;

void keyboard_init(void);
void keyboard_irq_handler(void);
int  kbd_has_char(void);
int  kbd_getchar(void);
const kbd_state_t *kbd_get_state(void);

#endif /* GMU_KERNEL_KEYBOARD_H */
