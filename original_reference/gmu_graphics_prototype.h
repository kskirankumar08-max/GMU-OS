#ifndef GMU_GRAPHICS_H
#define GMU_GRAPHICS_H

#include <efi.h>

EFI_STATUS GMU_GraphicsInit(void);

void GMU_ClearScreen(EFI_GRAPHICS_OUTPUT_BLT_PIXEL color);

EFI_STATUS GMU_DrawRect(
    UINTN x,
    UINTN y,
    UINTN width,
    UINTN height,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color
);

EFI_STATUS GMU_DrawPixel(
    UINTN x,
    UINTN y,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color
);

UINTN GMU_GetScreenWidth(void);
UINTN GMU_GetScreenHeight(void);

#endif