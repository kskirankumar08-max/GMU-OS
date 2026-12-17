#ifndef GMU_GOP_H
#define GMU_GOP_H

#include <efi.h>
#include <efilib.h>
#include "bootinfo.h"

EFI_STATUS GMU_InitGOP(gmu_framebuffer_t *fb_out);
void GMU_DrawTestPattern(gmu_framebuffer_t *fb);

#endif /* GMU_GOP_H */
