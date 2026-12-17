#include "fb.h"
#include "font.h"

static volatile uint32_t *fb_ptr = 0;
static uint32_t fb_width = 0;
static uint32_t fb_height = 0;
static uint32_t fb_pitch = 0;
static gmu_pixel_format_t fb_format = GMU_PIXEL_BGR;

static inline uint32_t fb_translate_color(uint32_t c)
{
    if (fb_format == GMU_PIXEL_RGB) {
        /* Swap Red and Blue channels: 0x00RRGGBB -> 0x00BBGGRR */
        return (c & 0xFF00FF00) | ((c & 0x00FF0000) >> 16) | ((c & 0x000000FF) << 16);
    }
    return c;
}

void fb_init(const gmu_framebuffer_t *fb)
{
    if (!fb) return;
    fb_ptr    = (volatile uint32_t *)fb->fb_base;
    fb_width  = fb->width;
    fb_height = fb->height;
    fb_pitch  = fb->pitch;
    fb_format = fb->format;
}

uint32_t fb_get_width(void)  { return fb_width; }
uint32_t fb_get_height(void) { return fb_height; }
uint32_t fb_get_pitch(void)  { return fb_pitch; }

void fb_clear(uint32_t color)
{
    if (!fb_ptr) return;
    color = fb_translate_color(color);
    for (uint32_t y = 0; y < fb_height; y++) {
        for (uint32_t x = 0; x < fb_width; x++) {
            fb_ptr[y * fb_pitch + x] = color;
        }
    }
}

void fb_draw_pixel(uint32_t x, uint32_t y, uint32_t color)
{
    if (!fb_ptr || x >= fb_width || y >= fb_height) return;
    fb_ptr[y * fb_pitch + x] = fb_translate_color(color);
}

void fb_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    if (!fb_ptr) return;
    if (x >= fb_width || y >= fb_height || w == 0 || h == 0) return;
    if (w > fb_width - x) w = fb_width - x;
    if (h > fb_height - y) h = fb_height - y;

    color = fb_translate_color(color);
    for (uint32_t cy = y; cy < y + h; cy++) {
        for (uint32_t cx = x; cx < x + w; cx++) {
            fb_ptr[cy * fb_pitch + cx] = color;
        }
    }
}

void fb_draw_rect_outline(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t thickness, uint32_t color)
{
    if (w == 0 || h == 0 || thickness == 0) return;
    if (thickness * 2 >= w || thickness * 2 >= h) {
        fb_draw_rect(x, y, w, h, color);
        return;
    }
    fb_draw_rect(x, y, w, thickness, color);
    fb_draw_rect(x, y + h - thickness, w, thickness, color);
    fb_draw_rect(x, y, thickness, h, color);
    fb_draw_rect(x + w - thickness, y, thickness, h, color);
}

void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color)
{
    if (!fb_ptr) return;
    color = fb_translate_color(color);
    int dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    int dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    while (1) {
        if (x0 >= 0 && (uint32_t)x0 < fb_width && y0 >= 0 && (uint32_t)y0 < fb_height) {
            fb_ptr[(uint32_t)y0 * fb_pitch + (uint32_t)x0] = color;
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void fb_draw_char(uint32_t x, uint32_t y, char c, uint32_t color, uint32_t scale)
{
    if (!fb_ptr) return;
    const uint8_t *glyph = font_get_glyph8(c);

    for (uint32_t row = 0; row < 8; row++) {
        uint8_t bits = glyph[row];
        for (uint32_t col = 0; col < 8; col++) {
            if (bits & (0x80 >> col)) {
                if (scale == 1) {
                    uint32_t px = x + col;
                    uint32_t py = y + row;
                    if (px < fb_width && py < fb_height) {
                        fb_ptr[py * fb_pitch + px] = color;
                    }
                } else {
                    fb_draw_rect(x + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }
    }
}

void fb_draw_char_cell(uint32_t x, uint32_t y, char c, uint32_t fg_color, uint32_t bg_color, uint32_t cell_h)
{
    if (!fb_ptr) return;
    if (x + 8 > fb_width || y + cell_h > fb_height) return;

    fg_color = fb_translate_color(fg_color);
    bg_color = fb_translate_color(bg_color);

    const uint8_t *glyph = font_get_glyph8(c);

    for (uint32_t row = 0; row < cell_h; row++) {
        uint8_t bits = (row < 8) ? glyph[row] : 0;
        uint32_t py = y + row;
        volatile uint32_t *line_ptr = &fb_ptr[py * fb_pitch + x];
        for (uint32_t col = 0; col < 8; col++) {
            line_ptr[col] = (bits & (0x80 >> col)) ? fg_color : bg_color;
        }
    }
}

void fb_draw_string(uint32_t x, uint32_t y, const char *str, uint32_t color, uint32_t scale)
{
    if (!fb_ptr || !str) return;
    if (scale == 0) scale = 1;

    uint32_t cur_x = x;
    uint32_t cur_y = y;

    while (*str) {
        if (*str == '\n') {
            cur_x = x;
            cur_y += 8 * scale + 4;
            if (cur_y >= fb_height) break;
        } else {
            if (cur_x < fb_width && cur_y < fb_height) {
                fb_draw_char(cur_x, cur_y, *str, color, scale);
            }
            cur_x += 8 * scale;
        }
        str++;
    }
}
