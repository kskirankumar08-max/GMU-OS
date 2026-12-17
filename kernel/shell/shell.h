#ifndef GMU_SHELL_H
#define GMU_SHELL_H

#include "include/bootinfo.h"

void shell_init(const gmu_boot_info_t *boot_info);
void shell_step(void);
int  shell_wants_exit(void);
void shell_request_exit(void);
void shell_clear_exit(void);

#endif /* GMU_SHELL_H */
