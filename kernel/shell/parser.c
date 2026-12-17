#include "parser.h"

int parser_split(char *cmd_line, int max_args, char *argv[])
{
    if (!cmd_line || max_args <= 0 || !argv) return 0;

    int argc = 0;
    char *p = cmd_line;

    while (*p && argc < max_args) {
        /* Skip leading whitespace */
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            p++;
        }
        if (*p == '\0') break;

        char quote = 0;
        if (*p == '"' || *p == '\'') {
            quote = *p;
            p++;
        }

        argv[argc++] = p;

        if (quote) {
            /* Scan until matching quote or end of string */
            while (*p && *p != quote) {
                p++;
            }
            if (*p == quote) {
                *p = '\0';
                p++;
            }
        } else {
            /* Scan until whitespace or end of string */
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
                p++;
            }
            if (*p) {
                *p = '\0';
                p++;
            }
        }
    }

    return argc;
}
