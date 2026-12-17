#include "line_editor.h"
#include "term.h"
#include "history.h"
#include "shell.h"
#include "drivers/keyboard.h"

static char line_buf[LINE_EDITOR_MAX_LEN];
static int  line_len = 0;
static int  line_cursor = 0;
static int  max_rendered = 0;

static int prompt_row = 0;
static int prompt_col = 0;

static void str_copy(char *dst, const char *src, size_t max_len)
{
    if (!dst || max_len == 0) return;
    size_t i = 0;
    if (src) {
        while (src[i] && i < max_len - 1) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static size_t str_len(const char *s)
{
    size_t len = 0;
    while (s && s[len]) len++;
    return len;
}

void line_editor_init(void)
{
    line_buf[0] = '\0';
    line_len = 0;
    line_cursor = 0;
    max_rendered = 0;
    prompt_row = 0;
    prompt_col = 0;
}

void line_editor_start_new_line(void)
{
    line_buf[0] = '\0';
    line_len = 0;
    line_cursor = 0;
    max_rendered = 0;

    /* Render Cyberpunk prompt */
    term_puts_color("gmu:", TERM_COLOR_PINK);
    term_puts_color("/> ", TERM_COLOR_CYAN);

    term_get_cursor(&prompt_row, &prompt_col);
    term_render_cursor(1);
}

void line_editor_redraw(void)
{
    term_set_cursor(prompt_row, prompt_col);

    /* Render current line content */
    for (int i = 0; i < line_len; i++) {
        term_putc(line_buf[i]);
    }

    /* Clear any leftover characters from previous longer content */
    if (line_len < max_rendered) {
        int diff = max_rendered - line_len;
        for (int i = 0; i < diff; i++) {
            term_putc(' ');
        }
    }
    max_rendered = line_len;

    /* Reposition cursor to current insertion point */
    term_set_cursor(prompt_row, prompt_col + line_cursor);
    term_render_cursor(1);
}

int line_editor_process_key(int key, char *out_cmd, size_t max_len)
{
    if (key < 0) return 0;

    /* Enter Key: finalize line */
    if (key == '\n' || key == '\r') {
        term_render_cursor(0);
        term_putc('\n');

        if (out_cmd && max_len > 0) {
            str_copy(out_cmd, line_buf, max_len);
        }

        history_reset();
        return 1; /* Command ready */
    }

    /* Backspace */
    if (key == '\b') {
        if (line_cursor > 0) {
            for (int i = line_cursor - 1; i < line_len - 1; i++) {
                line_buf[i] = line_buf[i + 1];
            }
            line_cursor--;
            line_len--;
            line_buf[line_len] = '\0';
            line_editor_redraw();
        }
        return 0;
    }

    /* Delete Key */
    if (key == KEY_DELETE) {
        if (line_cursor < line_len) {
            for (int i = line_cursor; i < line_len - 1; i++) {
                line_buf[i] = line_buf[i + 1];
            }
            line_len--;
            line_buf[line_len] = '\0';
            line_editor_redraw();
        }
        return 0;
    }

    /* Left Arrow */
    if (key == KEY_LEFT) {
        if (line_cursor > 0) {
            term_render_cursor(0);
            line_cursor--;
            term_set_cursor(prompt_row, prompt_col + line_cursor);
            term_render_cursor(1);
        }
        return 0;
    }

    /* Right Arrow */
    if (key == KEY_RIGHT) {
        if (line_cursor < line_len) {
            term_render_cursor(0);
            line_cursor++;
            term_set_cursor(prompt_row, prompt_col + line_cursor);
            term_render_cursor(1);
        }
        return 0;
    }

    /* Home Key */
    if (key == KEY_HOME) {
        term_render_cursor(0);
        line_cursor = 0;
        term_set_cursor(prompt_row, prompt_col);
        term_render_cursor(1);
        return 0;
    }

    /* End Key */
    if (key == KEY_END) {
        term_render_cursor(0);
        line_cursor = line_len;
        term_set_cursor(prompt_row, prompt_col + line_cursor);
        term_render_cursor(1);
        return 0;
    }

    /* Up Arrow: history previous */
    if (key == KEY_UP) {
        char hist_cmd[LINE_EDITOR_MAX_LEN];
        if (history_prev(hist_cmd, sizeof(hist_cmd))) {
            str_copy(line_buf, hist_cmd, sizeof(line_buf));
            line_len = (int)str_len(line_buf);
            line_cursor = line_len;
            line_editor_redraw();
        }
        return 0;
    }

    /* Down Arrow: history next */
    if (key == KEY_DOWN) {
        char hist_cmd[LINE_EDITOR_MAX_LEN];
        int ret = history_next(hist_cmd, sizeof(hist_cmd));
        if (ret == 1 || ret == 2) {
            str_copy(line_buf, hist_cmd, sizeof(line_buf));
            line_len = (int)str_len(line_buf);
            line_cursor = line_len;
            line_editor_redraw();
        }
        return 0;
    }

    /* Escape Key: if line is empty, request exit to desktop; otherwise clear line */
    if (key == 27) {
        if (line_len == 0) {
            shell_request_exit();
            return 0;
        } else {
            line_buf[0] = '\0';
            line_len = 0;
            line_cursor = 0;
            line_editor_redraw();
            return 0;
        }
    }

    /* Ctrl+C (0x03) or Ctrl+U (0x15): clear current line */
    if (key == 0x03 || key == 0x15) {
        line_buf[0] = '\0';
        line_len = 0;
        line_cursor = 0;
        line_editor_redraw();
        return 0;
    }

    /* Printable ASCII character insertion */
    if (key >= 32 && key <= 126) {
        /* Prevent buffer overflow and enforce single line constraint */
        if (line_len < LINE_EDITOR_MAX_LEN - 1 && (prompt_col + line_len + 1) < TERM_COLS) {
            for (int i = line_len; i > line_cursor; i--) {
                line_buf[i] = line_buf[i - 1];
            }
            line_buf[line_cursor] = (char)key;
            line_cursor++;
            line_len++;
            line_buf[line_len] = '\0';
            line_editor_redraw();
        }
        return 0;
    }

    return 0;
}

int line_editor_get_cursor_col(void)
{
    return prompt_col + line_cursor;
}

int line_editor_get_cursor_row(void)
{
    return prompt_row;
}
