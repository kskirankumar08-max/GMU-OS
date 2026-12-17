#include "desktop.h"
#include "dock.h"
#include "renderer.h"
#include "apps/app_registry.h"
#include "drivers/fb.h"
#include "drivers/keyboard.h"
#include "drivers/timer.h"
#include "mm/pmm.h"

static const gmu_boot_info_t *g_boot_info = 0;
static uint64_t g_last_uptime_tick = 0;
static uint64_t g_last_pulse_tick = 0;
static int g_pulse_phase = 0;

static void uint_to_str(uint64_t n, char *buf)
{
    char tmp[32];
    int i = 0;
    if (n == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    while (n > 0) {
        tmp[i++] = '0' + (n % 10);
        n /= 10;
    }
    int j = 0;
    while (i > 0) {
        buf[j++] = tmp[--i];
    }
    buf[j] = '\0';
}

static void desktop_draw_top_bar(void)
{
    uint32_t w = fb_get_width();

    /* Header Background */
    fb_draw_rect(0, 0, w, 24, COLOR_PANEL_BG);
    fb_draw_rect(0, 24, w, 2, COLOR_CYBER_CYAN);

    /* Left System Identity */
    fb_draw_string(16, 6, "GMU OS 0.2 // CYBERDSK 64-BIT DESKTOP", COLOR_CYBER_CYAN, 1);

    /* Center Pulsing Status Indicator */
    fb_draw_string(w / 2 - 80, 6, "[*] SYSTEM NOMINAL", COLOR_CYBER_LIME, 1);

    /* Right Telemetry: Uptime & Memory */
    uint64_t ticks = timer_get_ticks();
    uint64_t uptime_sec = ticks / PIT_DEFAULT_HZ;
    char sec_buf[16];
    uint_to_str(uptime_sec, sec_buf);

    const pmm_stats_t *pmm = pmm_get_stats();
    char ram_buf[16];
    uint_to_str(pmm->usable_memory_bytes / (1024 * 1024), ram_buf);

    char telem[64];
    int p = 0;
    const char *p1 = "UP: ";
    for (int k = 0; p1[k]; k++) telem[p++] = p1[k];
    for (int k = 0; sec_buf[k]; k++) telem[p++] = sec_buf[k];
    const char *p2 = "s | RAM: ";
    for (int k = 0; p2[k]; k++) telem[p++] = p2[k];
    for (int k = 0; ram_buf[k]; k++) telem[p++] = ram_buf[k];
    const char *p3 = " MiB | 1280x800";
    for (int k = 0; p3[k]; k++) telem[p++] = p3[k];
    telem[p] = '\0';

    fb_draw_string(w - 290, 6, telem, COLOR_CYBER_YELLOW, 1);
}

static void desktop_draw_bottom_bar(void)
{
    uint32_t w = fb_get_width();
    uint32_t h = fb_get_height();
    uint32_t bar_y = h - 32;

    /* Background and top accent border */
    fb_draw_rect(0, bar_y, w, 32, COLOR_PANEL_BG);
    fb_draw_rect(0, bar_y, w, 2, COLOR_CYBER_PINK);

    /* Left Navigation Controls Help */
    fb_draw_string(16, bar_y + 10, "[UP/DN] Select  [ENTER] Launch  [1..7] Quick Launch  [ESC] Terminal", COLOR_CYBER_CYAN, 1);

    /* Right Active Selected Item Details */
    const dock_item_t *item = dock_get_item(dock_get_selected());
    if (item) {
        char desc_buf[128];
        int dp = 0;
        const char *prefix = "ACTIVE: ";
        for (int k = 0; prefix[k]; k++) desc_buf[dp++] = prefix[k];
        for (int k = 0; item->name[k]; k++) desc_buf[dp++] = item->name[k];
        const char *mid = " - ";
        for (int k = 0; mid[k]; k++) desc_buf[dp++] = mid[k];
        for (int k = 0; item->desc[k]; k++) desc_buf[dp++] = item->desc[k];
        desc_buf[dp] = '\0';

        fb_draw_string(w - 480, bar_y + 10, desc_buf, COLOR_CYBER_LIME, 1);
    }
}

static void desktop_draw_title_banner(void)
{
    /* Render Synthwave Title Card centered in upper sky */
    uint32_t card_x = 240;
    uint32_t card_y = 54;
    uint32_t card_w = 600;
    uint32_t card_h = 76;

    fb_draw_rect(card_x, card_y, card_w, card_h, 0xDD0A0F1D);
    fb_draw_rect_outline(card_x, card_y, card_w, card_h, 2, COLOR_CYBER_CYAN);
    fb_draw_rect(card_x + 6, card_y + card_h - 4, card_w - 12, 2, COLOR_CYBER_PINK);

    /* Glitch shadow title text */
    fb_draw_string(card_x + 32, card_y + 16, "CYBERDSK 64-BIT DESKTOP", COLOR_CYBER_PINK, 2);
    fb_draw_string(card_x + 30, card_y + 14, "CYBERDSK 64-BIT DESKTOP", COLOR_CYBER_WHITE, 2);

    /* Subtitle */
    fb_draw_string(card_x + 30, card_y + 48, "NATIVE x86-64 ARCHITECTURE // LINEAR FRAMEBUFFER GOP", COLOR_CYBER_YELLOW, 1);
}

void desktop_redraw_all(void)
{
    uint32_t w = fb_get_width();
    uint32_t h = fb_get_height();
    uint32_t horizon_y = 480;
    uint32_t bottom_grid_y = h - 32;

    /* 1. Sky Gradient: Navy to Dark Violet */
    ui_draw_gradient_v(0, 24, w, horizon_y - 24, COLOR_CYBER_DARK_BLUE, COLOR_CYBER_VIOLET);

    /* 2. Twinkling Stars */
    ui_draw_stars(120, w - 20, 30, 360, 48, g_pulse_phase);

    /* 3. Retro Striped Sun */
    ui_draw_synthwave_sun(920, horizon_y, 144, horizon_y);

    /* 4. Synthwave Mountain Skyline */
    ui_draw_synthwave_mountains(w, horizon_y);

    /* 5. Glowing Multi-Line Neon Horizon */
    fb_draw_rect(0, horizon_y - 2, w, 1, COLOR_CYBER_PINK);
    fb_draw_rect(0, horizon_y - 1, w, 2, COLOR_CYBER_WHITE);
    fb_draw_rect(0, horizon_y + 1, w, 1, COLOR_CYBER_CYAN);
    fb_draw_rect(0, horizon_y + 2, w, 1, COLOR_CYBER_MAGENTA);

    /* 6. Perspective Neon Grid Floor with Pulse */
    ui_draw_synthwave_grid(w, horizon_y, bottom_grid_y, g_pulse_phase);

    /* 7. Center Title Banner */
    desktop_draw_title_banner();

    /* 8. Left Application Dock */
    dock_draw();

    /* 9. Top Navigation & Telemetry Bar */
    desktop_draw_top_bar();

    /* 10. Bottom Navigation Hints & Status Bar */
    desktop_draw_bottom_bar();
}

void desktop_init(const gmu_boot_info_t *boot_info)
{
    g_boot_info = boot_info;
    g_last_uptime_tick = timer_get_ticks();
    g_last_pulse_tick = g_last_uptime_tick;
    g_pulse_phase = 0;

    dock_init();
    app_registry_init();

    desktop_redraw_all();
}

void desktop_step(void)
{
    uint64_t now = timer_get_ticks();

    /* 1. If an application is running, delegate input and execution */
    if (app_is_running()) {
        if (app_get_current_id() == APP_ID_TERMINAL) {
            int running = app_step(0, 0);
            if (!running) {
                desktop_redraw_all();
            }
            return;
        }

        /* Process any pending keyboard input for modal apps */
        while (kbd_has_char()) {
            int ch = kbd_getchar();
            if (ch < 0) break;

            const kbd_state_t *st = kbd_get_state();
            uint8_t sc = st ? st->last_scancode : 0;

            int running = app_step(sc, (char)ch);
            if (!running) {
                /* App exited: return to desktop and restore wallpaper/dock */
                desktop_redraw_all();
                return;
            }
        }

        /* Periodic step tick for animations (e.g. Monitor, Pong) */
        int running = app_step(0, 0);
        if (!running) {
            desktop_redraw_all();
        }
        return;
    }

    /* 2. No application running: Desktop Navigation */
    while (kbd_has_char()) {
        int ch = kbd_getchar();
        if (ch < 0) break;

        if (ch == KEY_UP || ch == 'w' || ch == 'W') {
            dock_select_prev();
            desktop_draw_bottom_bar();
        } else if (ch == KEY_DOWN || ch == 's' || ch == 'S') {
            dock_select_next();
            desktop_draw_bottom_bar();
        } else if (ch >= '1' && ch <= '7') {
            dock_set_selected(ch - '1');
            desktop_draw_bottom_bar();
            app_launch(dock_get_selected(), g_boot_info);
            return;
        } else if (ch == '\n' || ch == '\r') {
            app_launch(dock_get_selected(), g_boot_info);
            return;
        } else if (ch == 27) { /* ESC: Quick switch to Terminal */
            dock_set_selected(APP_ID_TERMINAL);
            desktop_draw_bottom_bar();
            app_launch(APP_ID_TERMINAL, g_boot_info);
            return;
        }
    }

    /* 3. Live Top Bar Uptime Telemetry Update (every 1 second / 100 ticks) */
    if (now - g_last_uptime_tick >= PIT_DEFAULT_HZ) {
        g_last_uptime_tick = now;
        desktop_draw_top_bar();
    }

    /* 4. Perspective Grid Pulse Animation (every 25 ticks / 250ms) */
    if (now - g_last_pulse_tick >= 25) {
        g_last_pulse_tick = now;
        g_pulse_phase = (g_pulse_phase + 1) % 7;
        uint32_t w = fb_get_width();
        uint32_t h = fb_get_height();
        ui_draw_synthwave_grid(w, 480, h - 32, g_pulse_phase);
        dock_draw();
    }
}
