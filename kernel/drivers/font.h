#ifndef GMU_FONT_H
#define GMU_FONT_H

#include <stdint.h>

/* Retrieve 8-byte bitmap glyph for standard ASCII (0..127) */
const uint8_t *font_get_glyph8(char c);

#endif /* GMU_FONT_H */
