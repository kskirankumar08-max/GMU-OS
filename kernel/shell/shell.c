#include "shell.h"
#include "term.h"
#include "history.h"
#include "line_editor.h"
#include "parser.h"
#include "commands.h"
#include "drivers/fb.h"
#include "drivers/keyboard.h"
#include "drivers/timer.h"

static const gmu_boot_info_t *g_boot_info = 0;
static uint64_t last_ticks = 0;
static int last_blink = -1;
static volatile int g_shell_exit_requested = 0;

int shell_wants_exit(void)
{
    return g_shell_exit_requested;
}

void shell_request_exit(void)
{
    g_shell_exit_requested = 1;
}

void shell_clear_exit(void)
{
    g_shell_exit_requested = 0;
}

static void uint_to_dec(uint64_t n, char *buf)
{
    char tmp[32];
    int i = 0;
    if (n == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    while (n > 0) {
        tmp[i++] = '0' + (n % 10);
        n /= 10;
    }
    int j = 0;
    while (i > 0) {
        buf[j++] = tmp[--i];
    }
    buf[j] = '\0';
}

void shell_init(const gmu_boot_info_t *boot_info)
{
    g_boot_info = boot_info;
    g_shell_exit_requested = 0;

    /* 1. Initialize Subsystems */
    term_init();
    history_init();
    line_editor_init();
    commands_init();

    /* 2. Render Outer Cyberpunk Interface Frame */
    fb_clear(COLOR_VOID_BLACK);

    /* Top Telemetry Header Bar */
    fb_draw_rect(0, 0, boot_info->fb.width, 24, COLOR_PANEL_BG);
    fb_draw_rect(0, 24, boot_info->fb.width, 2, COLOR_NEON_CYAN);
    fb_draw_string(16, 6, "GMU OS 0.2 // CYBERPUNK INTERACTIVE TERMINAL", COLOR_NEON_CYAN, 1);
    fb_draw_string(boot_info->fb.width - 240, 6, "[ESC / 'desktop' TO EXIT]", COLOR_NEON_LIME, 1);

    /* Left Neon Pink Accent Line */
    fb_draw_rect(0, 26, 6, boot_info->fb.height - 26, COLOR_NEON_PINK);

    /* Central Terminal Card Panel */
    uint32_t panel_x = 48;
    uint32_t panel_y = 48;
    uint32_t panel_w = boot_info->fb.width - 96;
    uint32_t panel_h = 724;

    fb_draw_rect(panel_x, panel_y, panel_w, panel_h, COLOR_PANEL_BG);
    fb_draw_rect(panel_x, panel_y, panel_w, 2, COLOR_NEON_CYAN);
    fb_draw_rect(panel_x, panel_y + panel_h - 2, panel_w, 2, COLOR_NEON_PINK);
    fb_draw_rect(panel_x, panel_y, 2, panel_h, COLOR_NEON_CYAN);
    fb_draw_rect(panel_x + panel_w - 2, panel_y, 2, panel_h, COLOR_NEON_PINK);

    /* Inner Card Header */
    fb_draw_string(panel_x + 16, panel_y + 10, "TERMINAL CONSOLE // SYSTEM SHELL v0.2", COLOR_NEON_CYAN, 1);
    fb_draw_rect(panel_x + 16, panel_y + 26, panel_w - 32, 1, COLOR_MUTED_CYAN);

    /* 3. Initialize Terminal Grid and Background */
    term_clear();

    /* 4. Display Welcome Cyberpunk Banner */
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 -- CYBERPUNK EDITION (x86-64)\n", TERM_COLOR_CYAN);
    term_puts_color("  Interactive Terminal Shell // Hardware IRQs, PIT 100Hz & PS/2 Active\n", TERM_COLOR_PINK);
    term_puts_color("  Type 'help' for commands, or 'desktop' (or press ESC) to return to CYBERDSK.\n", TERM_COLOR_LIME);
    term_puts_color("================================================================================\n\n", TERM_COLOR_CYAN);

    /* 5. Start First Command Prompt */
    line_editor_start_new_line();
}

void shell_step(void)
{
    /* 1. Process Pending Keyboard Input */
    while (kbd_has_char()) {
        int key = kbd_getchar();
        if (key < 0) break;

        char cmd_buf[LINE_EDITOR_MAX_LEN];
        int ready = line_editor_process_key(key, cmd_buf, sizeof(cmd_buf));

        if (ready) {
            /* Finalize and execute command */
            if (cmd_buf[0] != '\0') {
                history_add(cmd_buf);

                char *argv[PARSER_MAX_ARGS];
                int argc = parser_split(cmd_buf, PARSER_MAX_ARGS, argv);

                if (argc > 0) {
                    commands_dispatch(argc, argv);
                }
            }

            /* Start next prompt line */
            line_editor_start_new_line();
        }
    }

    /* 2. Cursor Blinking */
    uint64_t current_ticks = timer_get_ticks();
    int blink = (int)((current_ticks / 35) % 2);
    if (blink != last_blink) {
        last_blink = blink;
        term_render_cursor(blink);
    }

    /* 3. Live Card Header Telemetry Updates */
    if (current_ticks != last_ticks && g_boot_info) {
        last_ticks = current_ticks;

        uint32_t panel_x = 48;
        uint32_t panel_y = 48;
        uint32_t panel_w = g_boot_info->fb.width - 96;

        char tbuf[32];
        uint_to_dec(current_ticks, tbuf);

        char tstr[64];
        int tp = 0;
        const char *p1 = "PIT: ";
        for (int k = 0; p1[k]; k++) tstr[tp++] = p1[k];
        for (int k = 0; tbuf[k]; k++) tstr[tp++] = tbuf[k];
        const char *p2 = " ticks";
        for (int k = 0; p2[k]; k++) tstr[tp++] = p2[k];
        tstr[tp] = '\0';

        fb_draw_rect(panel_x + panel_w - 230, panel_y + 10, 210, 14, COLOR_PANEL_BG);
        fb_draw_string(panel_x + panel_w - 230, panel_y + 10, tstr, COLOR_NEON_YELLOW, 1);
    }
}
