
#include <efi.h>
#include "gmu_font.h"

/*
 * GMU OS - 5x7 Bitmap Font
 * Each character uses 5 columns and 7 rows.
 * Bit 4 is the leftmost pixel.
 */

static const UINT8 Font5x7[][7] = {
    /* 0-9 */
    {14,17,19,21,25,17,14}, /* 0 */
    {4,12,4,4,4,4,14},       /* 1 */
    {14,17,1,2,4,8,31},      /* 2 */
    {30,1,1,14,1,1,30},      /* 3 */
    {2,6,10,18,31,2,2},      /* 4 */
    {31,16,16,30,1,1,30},    /* 5 */
    {14,16,16,30,17,17,14},  /* 6 */
    {31,1,2,4,8,8,8},        /* 7 */
    {14,17,17,14,17,17,14},  /* 8 */
    {14,17,17,15,1,1,14},    /* 9 */

    /* A-Z */
    {14,17,17,31,17,17,17},  /* A */
    {30,17,17,30,17,17,30},  /* B */
    {14,17,16,16,16,17,14},  /* C */
    {30,17,17,17,17,17,30},  /* D */
    {31,16,16,30,16,16,31},  /* E */
    {31,16,16,30,16,16,16},  /* F */
    {14,17,16,23,17,17,15},  /* G */
    {17,17,17,31,17,17,17},  /* H */
    {14,4,4,4,4,4,14},       /* I */
    {7,2,2,2,2,18,12},       /* J */
    {17,18,20,24,20,18,17},  /* K */
    {16,16,16,16,16,16,31},  /* L */
    {17,27,21,21,17,17,17},  /* M */
    {17,25,21,19,17,17,17},  /* N */
    {14,17,17,17,17,17,14},  /* O */
    {30,17,17,30,16,16,16},  /* P */
    {14,17,17,17,21,18,13},  /* Q */
    {30,17,17,30,20,18,17},  /* R */
    {15,16,16,14,1,1,30},    /* S */
    {31,4,4,4,4,4,4},        /* T */
    {17,17,17,17,17,17,14},  /* U */
    {17,17,17,17,17,10,4},   /* V */
    {17,17,17,21,21,21,10},  /* W */
    {17,17,10,4,10,17,17},   /* X */
    {17,17,10,4,4,4,4},      /* Y */
    {31,1,2,4,8,16,31}       /* Z */
};

static const UINT8 SpaceGlyph[7] = {0,0,0,0,0,0,0};
static const UINT8 DashGlyph[7]  = {0,0,0,31,0,0,0};
static const UINT8 DotGlyph[7]   = {0,0,0,0,0,12,12};
static const UINT8 ColonGlyph[7] = {0,12,12,0,12,12,0};
static const UINT8 SlashGlyph[7] = {1,2,2,4,8,8,16};

static const UINT8 *GMU_GetGlyph(CHAR8 c)
{
    if (c >= '0' && c <= '9')
        return Font5x7[c - '0'];

    if (c >= 'A' && c <= 'Z')
        return Font5x7[10 + c - 'A'];

    if (c >= 'a' && c <= 'z')
        return Font5x7[10 + c - 'a'];

    switch (c)
    {
        case ' ': return SpaceGlyph;
        case '-': return DashGlyph;
        case '.': return DotGlyph;
        case ':': return ColonGlyph;
        case '/': return SlashGlyph;
        default:  return SpaceGlyph;
    }
}

EFI_STATUS GMU_FontDrawChar(
    UINTN x,
    UINTN y,
    CHAR8 character,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color,
    UINTN scale
)
{
    if (scale == 0)
        return EFI_INVALID_PARAMETER;

    const UINT8 *glyph = GMU_GetGlyph(character);

    for (UINTN row = 0; row < 7; row++)
    {
        for (UINTN col = 0; col < 5; col++)
        {
            if (glyph[row] & (1U << (4 - col)))
            {
                EFI_STATUS status = GMU_DrawRect(
                    x + col * scale,
                    y + row * scale,
                    scale,
                    scale,
                    color
                );

                if (EFI_ERROR(status))
                    return status;
            }
        }
    }

    return EFI_SUCCESS;
}

EFI_STATUS GMU_FontDrawText(
    UINTN x,
    UINTN y,
    const CHAR8 *text,
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL color,
    UINTN scale
)
{
    if (text == NULL || scale == 0)
        return EFI_INVALID_PARAMETER;

    UINTN cursor = x;

    while (*text != '\0')
    {
        if (*text == '\n')
        {
            cursor = x;
            y += 9 * scale;
            text++;
            continue;
        }

        EFI_STATUS status = GMU_FontDrawChar(
            cursor, y, *text, color, scale
        );

        if (EFI_ERROR(status))
            return status;

        cursor += 6 * scale;
        text++;
    }

    return EFI_SUCCESS;
}

UINTN GMU_FontTextWidth(const CHAR8 *text, UINTN scale)
{
    if (text == NULL || scale == 0)
        return 0;

    UINTN length = 0;

    while (text[length] != '\0')
        length++;

    if (length == 0)
        return 0;

    return (length * 6 - 1) * scale;
}
