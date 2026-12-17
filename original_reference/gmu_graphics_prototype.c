#include <efi.h>
#include <efilib.h>
#include "gmu_graphics.h"

#define EFI_GOP_GUID \
    { 0x9042a9de, 0x23dc, 0x4a38, \
      { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a } }

static EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = NULL;
static UINTN ScreenWidth = 0;
static UINTN ScreenHeight = 0;

EFI_STATUS GMU_GraphicsInit(void)
{
    EFI_STATUS Status;
    EFI_GUID GopGuid = EFI_GOP_GUID;

    Status = LibLocateProtocol(&GopGuid, (VOID **)&Gop);

    if (EFI_ERROR(Status) || Gop == NULL)
        return EFI_UNSUPPORTED;

    ScreenWidth = Gop->Mode->Info->HorizontalResolution;
    ScreenHeight = Gop->Mode->Info->VerticalResolution;

    return EFI_SUCCESS;
}

void GMU_ClearScreen(EFI_GRAPHICS_OUTPUT_BLT_PIXEL color)
{
    if (Gop == NULL)
        return;

    uefi_call_wrapper(
        Gop->Blt, 10,
        Gop, &color,
        EfiBltVideoFill,
        0, 0, 0, 0,
        ScreenWidth, ScreenHeight, 0
    );
}

EFI_STATUS GMU_DrawRect(
    UINTN x, UINTN y,
    UINTN width, UINTN height,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color
)
{
    if (Gop == NULL)
        return EFI_NOT_READY;

    if (x >= ScreenWidth || y >= ScreenHeight)
        return EFI_INVALID_PARAMETER;

    if (width > ScreenWidth - x)
        width = ScreenWidth - x;

    if (height > ScreenHeight - y)
        height = ScreenHeight - y;

    if (width == 0 || height == 0)
        return EFI_INVALID_PARAMETER;

    return uefi_call_wrapper(
        Gop->Blt, 10,
        Gop, &color,
        EfiBltVideoFill,
        0, 0, x, y,
        width, height, 0
    );
}

EFI_STATUS GMU_DrawPixel(
    UINTN x, UINTN y,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color
)
{
    return GMU_DrawRect(x, y, 1, 1, color);
}

UINTN GMU_GetScreenWidth(void)
{
    return ScreenWidth;
}

UINTN GMU_GetScreenHeight(void)
{
    return ScreenHeight;
}