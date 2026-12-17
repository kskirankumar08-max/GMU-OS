#include "history.h"

static char history_table[HISTORY_MAX_ENTRIES][HISTORY_ENTRY_LEN];
static int  history_count = 0;
static int  history_browse_idx = 0;

static int str_eq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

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

void history_init(void)
{
    history_count = 0;
    history_browse_idx = 0;
    for (int i = 0; i < HISTORY_MAX_ENTRIES; i++) {
        history_table[i][0] = '\0';
    }
}

void history_add(const char *cmd)
{
    if (!cmd) return;
    
    /* Skip whitespace-only or empty commands */
    const char *p = cmd;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0') return;

    /* Do not store duplicate of the most recent command */
    if (history_count > 0) {
        if (str_eq(cmd, history_table[history_count - 1])) {
            history_browse_idx = history_count;
            return;
        }
    }

    /* Shift older entries if full */
    if (history_count >= HISTORY_MAX_ENTRIES) {
        for (int i = 0; i < HISTORY_MAX_ENTRIES - 1; i++) {
            str_copy(history_table[i], history_table[i + 1], HISTORY_ENTRY_LEN);
        }
        str_copy(history_table[HISTORY_MAX_ENTRIES - 1], cmd, HISTORY_ENTRY_LEN);
        history_count = HISTORY_MAX_ENTRIES;
    } else {
        str_copy(history_table[history_count], cmd, HISTORY_ENTRY_LEN);
        history_count++;
    }

    history_browse_idx = history_count;
}

int history_prev(char *out_buf, size_t max_len)
{
    if (!out_buf || max_len == 0 || history_count == 0) return 0;

    if (history_browse_idx > 0) {
        history_browse_idx--;
    } else {
        history_browse_idx = 0;
    }

    str_copy(out_buf, history_table[history_browse_idx], max_len);
    return 1;
}

int history_next(char *out_buf, size_t max_len)
{
    if (!out_buf || max_len == 0 || history_count == 0) return 0;

    if (history_browse_idx < history_count - 1) {
        history_browse_idx++;
        str_copy(out_buf, history_table[history_browse_idx], max_len);
        return 1;
    } else if (history_browse_idx == history_count - 1) {
        history_browse_idx = history_count;
        out_buf[0] = '\0';
        return 2; /* Returned to blank line */
    }

    return 0;
}

void history_reset(void)
{
    history_browse_idx = history_count;
}

size_t history_get_count(void)
{
    return (size_t)history_count;
}
