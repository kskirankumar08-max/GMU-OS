#ifndef GMU_SHELL_PARSER_H
#define GMU_SHELL_PARSER_H

#define PARSER_MAX_ARGS 16

int parser_split(char *cmd_line, int max_args, char *argv[]);

#endif /* GMU_SHELL_PARSER_H */
