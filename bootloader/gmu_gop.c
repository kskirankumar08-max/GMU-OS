#include <efi.h>
#include <efilib.h>
#include "gmu_gop.h"

static EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = NULL;

EFI_STATUS GMU_InitGOP(gmu_framebuffer_t *fb_out)
{
    EFI_STATUS Status;
    EFI_GUID GopGuid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;

    Status = LibLocateProtocol(&GopGuid, (VOID **)&Gop);
    if (EFI_ERROR(Status) || Gop == NULL) {
        return Status;
    }

    /* Extract geometry and 64-bit framebuffer address */
    fb_out->fb_base = (uint64_t)Gop->Mode->FrameBufferBase;
    fb_out->fb_size = (uint64_t)Gop->Mode->FrameBufferSize;
    fb_out->width   = (uint32_t)Gop->Mode->Info->HorizontalResolution;
    fb_out->height  = (uint32_t)Gop->Mode->Info->VerticalResolution;
    fb_out->pitch   = (uint32_t)Gop->Mode->Info->PixelsPerScanLine;

    switch (Gop->Mode->Info->PixelFormat) {
        case PixelRedGreenBlueReserved8BitPerColor:
            fb_out->format = GMU_PIXEL_RGB;
            break;
        case PixelBlueGreenRedReserved8BitPerColor:
            fb_out->format = GMU_PIXEL_BGR;
            break;
        default:
            fb_out->format = GMU_PIXEL_BITMASK;
            break;
    }

    return EFI_SUCCESS;
}

void GMU_DrawTestPattern(gmu_framebuffer_t *fb)
{
    uint32_t *pixels = (uint32_t *)(UINTN)fb->fb_base;
    uint32_t w = fb->width;
    uint32_t h = fb->height;
    uint32_t p = fb->pitch;

    /* Fill background with Cyberpunk Dark Purple (0x100020) */
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            pixels[y * p + x] = 0x00100020;
        }
    }

    /* Top Navigation bar: Neon Cyan (0x00F0FF) */
    for (uint32_t y = 0; y < 14; y++) {
        for (uint32_t x = 0; x < w; x++) {
            pixels[y * p + x] = 0x0000F0FF;
        }
    }

    /* Accent neon pink left border (0xFF007F) */
    for (uint32_t y = 14; y < h; y++) {
        for (uint32_t x = 0; x < 12; x++) {
            pixels[y * p + x] = 0x00FF007F;
        }
    }
}
