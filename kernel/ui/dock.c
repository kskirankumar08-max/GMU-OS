#include "dock.h"
#include "icons.h"
#include "renderer.h"
#include "drivers/fb.h"

static const dock_item_t g_dock_items[DOCK_SLOT_COUNT] = {
    {0, "TERMINAL", "[1]", "Interactive Cyberpunk CLI Shell",    g_icon_terminal},
    {1, "GMU INFO", "[2]", "64-Bit Architecture Telemetry",       g_icon_control},
    {2, "FILE MGR", "[3]", "UEFI Volume & Storage Explorer",      g_icon_sentinel},
    {3, "MONITOR",  "[4]", "CoreWatch Real-Time System Telemetry", g_icon_corewatch},
    {4, "PONG",     "[5]", "Trace Neon Arcade Minigame",          g_icon_trace},
    {5, "EDITOR",   "[6]", "ResQ Cyberpunk Code Editor Preview",  g_icon_resq},
    {6, "REBOOT",   "[7]", "Hardware System Reset & Power Off",   g_icon_power}
};

static int g_selected_slot = 0;

#define DOCK_X         18
#define DOCK_Y_START   40
#define DOCK_WIDTH     80
#define DOCK_SLOT_H    68
#define DOCK_SLOT_STEP 80

void dock_init(void)
{
    g_selected_slot = 0;
}

int dock_get_selected(void)
{
    return g_selected_slot;
}

const dock_item_t *dock_get_item(int idx)
{
    if (idx < 0 || idx >= DOCK_SLOT_COUNT) {
        return 0;
    }
    return &g_dock_items[idx];
}

void dock_set_selected(int idx)
{
    if (idx >= 0 && idx < DOCK_SLOT_COUNT) {
        g_selected_slot = idx;
        dock_draw();
    }
}

void dock_select_next(void)
{
    g_selected_slot = (g_selected_slot + 1) % DOCK_SLOT_COUNT;
    dock_draw();
}

void dock_select_prev(void)
{
    g_selected_slot = (g_selected_slot + DOCK_SLOT_COUNT - 1) % DOCK_SLOT_COUNT;
    dock_draw();
}

void dock_draw(void)
{
    for (int i = 0; i < DOCK_SLOT_COUNT; i++) {
        uint32_t slot_x = DOCK_X;
        uint32_t slot_y = DOCK_Y_START + (uint32_t)(i * DOCK_SLOT_STEP);
        uint32_t slot_w = DOCK_WIDTH;
        uint32_t slot_h = DOCK_SLOT_H;

        int is_sel = (i == g_selected_slot);

        if (is_sel) {
            /* Selected card: deep purple background, glowing pink border */
            fb_draw_rect(slot_x, slot_y, slot_w, slot_h, 0xFF24003E);
            fb_draw_rect_outline(slot_x, slot_y, slot_w, slot_h, 2, COLOR_CYBER_PINK);

            /* Right selection accent tab */
            fb_draw_rect(slot_x + slot_w, slot_y + 14, 4, slot_h - 28, COLOR_CYBER_CYAN);

            /* Render 16x16 icon scaled 2x (32x32) */
            ui_draw_icon16(slot_x + 24, slot_y + 10, g_dock_items[i].icon, COLOR_CYBER_WHITE, 2);

            /* Slot shortcut indicator below icon */
            fb_draw_string(slot_x + 28, slot_y + 48, g_dock_items[i].shortcut, COLOR_CYBER_YELLOW, 1);
        } else {
            /* Unselected card: dark navy background, subtle border */
            fb_draw_rect(slot_x, slot_y, slot_w, slot_h, 0xFF080D1A);
            fb_draw_rect_outline(slot_x, slot_y, slot_w, slot_h, 1, 0xFF182838);

            /* Clear right tab area if previously selected */
            fb_draw_rect(slot_x + slot_w, slot_y + 14, 4, slot_h - 28, 0xFF000B1E);

            /* Render 16x16 icon scaled 2x in cyan */
            ui_draw_icon16(slot_x + 24, slot_y + 10, g_dock_items[i].icon, COLOR_CYBER_CYAN, 2);

            /* Slot shortcut indicator below icon */
            fb_draw_string(slot_x + 28, slot_y + 48, g_dock_items[i].shortcut, COLOR_CYBER_DARK_CYAN, 1);
        }
    }
}
