#ifndef GMU_SHELL_HISTORY_H
#define GMU_SHELL_HISTORY_H

#include <stddef.h>

#define HISTORY_MAX_ENTRIES 32
#define HISTORY_ENTRY_LEN   128

void history_init(void);
void history_add(const char *cmd);
int  history_prev(char *out_buf, size_t max_len);
int  history_next(char *out_buf, size_t max_len);
void history_reset(void);
size_t history_get_count(void);

#endif /* GMU_SHELL_HISTORY_H */
