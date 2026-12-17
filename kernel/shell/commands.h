#ifndef GMU_SHELL_COMMANDS_H
#define GMU_SHELL_COMMANDS_H

typedef struct {
    const char *name;
    const char *description;
    const char *usage;
    int (*handler)(int argc, char **argv);
} shell_command_t;

void commands_init(void);
int  commands_dispatch(int argc, char **argv);
const shell_command_t *commands_get_table(int *out_count);

#endif /* GMU_SHELL_COMMANDS_H */
