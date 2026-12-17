#ifndef GMU_SHELL_TERM_H
#define GMU_SHELL_TERM_H

#include <stdint.h>
#include <stddef.h>

#define TERM_COLS      140
#define TERM_ROWS      40
#define TERM_CELL_W    8
#define TERM_CELL_H    16
#define TERM_ORIGIN_X  64
#define TERM_ORIGIN_Y  84

/* Cyberpunk Palette Colors */
#define TERM_COLOR_BG       0x0005000A  /* Void Black */
#define TERM_COLOR_FG       0x00FFFFFF  /* Pure White */
#define TERM_COLOR_CYAN     0x0000F0FF  /* Neon Cyan */
#define TERM_COLOR_PINK     0x00FF007F  /* Neon Pink */
#define TERM_COLOR_LIME     0x0000FF50  /* Neon Lime */
#define TERM_COLOR_YELLOW   0x00FFE600  /* Neon Yellow */
#define TERM_COLOR_MUTED    0x00007880  /* Muted Cyan */

typedef struct {
    char c;
    uint32_t fg;
    uint32_t bg;
} term_cell_t;

void term_init(void);
void term_clear(void);
void term_putc(char c);
void term_puts(const char *str);
void term_puts_color(const char *str, uint32_t fg);
void term_set_color(uint32_t fg, uint32_t bg);
void term_get_color(uint32_t *fg, uint32_t *bg);
void term_get_cursor(int *row, int *col);
void term_set_cursor(int row, int col);
void term_scroll(void);
void term_render_cell(int row, int col);
void term_render_cursor(int visible);
void term_redraw_all(void);
void term_clear_line(int row);

void term_print_uint(uint64_t n);
void term_print_hex(uint64_t n);

#endif /* GMU_SHELL_TERM_H */
