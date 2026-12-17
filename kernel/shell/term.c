#include "term.h"
#include "drivers/fb.h"

static term_cell_t term_grid[TERM_ROWS][TERM_COLS];
static int term_cursor_row = 0;
static int term_cursor_col = 0;
static uint32_t term_current_fg = TERM_COLOR_FG;
static uint32_t term_current_bg = TERM_COLOR_BG;

void term_init(void)
{
    term_cursor_row = 0;
    term_cursor_col = 0;
    term_current_fg = TERM_COLOR_FG;
    term_current_bg = TERM_COLOR_BG;

    for (int r = 0; r < TERM_ROWS; r++) {
        for (int c = 0; c < TERM_COLS; c++) {
            term_grid[r][c].c = ' ';
            term_grid[r][c].fg = TERM_COLOR_FG;
            term_grid[r][c].bg = TERM_COLOR_BG;
        }
    }
}

void term_render_cell(int row, int col)
{
    if (row < 0 || row >= TERM_ROWS || col < 0 || col >= TERM_COLS) return;

    term_cell_t *cell = &term_grid[row][col];
    uint32_t px = TERM_ORIGIN_X + (uint32_t)col * TERM_CELL_W;
    uint32_t py = TERM_ORIGIN_Y + (uint32_t)row * TERM_CELL_H;

    fb_draw_char_cell(px, py, cell->c, cell->fg, cell->bg, TERM_CELL_H);
}

void term_redraw_all(void)
{
    for (int r = 0; r < TERM_ROWS; r++) {
        for (int c = 0; c < TERM_COLS; c++) {
            term_render_cell(r, c);
        }
    }
}

void term_clear(void)
{
    term_cursor_row = 0;
    term_cursor_col = 0;

    for (int r = 0; r < TERM_ROWS; r++) {
        for (int c = 0; c < TERM_COLS; c++) {
            term_grid[r][c].c = ' ';
            term_grid[r][c].fg = term_current_fg;
            term_grid[r][c].bg = term_current_bg;
        }
    }

    /* Redraw full terminal interior background */
    uint32_t term_w = TERM_COLS * TERM_CELL_W;
    uint32_t term_h = TERM_ROWS * TERM_CELL_H;
    fb_draw_rect(TERM_ORIGIN_X, TERM_ORIGIN_Y, term_w, term_h, term_current_bg);
}

void term_scroll(void)
{
    for (int r = 0; r < TERM_ROWS - 1; r++) {
        for (int c = 0; c < TERM_COLS; c++) {
            term_grid[r][c] = term_grid[r + 1][c];
        }
    }

    for (int c = 0; c < TERM_COLS; c++) {
        term_grid[TERM_ROWS - 1][c].c = ' ';
        term_grid[TERM_ROWS - 1][c].fg = term_current_fg;
        term_grid[TERM_ROWS - 1][c].bg = term_current_bg;
    }

    term_cursor_row = TERM_ROWS - 1;
    term_redraw_all();
}

void term_putc(char c)
{
    if (c == '\n') {
        term_cursor_col = 0;
        term_cursor_row++;
        if (term_cursor_row >= TERM_ROWS) {
            term_scroll();
        }
        return;
    }

    if (c == '\r') {
        term_cursor_col = 0;
        return;
    }

    if (c == '\b') {
        if (term_cursor_col > 0) {
            term_cursor_col--;
            term_grid[term_cursor_row][term_cursor_col].c = ' ';
            term_grid[term_cursor_row][term_cursor_col].fg = term_current_fg;
            term_grid[term_cursor_row][term_cursor_col].bg = term_current_bg;
            term_render_cell(term_cursor_row, term_cursor_col);
        }
        return;
    }

    if (c == '\t') {
        int next_tab = (term_cursor_col + 4) & ~3;
        while (term_cursor_col < next_tab && term_cursor_col < TERM_COLS) {
            term_putc(' ');
        }
        return;
    }

    if ((unsigned char)c >= 32 && (unsigned char)c <= 126) {
        if (term_cursor_col >= TERM_COLS) {
            term_cursor_col = 0;
            term_cursor_row++;
            if (term_cursor_row >= TERM_ROWS) {
                term_scroll();
            }
        }

        term_grid[term_cursor_row][term_cursor_col].c = c;
        term_grid[term_cursor_row][term_cursor_col].fg = term_current_fg;
        term_grid[term_cursor_row][term_cursor_col].bg = term_current_bg;
        term_render_cell(term_cursor_row, term_cursor_col);

        term_cursor_col++;
        if (term_cursor_col >= TERM_COLS) {
            term_cursor_col = 0;
            term_cursor_row++;
            if (term_cursor_row >= TERM_ROWS) {
                term_scroll();
            }
        }
    }
}

void term_puts(const char *str)
{
    if (!str) return;
    while (*str) {
        term_putc(*str++);
    }
}

void term_puts_color(const char *str, uint32_t fg)
{
    uint32_t old_fg = term_current_fg;
    term_current_fg = fg;
    term_puts(str);
    term_current_fg = old_fg;
}

void term_set_color(uint32_t fg, uint32_t bg)
{
    term_current_fg = fg;
    term_current_bg = bg;
}

void term_get_color(uint32_t *fg, uint32_t *bg)
{
    if (fg) *fg = term_current_fg;
    if (bg) *bg = term_current_bg;
}

void term_get_cursor(int *row, int *col)
{
    if (row) *row = term_cursor_row;
    if (col) *col = term_cursor_col;
}

void term_set_cursor(int row, int col)
{
    if (row >= 0 && row < TERM_ROWS) term_cursor_row = row;
    if (col >= 0 && col < TERM_COLS) term_cursor_col = col;
}

void term_render_cursor(int visible)
{
    if (term_cursor_row < 0 || term_cursor_row >= TERM_ROWS ||
        term_cursor_col < 0 || term_cursor_col >= TERM_COLS) return;

    term_cell_t *cell = &term_grid[term_cursor_row][term_cursor_col];
    uint32_t px = TERM_ORIGIN_X + (uint32_t)term_cursor_col * TERM_CELL_W;
    uint32_t py = TERM_ORIGIN_Y + (uint32_t)term_cursor_row * TERM_CELL_H;

    fb_draw_char_cell(px, py, cell->c, cell->fg, cell->bg, TERM_CELL_H);
    if (visible) {
        /* Vibrant glowing neon cursor underline */
        fb_draw_rect(px, py + TERM_CELL_H - 3, TERM_CELL_W, 3, TERM_COLOR_LIME);
    }
}

void term_clear_line(int row)
{
    if (row < 0 || row >= TERM_ROWS) return;
    for (int c = 0; c < TERM_COLS; c++) {
        term_grid[row][c].c = ' ';
        term_grid[row][c].fg = term_current_fg;
        term_grid[row][c].bg = term_current_bg;
        term_render_cell(row, c);
    }
}

void term_print_uint(uint64_t n)
{
    char tmp[32];
    int i = 0;
    if (n == 0) {
        term_putc('0');
        return;
    }
    while (n > 0) {
        tmp[i++] = '0' + (n % 10);
        n /= 10;
    }
    while (i > 0) {
        term_putc(tmp[--i]);
    }
}

void term_print_hex(uint64_t n)
{
    const char hex_chars[] = "0123456789ABCDEF";
    term_puts("0x");
    for (int i = 0; i < 16; i++) {
        int shift = (15 - i) * 4;
        term_putc(hex_chars[(n >> shift) & 0x0F]);
    }
}
