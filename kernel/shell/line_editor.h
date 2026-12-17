#ifndef GMU_SHELL_LINE_EDITOR_H
#define GMU_SHELL_LINE_EDITOR_H

#include <stddef.h>

#define LINE_EDITOR_MAX_LEN 128

void line_editor_init(void);
void line_editor_start_new_line(void);
int  line_editor_process_key(int key, char *out_cmd, size_t max_len);
void line_editor_redraw(void);
int  line_editor_get_cursor_col(void);
int  line_editor_get_cursor_row(void);

#endif /* GMU_SHELL_LINE_EDITOR_H */
