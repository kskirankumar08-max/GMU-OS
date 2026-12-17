#include "keyboard.h"
#include "pic.h"
#include "arch/x86_64/io.h"

#define KBD_DATA_PORT    0x60
#define KBD_STATUS_PORT  0x64
#define KBD_COMMAND_PORT 0x64

#define KBD_STATUS_OUT_BUF 0x01
#define KBD_STATUS_IN_BUF  0x02

#define KBD_CMD_ENABLE_P1   0xAE
#define KBD_CMD_READ_CONFIG  0x20
#define KBD_CMD_WRITE_CONFIG 0x60

static kbd_state_t kbd_state;
static int extended_code = 0;

/* US QWERTY Scan Code Set 1 Translation Tables */
static const char scancode_ascii_normal[128] = {
    0,   27,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0,   'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0,   '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0,   ' ', 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   '-', 0,   0,   0,   '+', 0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0
};

static const char scancode_ascii_shift[128] = {
    0,   27,  '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0,   'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0,   '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0,   ' ', 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   '-', 0,   0,   0,   '+', 0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0
};

static inline int kbd_wait_input_ready(void)
{
    for (uint32_t i = 0; i < 50000; i++) {
        if (!(inb(KBD_STATUS_PORT) & KBD_STATUS_IN_BUF)) return 1;
        io_wait();
    }
    return 0;
}

static inline int kbd_wait_output_ready(void)
{
    for (uint32_t i = 0; i < 50000; i++) {
        if (inb(KBD_STATUS_PORT) & KBD_STATUS_OUT_BUF) return 1;
        io_wait();
    }
    return 0;
}

void keyboard_init(void)
{
    kbd_state.head = 0;
    kbd_state.tail = 0;
    kbd_state.overflow_count = 0;
    kbd_state.key_press_count = 0;
    kbd_state.key_release_count = 0;
    kbd_state.last_scancode = 0;
    kbd_state.shift_active = 0;
    kbd_state.caps_active = 0;
    extended_code = 0;

    /* Flush existing data */
    while (inb(KBD_STATUS_PORT) & KBD_STATUS_OUT_BUF) {
        inb(KBD_DATA_PORT);
    }

    /* Enable first PS/2 port */
    if (kbd_wait_input_ready()) {
        outb(KBD_COMMAND_PORT, KBD_CMD_ENABLE_P1);
    }

    /* Enable IRQ1 in controller configuration byte */
    if (kbd_wait_input_ready()) {
        outb(KBD_COMMAND_PORT, KBD_CMD_READ_CONFIG);
        if (kbd_wait_output_ready()) {
            uint8_t config = inb(KBD_DATA_PORT);
            config |= 0x01; /* Enable Port 1 interrupt */
            if (kbd_wait_input_ready()) {
                outb(KBD_COMMAND_PORT, KBD_CMD_WRITE_CONFIG);
                if (kbd_wait_input_ready()) {
                    outb(KBD_DATA_PORT, config);
                }
            }
        }
    }
}

void keyboard_irq_handler(void)
{
    uint8_t scancode = inb(KBD_DATA_PORT);
    kbd_state.last_scancode = scancode;

    /* Extended scancode prefix (0xE0) */
    if (scancode == 0xE0) {
        extended_code = 1;
        pic_send_eoi(1);
        return;
    }

    /* Key Release (Bit 7 = 1) */
    if (scancode & 0x80) {
        uint8_t released_code = scancode & 0x7F;
        kbd_state.key_release_count++;

        if (!extended_code) {
            /* Left Shift release (0xAA) or Right Shift release (0xB6) */
            if (released_code == 0x2A || released_code == 0x36) {
                kbd_state.shift_active = 0;
            }
        }
        extended_code = 0;
        pic_send_eoi(1);
        return;
    }

    /* Key Press */
    kbd_state.key_press_count++;

    if (extended_code) {
        uint8_t special = 0;
        switch (scancode) {
            case 0x48: special = KEY_UP; break;
            case 0x50: special = KEY_DOWN; break;
            case 0x4B: special = KEY_LEFT; break;
            case 0x4D: special = KEY_RIGHT; break;
            case 0x47: special = KEY_HOME; break;
            case 0x4F: special = KEY_END; break;
            case 0x53: special = KEY_DELETE; break;
            default: break;
        }

        if (special != 0) {
            uint16_t next_head = (kbd_state.head + 1) % KBD_BUFFER_CAPACITY;
            if (next_head != kbd_state.tail) {
                kbd_state.buffer[kbd_state.head] = special;
                kbd_state.head = next_head;
            } else {
                kbd_state.overflow_count++;
            }
        }
        extended_code = 0;
        pic_send_eoi(1);
        return;
    }

    /* Shift press (0x2A = Left Shift, 0x36 = Right Shift) */
    if (scancode == 0x2A || scancode == 0x36) {
        kbd_state.shift_active = 1;
        pic_send_eoi(1);
        return;
    }

    /* Caps Lock press (0x3A) */
    if (scancode == 0x3A) {
        kbd_state.caps_active = !kbd_state.caps_active;
        pic_send_eoi(1);
        return;
    }

    /* Decode character */
    uint8_t c = 0;
    if (scancode < 128) {
        int use_shift = kbd_state.shift_active;
        char normal_c = scancode_ascii_normal[scancode];
        
        /* Apply Caps Lock for alphabetic characters */
        if (normal_c >= 'a' && normal_c <= 'z') {
            if (kbd_state.caps_active) {
                use_shift = !use_shift;
            }
        }

        c = use_shift ? (uint8_t)scancode_ascii_shift[scancode] : (uint8_t)normal_c;

        /* Fallback for non-extended keypad cursor keys */
        if (c == 0) {
            switch (scancode) {
                case 0x48: c = KEY_UP; break;
                case 0x50: c = KEY_DOWN; break;
                case 0x4B: c = KEY_LEFT; break;
                case 0x4D: c = KEY_RIGHT; break;
                case 0x47: c = KEY_HOME; break;
                case 0x4F: c = KEY_END; break;
                case 0x53: c = KEY_DELETE; break;
                default: break;
            }
        }
    }

    /* Enqueue to circular buffer if printable, control, or special navigation key */
    if (c != 0) {
        uint16_t next_head = (kbd_state.head + 1) % KBD_BUFFER_CAPACITY;
        if (next_head != kbd_state.tail) {
            kbd_state.buffer[kbd_state.head] = c;
            kbd_state.head = next_head;
        } else {
            kbd_state.overflow_count++;
        }
    }

    extended_code = 0;
    pic_send_eoi(1);
}

int kbd_has_char(void)
{
    return kbd_state.head != kbd_state.tail;
}

int kbd_getchar(void)
{
    if (kbd_state.head == kbd_state.tail) {
        return -1;
    }

    uint8_t c = kbd_state.buffer[kbd_state.tail];
    kbd_state.tail = (kbd_state.tail + 1) % KBD_BUFFER_CAPACITY;
    return (int)c;
}

const kbd_state_t *kbd_get_state(void)
{
    return &kbd_state;
}
