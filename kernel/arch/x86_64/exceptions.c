#include "exceptions.h"
#include "drivers/fb.h"

static const char *exception_names[32] = {
    "#DE: Divide by Zero",
    "#DB: Debug Exception",
    "NMI: Non-Maskable Interrupt",
    "#BP: Breakpoint",
    "#OF: Overflow",
    "#BR: BOUND Range Exceeded",
    "#UD: Invalid Opcode",
    "#NM: Device Not Available",
    "#DF: Double Fault",
    "Coprocessor Segment Overrun",
    "#TS: Invalid TSS",
    "#NP: Segment Not Present",
    "#SS: Stack-Segment Fault",
    "#GP: General Protection Fault",
    "#PF: Page Fault",
    "Reserved Exception 15",
    "#MF: x87 FPU Error",
    "#AC: Alignment Check",
    "#MC: Machine Check",
    "#XM: SIMD Floating-Point Exception",
    "#VE: Virtualization Exception",
    "#CP: Control Protection Exception",
    "Reserved Exception 22",
    "Reserved Exception 23",
    "Reserved Exception 24",
    "Reserved Exception 25",
    "Reserved Exception 26",
    "Reserved Exception 27",
    "Reserved Exception 28",
    "Reserved Exception 29",
    "#SX: Security Exception",
    "Reserved Exception 31"
};

static volatile int exception_test_mode = 0;
static volatile int last_exception_vector = -1;
static volatile uint64_t last_exception_rip = 0;
static volatile uint64_t last_exception_error = 0;

void exceptions_init(void)
{
    exception_test_mode = 0;
    last_exception_vector = -1;
    last_exception_rip = 0;
    last_exception_error = 0;
}

void exception_set_test_mode(int enabled)
{
    exception_test_mode = enabled;
}

int exception_get_last_vector(void)
{
    return last_exception_vector;
}

uint64_t exception_get_last_rip(void)
{
    return last_exception_rip;
}

uint64_t exception_get_last_error_code(void)
{
    return last_exception_error;
}

static void hex_to_str(uint64_t val, char *buf)
{
    const char hex_chars[] = "0123456789ABCDEF";
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 16; i++) {
        int shift = (15 - i) * 4;
        buf[2 + i] = hex_chars[(val >> shift) & 0x0F];
    }
    buf[18] = '\0';
}

static void draw_reg(uint32_t x, uint32_t y, const char *name, uint64_t val)
{
    char buf[32];
    hex_to_str(val, buf);
    fb_draw_string(x, y, name, COLOR_NEON_CYAN, 1);
    fb_draw_string(x + 64, y, buf, COLOR_PURE_WHITE, 1);
}

void c_exception_handler(interrupt_frame_t *frame)
{
    last_exception_vector = (int)frame->vector;
    last_exception_rip = frame->rip;
    last_exception_error = frame->error_code;

    /* If executing a controlled test case, resume after the faulting instruction */
    if (exception_test_mode) {
        if (frame->vector == 6) {
            /* #UD triggered by 'ud2' (2 bytes: 0x0F 0x0B) */
            frame->rip += 2;
            return;
        }
    }

    /* Fatal / Unhandled Exception Diagnostic Screen */
    fb_draw_rect(0, 0, 1280, 800, COLOR_VOID_BLACK);

    /* Top Red Alert Header */
    fb_draw_rect(0, 0, 1280, 28, 0x00800000);
    fb_draw_rect(0, 28, 1280, 2, 0x00FF0000);
    fb_draw_string(16, 8, "CRITICAL EXCEPTION: GMU OS 0.2 KERNEL HALTED", COLOR_PURE_WHITE, 1);

    /* Central Diagnostic Panel */
    uint32_t px = 32;
    uint32_t py = 48;
    uint32_t pw = 1280 - 64;
    uint32_t ph = 700;

    fb_draw_rect(px, py, pw, ph, COLOR_PANEL_BG);
    fb_draw_rect(px, py, pw, 2, 0x00FF0000);
    fb_draw_rect(px, py + ph - 2, pw, 2, 0x00FF0000);
    fb_draw_rect(px, py, 2, ph, 0x00FF0000);
    fb_draw_rect(px + pw - 2, py, 2, ph, 0x00FF0000);

    const char *ex_name = (frame->vector < 32) ? exception_names[frame->vector] : "Unknown Interrupt";
    fb_draw_string(px + 24, py + 20, ex_name, 0x00FF0050, 2);

    char hbuf[32];
    hex_to_str(frame->error_code, hbuf);
    fb_draw_string(px + 24, py + 56, "ERROR CODE:  ", COLOR_NEON_PINK, 1);
    fb_draw_string(px + 128, py + 56, hbuf, COLOR_PURE_WHITE, 1);

    hex_to_str(frame->rip, hbuf);
    fb_draw_string(px + 320, py + 56, "FAULT RIP:   ", COLOR_NEON_PINK, 1);
    fb_draw_string(px + 424, py + 56, hbuf, COLOR_NEON_YELLOW, 1);

    hex_to_str(frame->cs, hbuf);
    fb_draw_string(px + 620, py + 56, "CS SELECTOR: ", COLOR_NEON_PINK, 1);
    fb_draw_string(px + 724, py + 56, hbuf, COLOR_PURE_WHITE, 1);

    if (frame->vector == 14) {
        /* Page fault linear address in CR2 */
        hex_to_str(frame->cr2, hbuf);
        fb_draw_string(px + 24, py + 80, "CR2 (FAULT ADDR): ", 0x00FF5050, 1);
        fb_draw_string(px + 168, py + 80, hbuf, COLOR_NEON_YELLOW, 1);
    }

    fb_draw_rect(px + 24, py + 104, pw - 48, 1, COLOR_MUTED_CYAN);

    /* CPU Registers Dump */
    fb_draw_string(px + 24, py + 116, "CPU REGISTERS DUMP (x86-64 LONG MODE):", COLOR_NEON_CYAN, 1);

    uint32_t rx1 = px + 24;
    uint32_t rx2 = px + 280;
    uint32_t rx3 = px + 540;
    uint32_t rx4 = px + 800;
    uint32_t ry = py + 140;

    draw_reg(rx1, ry,      "RAX: ", frame->rax);
    draw_reg(rx1, ry + 24, "RBX: ", frame->rbx);
    draw_reg(rx1, ry + 48, "RCX: ", frame->rcx);
    draw_reg(rx1, ry + 72, "RDX: ", frame->rdx);

    draw_reg(rx2, ry,      "RSI: ", frame->rsi);
    draw_reg(rx2, ry + 24, "RDI: ", frame->rdi);
    draw_reg(rx2, ry + 48, "RBP: ", frame->rbp);
    draw_reg(rx2, ry + 72, "RSP: ", frame->rsp);

    draw_reg(rx3, ry,      "R8:  ", frame->r8);
    draw_reg(rx3, ry + 24, "R9:  ", frame->r9);
    draw_reg(rx3, ry + 48, "R10: ", frame->r10);
    draw_reg(rx3, ry + 72, "R11: ", frame->r11);

    draw_reg(rx4, ry,      "R12: ", frame->r12);
    draw_reg(rx4, ry + 24, "R13: ", frame->r13);
    draw_reg(rx4, ry + 48, "R14: ", frame->r14);
    draw_reg(rx4, ry + 72, "R15: ", frame->r15);

    draw_reg(rx1, ry + 104, "RFLAGS:", frame->rflags);
    draw_reg(rx2, ry + 104, "SS:    ", frame->ss);
    draw_reg(rx3, ry + 104, "VECTOR:", frame->vector);

    /* Bottom advisory banner */
    fb_draw_rect(px + 24, py + ph - 60, pw - 48, 36, COLOR_VOID_BLACK);
    fb_draw_rect(px + 24, py + ph - 60, pw - 48, 1, 0x00FF0000);
    fb_draw_rect(px + 24, py + ph - 25, pw - 48, 1, 0x00FF0000);
    fb_draw_string(px + 40, py + ph - 48, "SYSTEM EXECUTION HALTED. IDT EXCEPTION TRAP CAUGHT & DISPLAYED.", 0x00FF5050, 1);

    while (1) {
        __asm__ volatile ("cli; hlt");
    }
}
