
#include <efi.h>
#include <efilib.h>
#include "gmu_graphics.h"
#include "gmu_font.h"

EFI_STATUS EFIAPI efi_main(
    EFI_HANDLE ImageHandle,
    EFI_SYSTEM_TABLE *SystemTable
)
{
    EFI_STATUS Status;

    InitializeLib(ImageHandle, SystemTable);

    Status = GMU_GraphicsInit();

    if (EFI_ERROR(Status))
    {
        Print(L"GMU OS: Graphics initialization failed.\r\n");

        while (1)
        {
            uefi_call_wrapper(
                SystemTable->BootServices->Stall,
                1,
                1000000
            );
        }
    }

    /* Cyberfunk colour palette */
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL black =
        {0, 0, 0, 0};

    EFI_GRAPHICS_OUTPUT_BLT_PIXEL cyan =
        {255, 255, 0, 0};

    EFI_GRAPHICS_OUTPUT_BLT_PIXEL magenta =
        {255, 0, 255, 0};

    EFI_GRAPHICS_OUTPUT_BLT_PIXEL white =
        {255, 255, 255, 0};

    EFI_GRAPHICS_OUTPUT_BLT_PIXEL purple =
        {128, 40, 20, 0};

    EFI_GRAPHICS_OUTPUT_BLT_PIXEL lime =
        {0, 255, 80, 0};

    UINTN width = GMU_GetScreenWidth();
    UINTN height = GMU_GetScreenHeight();

    /* Clear display */
    GMU_ClearScreen(black);

    /* Top navigation bar */
    GMU_DrawRect(0, 0, width, 12, cyan);

    /* Neon sidebar */
    GMU_DrawRect(
        0, 12, 12, height - 12, magenta
    );

    /* Main interface panel */
    GMU_DrawRect(
        width / 5,
        height / 4,
        width * 3 / 5,
        height / 2,
        purple
    );

    /* Decorative accent bars */
    GMU_DrawRect(
        width / 5 + 20,
        height / 4 + 20,
        width / 3,
        5,
        cyan
    );

    GMU_DrawRect(
        width / 5 + 20,
        height / 4 + 40,
        width / 4,
        5,
        magenta
    );

    GMU_DrawRect(
        width / 5 + 20,
        height / 4 + 60,
        width / 5,
        5,
        white
    );
    /* Font diagnostic: draw one large letter A */
GMU_FontDrawChar(
    100, 100,
    (CHAR8)'A',
    white,
    4
);

    /* Custom bitmap font rendering */
    GMU_FontDrawText(
        40, 30,
        (const CHAR8 *)"GMU OS",
        cyan, 3
    );

    GMU_FontDrawText(
        width / 5 + 20,
        height / 4 + 90,
        (const CHAR8 *)"CYBERFUNK EDITION",
        white, 2
    );

    GMU_FontDrawText(
        width / 5 + 20,
        height / 4 + 120,
        (const CHAR8 *)"SYSTEM ONLINE",
        lime, 2
    );

    GMU_FontDrawText(
        width / 5 + 20,
        height / 4 + 155,
        (const CHAR8 *)"GRAPHICS ENGINE ACTIVE",
        cyan, 1
    );

    /* Keep UEFI application running */
    while (1)
    {
        uefi_call_wrapper(
            SystemTable->BootServices->Stall,
            1,
            1000000
        );
    }

    return EFI_SUCCESS;
}
