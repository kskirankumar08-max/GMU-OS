#ifndef GMU_FONT_H
#define GMU_FONT_H

#include <efi.h>
#include "gmu_graphics.h"

EFI_STATUS GMU_FontDrawChar(
    UINTN x,
    UINTN y,
    CHAR8 character,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color,
    UINTN scale
);

EFI_STATUS GMU_FontDrawText(
    UINTN x,
    UINTN y,
    const CHAR8 *text,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color,
    UINTN scale
);

UINTN GMU_FontTextWidth(
    const CHAR8 *text,
    UINTN scale
);

#endif