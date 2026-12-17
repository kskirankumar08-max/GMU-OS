#ifndef GMU_UI_DESKTOP_H
#define GMU_UI_DESKTOP_H

#include <stdint.h>
#include "include/bootinfo.h"

void desktop_init(const gmu_boot_info_t *boot_info);
void desktop_redraw_all(void);
void desktop_step(void);

#endif /* GMU_UI_DESKTOP_H */
