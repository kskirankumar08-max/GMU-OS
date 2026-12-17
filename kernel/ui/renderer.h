#ifndef GMU_UI_RENDERER_H
#define GMU_UI_RENDERER_H

#include <stdint.h>

void ui_draw_icon16(uint32_t x, uint32_t y, const uint16_t *bitmap, uint32_t color, uint32_t scale);
void ui_draw_gradient_v(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t c_top, uint32_t c_bottom);
void ui_draw_synthwave_sun(uint32_t cx, uint32_t cy, uint32_t radius, uint32_t horizon_y);
void ui_draw_synthwave_mountains(uint32_t width, uint32_t horizon_y);
void ui_draw_synthwave_grid(uint32_t width, uint32_t horizon_y, uint32_t bottom_y, int pulse_idx);
void ui_draw_stars(uint32_t min_x, uint32_t max_x, uint32_t min_y, uint32_t max_y, int count, int twinkle_phase);

#endif /* GMU_UI_RENDERER_H */
