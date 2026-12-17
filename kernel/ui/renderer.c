#include "renderer.h"
#include "drivers/fb.h"

void ui_draw_icon16(uint32_t x, uint32_t y, const uint16_t *bitmap, uint32_t color, uint32_t scale)
{
    if (!bitmap) return;
    if (scale == 0) scale = 1;

    for (uint32_t row = 0; row < 16; row++) {
        uint16_t bits = bitmap[row];
        for (uint32_t col = 0; col < 16; col++) {
            if (bits & (0x8000 >> col)) {
                if (scale == 1) {
                    fb_draw_pixel(x + col, y + row, color);
                } else {
                    fb_draw_rect(x + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }
    }
}

void ui_draw_gradient_v(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t c_top, uint32_t c_bottom)
{
    if (w == 0 || h == 0) return;

    int r0 = (c_top >> 16) & 0xFF;
    int g0 = (c_top >> 8)  & 0xFF;
    int b0 = c_top         & 0xFF;

    int r1 = (c_bottom >> 16) & 0xFF;
    int g1 = (c_bottom >> 8)  & 0xFF;
    int b1 = c_bottom         & 0xFF;

    for (uint32_t row = 0; row < h; row++) {
        int r = r0 + ((r1 - r0) * (int)row) / (int)h;
        int g = g0 + ((g1 - g0) * (int)row) / (int)h;
        int b = b0 + ((b1 - b0) * (int)row) / (int)h;

        if (r < 0) r = 0; else if (r > 255) r = 255;
        if (g < 0) g = 0; else if (g > 255) g = 255;
        if (b < 0) b = 0; else if (b > 255) b = 255;

        uint32_t col = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        fb_draw_rect(x, y + row, w, 1, col);
    }
}

void ui_draw_synthwave_sun(uint32_t cx, uint32_t cy, uint32_t radius, uint32_t horizon_y)
{
    if (radius == 0) return;

    uint32_t r2 = radius * radius;
    uint32_t slit_start = cy - (radius * 4) / 10;

    for (int dy = -(int)radius; dy <= 0; dy++) {
        uint32_t py = (uint32_t)((int)cy + dy);
        if (py >= horizon_y) break;

        uint32_t dy2 = (uint32_t)(dy * dy);
        if (dy2 > r2) continue;

        /* Calculate half-width at this dy using integer sqrt */
        uint32_t target = r2 - dy2;
        uint32_t hw = 0;
        while ((hw + 1) * (hw + 1) <= target) {
            hw++;
        }

        /* Slit calculation in lower half of sun */
        if (py >= slit_start) {
            uint32_t slit_offset = py - slit_start;
            /* Periodically blank out slits (slits become wider towards horizon) */
            uint32_t period = 14;
            uint32_t phase = slit_offset % period;
            uint32_t slit_width = 3 + (slit_offset / 18);
            if (phase < slit_width) {
                continue; /* Skip row to create retro slit */
            }
        }

        /* Sun vertical gradient: Yellow at top -> Orange -> Hot Pink at bottom */
        int progress = (int)((py - (cy - radius)) * 255 / radius);
        if (progress < 0) progress = 0;
        if (progress > 255) progress = 255;

        int r = 255;
        int g = 230 - (progress * 180 / 255);
        int b = (progress * 140 / 255);

        uint32_t color = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        if (cx >= hw) {
            fb_draw_rect(cx - hw, py, hw * 2, 1, color);
        } else {
            fb_draw_rect(0, py, cx + hw, 1, color);
        }
    }
}

void ui_draw_synthwave_mountains(uint32_t width, uint32_t horizon_y)
{
    /* Mountain peak control points scaled from original 320x200 (scale factor 4x) */
    static const struct { int x; int h; } pts[] = {
        { 0,    80 },
        { 120, 136 },
        { 220,  72 },
        { 360, 184 },
        { 480,  88 },
        { 600, 120 },
        { 720,  64 },
        { 820,  32 },
        { 1048, 32 },
        { 1160, 136 },
        { 1280, 64 }
    };
    const int num_pts = sizeof(pts) / sizeof(pts[0]);

    for (int i = 0; i < num_pts - 1; i++) {
        int x0 = pts[i].x;
        int h0 = pts[i].h;
        int x1 = pts[i + 1].x;
        int h1 = pts[i + 1].h;

        int span = x1 - x0;
        if (span <= 0) continue;

        for (int x = x0; x < x1 && x >= 0 && (uint32_t)x < width; x++) {
            int t = x - x0;
            int mh = h0 + ((h1 - h0) * t) / span;
            if (mh <= 0 || (int)horizon_y <= mh) continue;

            uint32_t ridge_y = (uint32_t)((int)horizon_y - mh);

            /* Violet rim light on ridge peak */
            fb_draw_pixel((uint32_t)x, ridge_y, COLOR_CYBER_VIOLET);
            fb_draw_pixel((uint32_t)x, ridge_y + 1, COLOR_CYBER_LBLUE);

            /* Body of mountain with subtle horizontal contour stripes */
            for (uint32_t y = ridge_y + 2; y < horizon_y; y++) {
                uint32_t col = ((y % 16) == 0) ? COLOR_CYBER_DBLUE : COLOR_CYBER_PANEL;
                fb_draw_pixel((uint32_t)x, y, col);
            }
        }
    }
}

void ui_draw_synthwave_grid(uint32_t width, uint32_t horizon_y, uint32_t bottom_y, int pulse_idx)
{
    /* 1. Ground base fill */
    uint32_t ground_h = bottom_y - horizon_y;
    fb_draw_rect(0, horizon_y, width, ground_h, COLOR_CYBER_NAVY);

    /* 2. Horizontal perspective lines (spaced exponentially towards viewer) */
    uint32_t grid_rows[] = {
        horizon_y + 8,
        horizon_y + 20,
        horizon_y + 40,
        horizon_y + 70,
        horizon_y + 115,
        horizon_y + 180,
        horizon_y + 265
    };
    int num_rows = sizeof(grid_rows) / sizeof(grid_rows[0]);

    for (int i = 0; i < num_rows; i++) {
        uint32_t gy = grid_rows[i];
        if (gy >= bottom_y) continue;

        uint32_t line_color = COLOR_CYBER_VIOLET;
        if (i == pulse_idx % num_rows) {
            line_color = COLOR_NEON_CYAN; /* Bright pulse sweep line */
        } else if (i == (pulse_idx + num_rows - 1) % num_rows) {
            line_color = COLOR_NEON_PINK; /* Trailing glow pulse */
        }

        uint32_t thickness = (i >= 4) ? 2 : 1;
        fb_draw_rect(0, gy, width, thickness, line_color);
    }

    /* 3. Radial perspective lines fanning to vanishing point */
    int cx = (int)width / 2;
    int cy = (int)horizon_y;

    /* Vanishing lines extending from horizon vanishing point to bottom edge */
    int bottom_x_offsets[] = {
        -500, -300, -100, 100, 300, 500, 700, 900, 1100, 1300, 1500, 1780
    };
    int num_vlines = sizeof(bottom_x_offsets) / sizeof(bottom_x_offsets[0]);

    for (int i = 0; i < num_vlines; i++) {
        fb_draw_line(cx, cy, bottom_x_offsets[i], (int)bottom_y, COLOR_CYBER_VIOLET);
    }

    /* 4. Glowing Neon Horizon Multi-line */
    fb_draw_rect(0, horizon_y - 2, width, 1, COLOR_CYBER_PINK);
    fb_draw_rect(0, horizon_y - 1, width, 1, COLOR_CYBER_WHITE);
    fb_draw_rect(0, horizon_y,     width, 1, COLOR_CYBER_PINK);
    fb_draw_rect(0, horizon_y + 1, width, 1, COLOR_CYBER_VIOLET);
}

void ui_draw_stars(uint32_t min_x, uint32_t max_x, uint32_t min_y, uint32_t max_y, int count, int twinkle_phase)
{
    /* Deterministic LCG pseudo-random stars */
    uint32_t seed = 0x1337BEEF;
    uint32_t span_x = max_x - min_x;
    uint32_t span_y = max_y - min_y;

    if (span_x == 0 || span_y == 0) return;

    for (int i = 0; i < count; i++) {
        seed = seed * 1664525ULL + 1013904223ULL;
        uint32_t sx = min_x + (seed % span_x);

        seed = seed * 1664525ULL + 1013904223ULL;
        uint32_t sy = min_y + (seed % span_y);

        /* Alternate twinkle between dim and bright white */
        uint32_t col = ((i + twinkle_phase) % 2 == 0) ? COLOR_CYBER_WHITE : COLOR_MUTED_CYAN;
        fb_draw_pixel(sx, sy, col);
    }
}
