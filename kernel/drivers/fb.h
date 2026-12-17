#ifndef GMU_FB_H
#define GMU_FB_H

#include <stdint.h>
#include "../include/bootinfo.h"

/* Original Cyberpunk Neon Color Palette (32-bit ARGB) */
#define COLOR_VOID_BLACK     0x0005000A
#define COLOR_PANEL_BG       0x00100020
#define COLOR_NEON_CYAN      0x0000F0FF
#define COLOR_NEON_PINK      0x00FF007F
#define COLOR_NEON_LIME      0x0000FF50
#define COLOR_NEON_YELLOW    0x00FFE600
#define COLOR_PURE_WHITE     0x00FFFFFF
#define COLOR_MUTED_CYAN     0x00007880

/* Canonical CYBERDSK 0.1 Palette in 32-bit ARGB */
#define COLOR_CYBER_NAVY     0x00000B1E  /* Background Void */
#define COLOR_CYBER_PANEL    0x00091833  /* Dock and Header Panels */
#define COLOR_CYBER_DBLUE    0x00123E7C  /* Active Slot Interior */
#define COLOR_CYBER_LBLUE    0x001C61C2  /* Light Blue Accents */
#define COLOR_CYBER_VIOLET   0x00711C91  /* Border lines, mountain rim */
#define COLOR_CYBER_CYAN     0x000ABDC6  /* Cyan Text, Unselected Icons */
#define COLOR_CYBER_MAGENTA  0x00D300C4  /* Horizon & Grid Magenta */
#define COLOR_CYBER_PINK     0x00EA00D9  /* Active Hot Pink Focus */
#define COLOR_CYBER_WHITE    0x00D7D7D5  /* Soft White */
#define COLOR_CYBER_RED      0x00FF0000  /* Alert Red */
#define COLOR_CYBER_ORANGE   0x00F57800  /* Sunset Glow / Warning */
#define COLOR_CYBER_GREEN    0x0000FF00  /* Safe LED Green */
#define COLOR_CYBER_LIME     0x0005FFA1  /* Neon Lime Green */
#define COLOR_CYBER_YELLOW   0x00FFE600  /* Neon Yellow */
#define COLOR_CYBER_DARK_CYAN 0x00005577 /* Muted Cyan */
#define COLOR_CYBER_DARK_BLUE 0x00000B1E /* Deep Space Navy */

void fb_init(const gmu_framebuffer_t *fb);
uint32_t fb_get_width(void);
uint32_t fb_get_height(void);
uint32_t fb_get_pitch(void);

void fb_clear(uint32_t color);
void fb_draw_pixel(uint32_t x, uint32_t y, uint32_t color);
void fb_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
void fb_draw_rect_outline(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t thickness, uint32_t color);
void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color);
void fb_draw_char(uint32_t x, uint32_t y, char c, uint32_t color, uint32_t scale);
void fb_draw_char_cell(uint32_t x, uint32_t y, char c, uint32_t fg_color, uint32_t bg_color, uint32_t cell_h);
void fb_draw_string(uint32_t x, uint32_t y, const char *str, uint32_t color, uint32_t scale);

#endif /* GMU_FB_H */
