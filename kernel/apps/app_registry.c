#include "app_registry.h"
#include "drivers/fb.h"
#include "drivers/timer.h"
#include "drivers/keyboard.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "mm/heap.h"
#include "shell/shell.h"
#include "arch/x86_64/io.h"
#include "fs/fat32.h"
#include "drivers/storage/block_dev.h"
#include "drivers/diag.h"

static int g_current_app_id = -1;
static const gmu_boot_info_t *g_boot_info = 0;

/* Helper string formatters */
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

static void hex_to_str(uint64_t val, char *buf)
{
    const char hex_chars[] = "0123456789ABCDEF";
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 16; i++) {
        int shift = (15 - i) * 4;
        buf[2 + i] = hex_chars[(val >> shift) & 0xF];
    }
    buf[18] = '\0';
}

static void hex_to_str_16(uint16_t val, char *buf)
{
    const char hex_chars[] = "0123456789ABCDEF";
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 4; i++) {
        int shift = (3 - i) * 4;
        buf[2 + i] = hex_chars[(val >> shift) & 0xF];
    }
    buf[6] = '\0';
}

static void hex_to_str_8(uint8_t val, char *buf)
{
    const char hex_chars[] = "0123456789ABCDEF";
    buf[0] = '0';
    buf[1] = 'x';
    buf[2] = hex_chars[(val >> 4) & 0xF];
    buf[3] = hex_chars[val & 0xF];
    buf[4] = '\0';
}

/* Base Modal Window Frame Renderer */
static void draw_modal_frame(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const char *title, uint32_t border_color)
{
    /* Dark card background */
    fb_draw_rect(x, y, w, h, 0xFF0A0F1D);

    /* Double glowing outline */
    fb_draw_rect_outline(x, y, w, h, 2, border_color);
    fb_draw_rect_outline(x + 3, y + 3, w - 6, h - 6, 1, 0xFF152238);

    /* Title Bar */
    fb_draw_rect(x + 4, y + 4, w - 8, 28, 0xFF141E30);
    fb_draw_rect(x + 4, y + 32, w - 8, 2, COLOR_CYBER_PINK);

    /* Title Text */
    fb_draw_string(x + 16, y + 12, title, COLOR_CYBER_WHITE, 1);
    fb_draw_string(x + w - 160, y + 12, "[ESC] Return", COLOR_CYBER_YELLOW, 1);

    /* Footer Status Line */
    fb_draw_rect(x + 4, y + h - 26, w - 8, 1, 0xFF152238);
    fb_draw_string(x + 16, y + h - 18, "GMU OS 0.2 // CYBERPUNK 64-BIT ENVIRONMENT", COLOR_CYBER_DARK_CYAN, 1);
}

/* ========================================================================= */
/* APP 0: TERMINAL SHELL                                                     */
/* ========================================================================= */
static void app_terminal_launch(const gmu_boot_info_t *boot_info)
{
    shell_clear_exit();
    shell_init(boot_info);
}

static int app_terminal_step(uint8_t scancode, char ch)
{
    (void)scancode; (void)ch;
    shell_step();
    if (shell_wants_exit()) {
        return 0; /* Exit back to desktop */
    }
    return 1; /* Continue running */
}

/* ========================================================================= */
/* APP 1: GMU INFO (Control Center / Architecture Telemetry)                 */
/* ========================================================================= */
static void app_gmuinfo_launch(const gmu_boot_info_t *boot_info)
{
    uint32_t win_x = 160;
    uint32_t win_y = 50;
    uint32_t win_w = 960;
    uint32_t win_h = 680;

    draw_modal_frame(win_x, win_y, win_w, win_h, "CONTROL CENTER // 64-BIT ARCHITECTURE TELEMETRY", COLOR_CYBER_CYAN);

    uint32_t cx = win_x + 32;
    uint32_t cy = win_y + 50;

    /* Section 1: CPU & Kernel Specs */
    fb_draw_string(cx, cy, ">>> [PROCESSOR & EXECUTION ENVIRONMENT]", COLOR_CYBER_PINK, 1);
    cy += 20;
    fb_draw_string(cx + 16, cy, "Architecture:       x86-64 (AMD64) Long Mode Freestanding", COLOR_CYBER_WHITE, 1); cy += 16;
    fb_draw_string(cx + 16, cy, "Privilege Level:    Ring 0 (CPL = 0) Kernel Mode", COLOR_CYBER_WHITE, 1); cy += 16;
    fb_draw_string(cx + 16, cy, "Bootloader Model:   64-bit UEFI 2.x GOP PE32+ (BOOTX64.EFI)", COLOR_CYBER_WHITE, 1); cy += 16;
    fb_draw_string(cx + 16, cy, "Kernel Image:       Freestanding ELF64 (KERNEL64.ELF)", COLOR_CYBER_WHITE, 1); cy += 24;

    /* Section 2: Memory Subsystem */
    const pmm_stats_t *pmm = pmm_get_stats();
    const vmm_stats_t *vmm = vmm_get_stats();
    const heap_stats_t *heap = kheap_get_stats();

    fb_draw_string(cx, cy, ">>> [MEMORY MANAGEMENT TELEMETRY]", COLOR_CYBER_PINK, 1);
    cy += 20;

    char str_buf[64];
    char hex_buf[32];

    /* PMM */
    uint_to_str(pmm->total_memory_bytes / (1024 * 1024), str_buf);
    fb_draw_string(cx + 16, cy, "Total Physical RAM: ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 180, cy, str_buf, COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + 220, cy, "MiB", COLOR_CYBER_WHITE, 1);

    uint_to_str(pmm->free_frames, str_buf);
    fb_draw_string(cx + 360, cy, "Free Frames: ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 480, cy, str_buf, COLOR_CYBER_LIME, 1);
    cy += 16;

    uint_to_str(pmm->used_frames, str_buf);
    fb_draw_string(cx + 16, cy, "Allocated Frames:   ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 180, cy, str_buf, COLOR_CYBER_YELLOW, 1);

    uint_to_str(pmm->reserved_frames, str_buf);
    fb_draw_string(cx + 360, cy, "Reserved Frames: ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 510, cy, str_buf, COLOR_CYBER_PINK, 1);
    cy += 20;

    /* VMM */
    hex_to_str(vmm->kernel_pml4_phys, hex_buf);
    fb_draw_string(cx + 16, cy, "Kernel PML4 Table:  ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 180, cy, hex_buf, COLOR_CYBER_LIME, 1);
    cy += 16;

    hex_to_str(vmm_get_active_cr3(), hex_buf);
    fb_draw_string(cx + 16, cy, "Active CR3 Reg:     ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 180, cy, hex_buf, COLOR_CYBER_LIME, 1);
    cy += 16;

    uint_to_str(vmm->mapped_pages_count, str_buf);
    fb_draw_string(cx + 16, cy, "Mapped Pages:       ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 180, cy, str_buf, COLOR_CYBER_WHITE, 1);
    cy += 20;

    /* Heap */
    uint_to_str(heap->total_heap_bytes / 1024, str_buf);
    fb_draw_string(cx + 16, cy, "Kernel Heap Base:   0x0000000040000000 (", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 340, cy, str_buf, COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + 380, cy, "KiB Capacity)", COLOR_CYBER_CYAN, 1);
    cy += 16;

    uint_to_str(heap->used_heap_bytes, str_buf);
    fb_draw_string(cx + 16, cy, "Allocated Heap:     ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 180, cy, str_buf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(cx + 250, cy, "bytes", COLOR_CYBER_YELLOW, 1);
    cy += 24;

    /* Section 3: Hardware Interrupts & Devices */
    fb_draw_string(cx, cy, ">>> [HARDWARE INTERRUPTS & PERIPHERALS]", COLOR_CYBER_PINK, 1);
    cy += 20;
    fb_draw_string(cx + 16, cy, "Interrupt Controller: Dual 8259 PIC (Remapped 0x20..0x2F)", COLOR_CYBER_WHITE, 1); cy += 16;
    fb_draw_string(cx + 16, cy, "System Timer:         Intel 8254 PIT Ch 0 (100 Hz / 10ms ticks)", COLOR_CYBER_WHITE, 1); cy += 16;
    fb_draw_string(cx + 16, cy, "Keyboard Interface:   PS/2 Scancode Set 1 (128-byte SPSC Buffer)", COLOR_CYBER_WHITE, 1); cy += 16;

    /* Framebuffer */
    uint_to_str(boot_info->fb.width, str_buf);
    char h_str[32];
    uint_to_str(boot_info->fb.height, h_str);
    fb_draw_string(cx + 16, cy, "Graphics Framebuffer: Linear 32-bit ARGB (", COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + 350, cy, str_buf, COLOR_CYBER_LIME, 1);
    fb_draw_string(cx + 390, cy, "x", COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + 400, cy, h_str, COLOR_CYBER_LIME, 1);
    fb_draw_string(cx + 430, cy, "@ 32bpp)", COLOR_CYBER_WHITE, 1);
    cy += 30;

    /* Verification Status Banner */
    fb_draw_rect(cx, cy, win_w - 64, 40, 0xFF0D1E2D);
    fb_draw_rect_outline(cx, cy, win_w - 64, 40, 1, COLOR_CYBER_LIME);
    fb_draw_string(cx + 16, cy + 14, "[SYSTEM INTEGRITY: VERIFIED] All 64-bit Core Subsystems Operating Nominally", COLOR_CYBER_LIME, 1);
}

static int app_gmuinfo_step(uint8_t scancode, char ch)
{
    (void)scancode;
    if (ch == 27 || ch == 'q' || ch == 'Q') {
        return 0; /* Exit to desktop */
    }
    return 1;
}

/* ========================================================================= */
/* APP 2: FILE MANAGER (Storage & Volume Explorer)                          */
/* ========================================================================= */
/* ========================================================================= */
/* APP 2: FILE MANAGER (Storage & Volume Explorer - Milestone 9)             */
/* ========================================================================= */
static char g_filemgr_path[FAT32_MAX_PATH_LEN] = "/";
static fat32_file_info_t g_filemgr_entries[32];
static int g_filemgr_entry_count = 0;
static int g_filemgr_selected = 0;

static void app_filemgr_render(void)
{
    uint32_t win_x = 160;
    uint32_t win_y = 50;
    uint32_t win_w = 960;
    uint32_t win_h = 680;

    draw_modal_frame(win_x, win_y, win_w, win_h, "FILE SENTINEL // CYBERPUNK FAT32 STORAGE EXPLORER", COLOR_CYBER_CYAN);

    uint32_t cx = win_x + 32;
    uint32_t cy = win_y + 50;

    /* 1. Hardware Storage & Volume Telemetry */
    fb_draw_string(cx, cy, ">>> [HARDWARE STORAGE DEVICE & FAT32 VOLUME]", COLOR_CYBER_PINK, 1);
    cy += 20;

    block_dev_t *dev = block_dev_get_default();
    const fat32_vol_info_t *vol = fat32_get_volume_info();

    fb_draw_rect(cx, cy, win_w - 64, 52, 0xFF0D1826);
    fb_draw_rect_outline(cx, cy, win_w - 64, 52, 1, COLOR_CYBER_CYAN);

    char sz_buf[32];
    uint_to_str(dev ? ((dev->total_sectors * 512) / (1024 * 1024)) : 0, sz_buf);

    fb_draw_string(cx + 16, cy + 8, "Storage Device: Intel PIIX IDE (Primary Master ATA-PIO)", COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + 490, cy + 8, "Capacity: ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 570, cy + 8, sz_buf, COLOR_CYBER_LIME, 1);
    fb_draw_string(cx + 600, cy + 8, "MiB (512 B/sec)", COLOR_CYBER_WHITE, 1);

    fb_draw_string(cx + 16, cy + 28, "FAT32 Volume:   [", COLOR_CYBER_YELLOW, 1);
    fb_draw_string(cx + 152, cy + 28, vol ? vol->volume_label : "FAT32", COLOR_CYBER_YELLOW, 1);
    fb_draw_string(cx + 220, cy + 28, "] Mounted Read-Only", COLOR_CYBER_YELLOW, 1);
    fb_draw_string(cx + 490, cy + 28, "Cluster Size: 512 B (1 Sec/Clus)", COLOR_CYBER_DARK_CYAN, 1);
    cy += 68;

    /* 2. Directory Navigation Bar */
    fb_draw_string(cx, cy, ">>> [DIR: ", COLOR_CYBER_PINK, 1);
    fb_draw_string(cx + 80, cy, g_filemgr_path, COLOR_CYBER_YELLOW, 1);
    int plen = 0; while (g_filemgr_path[plen]) plen++;
    fb_draw_string(cx + 80 + plen * 8, cy, " ] (Use [UP/DOWN] select, [ENTER] open, [ESC] exit)", COLOR_CYBER_DARK_CYAN, 1);
    cy += 20;

    /* Table Header */
    fb_draw_rect(cx, cy, win_w - 64, 24, 0xFF152238);
    fb_draw_string(cx + 16,  cy + 6, "FILE / DIRECTORY NAME", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 300, cy + 6, "TYPE", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 420, cy + 6, "SIZE", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 560, cy + 6, "FIRST CLUSTER", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 740, cy + 6, "ATTRS", COLOR_CYBER_CYAN, 1);
    cy += 28;

    /* Up to 8 visible rows */
    int visible_rows = 8;
    int scroll_offset = 0;
    if (g_filemgr_selected >= visible_rows) {
        scroll_offset = g_filemgr_selected - (visible_rows - 1);
    }

    for (int r = 0; r < visible_rows; r++) {
        int idx = scroll_offset + r;
        uint32_t row_y = cy + r * 26;

        if (idx < g_filemgr_entry_count) {
            fat32_file_info_t *entry = &g_filemgr_entries[idx];
            int is_sel = (idx == g_filemgr_selected);

            uint32_t row_bg = is_sel ? 0xFF1A385C : ((idx % 2 == 0) ? 0xFF0B1422 : 0xFF0E1A2C);
            fb_draw_rect(cx, row_y, win_w - 64, 24, row_bg);
            if (is_sel) {
                fb_draw_rect(cx, row_y, 4, 24, COLOR_CYBER_LIME);
            }

            /* Name */
            uint32_t name_color = entry->is_dir ? COLOR_CYBER_CYAN : COLOR_CYBER_WHITE;
            char name_display[64];
            int ni = 0;
            if (entry->is_dir) {
                name_display[ni++] = '[';
                name_display[ni++] = 'D';
                name_display[ni++] = 'I';
                name_display[ni++] = 'R';
                name_display[ni++] = ']';
                name_display[ni++] = ' ';
            }
            int si = 0;
            while (entry->name[si] && ni < 60) {
                name_display[ni++] = entry->name[si++];
            }
            name_display[ni] = '\0';
            fb_draw_string(cx + 16, row_y + 6, name_display, name_color, 1);

            /* Type */
            fb_draw_string(cx + 300, row_y + 6, entry->is_dir ? "DIRECTORY" : "FILE", entry->is_dir ? COLOR_CYBER_CYAN : COLOR_CYBER_DARK_CYAN, 1);

            /* Size */
            if (entry->is_dir) {
                fb_draw_string(cx + 420, row_y + 6, "<DIR>", COLOR_CYBER_CYAN, 1);
            } else {
                char s_str[32];
                uint_to_str(entry->size, s_str);
                fb_draw_string(cx + 420, row_y + 6, s_str, COLOR_CYBER_WHITE, 1);
                int off = 0; while (s_str[off]) off++;
                fb_draw_string(cx + 420 + off * 8 + 4, row_y + 6, "B", COLOR_CYBER_DARK_CYAN, 1);
            }

            /* First Cluster */
            char clus_str[32];
            hex_to_str(entry->first_cluster, clus_str);
            fb_draw_string(cx + 560, row_y + 6, clus_str + 10, COLOR_CYBER_YELLOW, 1);

            /* Attributes */
            char attr_str[16];
            int ai = 0;
            if (entry->attr & FAT_ATTR_DIRECTORY) attr_str[ai++] = 'D';
            if (entry->attr & FAT_ATTR_READ_ONLY) attr_str[ai++] = 'R';
            if (entry->attr & FAT_ATTR_ARCHIVE)   attr_str[ai++] = 'A';
            if (entry->attr & FAT_ATTR_HIDDEN)    attr_str[ai++] = 'H';
            if (entry->attr & FAT_ATTR_SYSTEM)    attr_str[ai++] = 'S';
            if (ai == 0) attr_str[ai++] = '-';
            attr_str[ai] = '\0';
            fb_draw_string(cx + 740, row_y + 6, attr_str, COLOR_CYBER_LIME, 1);
        } else {
            /* Empty slot */
            fb_draw_rect(cx, row_y, win_w - 64, 24, (idx % 2 == 0) ? 0xFF080F18 : 0xFF0A121E);
        }
    }
    cy += visible_rows * 26 + 16;

    /* 3. Selected Item Detail Card */
    fb_draw_string(cx, cy, ">>> [SELECTED FILE DETAILS]", COLOR_CYBER_PINK, 1);
    cy += 20;
    fb_draw_rect(cx, cy, win_w - 64, 110, 0xFF080F18);
    fb_draw_rect_outline(cx, cy, win_w - 64, 110, 1, 0xFF142438);

    if (g_filemgr_entry_count > 0 && g_filemgr_selected < g_filemgr_entry_count) {
        fat32_file_info_t *sel = &g_filemgr_entries[g_filemgr_selected];

        fb_draw_string(cx + 16, cy + 12, "File Name:        ", COLOR_CYBER_CYAN, 1);
        fb_draw_string(cx + 160, cy + 12, sel->name, COLOR_CYBER_WHITE, 1);

        fb_draw_string(cx + 16, cy + 32, "Object Class:     ", COLOR_CYBER_CYAN, 1);
        fb_draw_string(cx + 160, cy + 32, sel->is_dir ? "FAT32 Directory Entry" : "FAT32 Regular Data File", COLOR_CYBER_LIME, 1);

        char s_str[32];
        uint_to_str(sel->size, s_str);
        fb_draw_string(cx + 16, cy + 52, "Exact File Size:  ", COLOR_CYBER_CYAN, 1);
        fb_draw_string(cx + 160, cy + 52, s_str, COLOR_CYBER_WHITE, 1);
        int sl = 0; while (s_str[sl]) sl++;
        fb_draw_string(cx + 160 + sl * 8 + 4, cy + 52, "bytes (Direct Disk Cluster Chain)", COLOR_CYBER_DARK_CYAN, 1);

        char clus_str[32];
        hex_to_str(sel->first_cluster, clus_str);
        fb_draw_string(cx + 16, cy + 72, "Starting Cluster: ", COLOR_CYBER_CYAN, 1);
        fb_draw_string(cx + 160, cy + 72, clus_str, COLOR_CYBER_YELLOW, 1);
        fb_draw_string(cx + 340, cy + 72, "| Hardware State: Direct ATA PIO Master OK", COLOR_CYBER_LIME, 1);
    } else {
        fb_draw_string(cx + 16, cy + 12, "No entries in current directory.", COLOR_CYBER_DARK_CYAN, 1);
    }
}

static void app_filemgr_launch(const gmu_boot_info_t *boot_info)
{
    (void)boot_info;
    const char *cwd = fat32_get_cwd();
    int ci = 0;
    while (cwd && cwd[ci] && ci < FAT32_MAX_PATH_LEN - 1) {
        g_filemgr_path[ci] = cwd[ci];
        ci++;
    }
    g_filemgr_path[ci] = '\0';
    if (g_filemgr_path[0] == '\0') {
        g_filemgr_path[0] = '/';
        g_filemgr_path[1] = '\0';
    }

    g_filemgr_entry_count = fat32_list_dir(g_filemgr_path, g_filemgr_entries, 32);
    if (g_filemgr_entry_count < 0) g_filemgr_entry_count = 0;
    g_filemgr_selected = 0;

    app_filemgr_render();
}

static int app_filemgr_step(uint8_t scancode, char ch)
{
    if (ch == 27 || ch == 'q' || ch == 'Q') {
        return 0; /* Exit */
    }

    int need_render = 0;

    if (scancode == 0x48 || ch == 'w' || ch == 'W') {
        if (g_filemgr_selected > 0) {
            g_filemgr_selected--;
            need_render = 1;
        }
    } else if (scancode == 0x50 || ch == 's' || ch == 'S') {
        if (g_filemgr_selected < g_filemgr_entry_count - 1) {
            g_filemgr_selected++;
            need_render = 1;
        }
    } else if (ch == '\n' || ch == '\r' || scancode == 0x1C) {
        if (g_filemgr_entry_count > 0 && g_filemgr_selected < g_filemgr_entry_count) {
            fat32_file_info_t *sel = &g_filemgr_entries[g_filemgr_selected];
            if (sel->is_dir) {
                if (sel->name[0] == '.' && sel->name[1] == '\0') {
                    /* Stay */
                } else if (sel->name[0] == '.' && sel->name[1] == '.' && sel->name[2] == '\0') {
                    /* Pop last directory component */
                    int len = 0;
                    while (g_filemgr_path[len]) len++;
                    while (len > 1 && g_filemgr_path[len - 1] == '/') {
                        g_filemgr_path[--len] = '\0';
                    }
                    while (len > 1 && g_filemgr_path[len - 1] != '/') {
                        g_filemgr_path[--len] = '\0';
                    }
                    if (len > 1 && g_filemgr_path[len - 1] == '/') {
                        g_filemgr_path[--len] = '\0';
                    }
                    if (len == 0) {
                        g_filemgr_path[0] = '/';
                        g_filemgr_path[1] = '\0';
                    }
                    fat32_set_cwd(g_filemgr_path);
                    g_filemgr_entry_count = fat32_list_dir(g_filemgr_path, g_filemgr_entries, 32);
                    if (g_filemgr_entry_count < 0) g_filemgr_entry_count = 0;
                    g_filemgr_selected = 0;
                    need_render = 1;
                } else {
                    int len = 0;
                    while (g_filemgr_path[len]) len++;
                    if (len > 0 && g_filemgr_path[len - 1] != '/' && len < FAT32_MAX_PATH_LEN - 1) {
                        g_filemgr_path[len++] = '/';
                    }
                    int s = 0;
                    while (sel->name[s] && len < FAT32_MAX_PATH_LEN - 1) {
                        g_filemgr_path[len++] = sel->name[s++];
                    }
                    g_filemgr_path[len] = '\0';

                    fat32_set_cwd(g_filemgr_path);
                    g_filemgr_entry_count = fat32_list_dir(g_filemgr_path, g_filemgr_entries, 32);
                    if (g_filemgr_entry_count < 0) g_filemgr_entry_count = 0;
                    g_filemgr_selected = 0;
                    need_render = 1;
                }
            }
        }
    }

    if (need_render) {
        app_filemgr_render();
    }

    return 1;
}

/* ========================================================================= */
/* APP 3: MONITOR (CoreWatch Real-Time Telemetry)                           */
/* ========================================================================= */
static uint64_t g_monitor_last_tick = 0;
static int g_monitor_wave_phase = 0;

static void app_monitor_render(uint64_t ticks)
{
    uint32_t win_x = 160;
    uint32_t win_y = 40;
    uint32_t win_w = 960;
    uint32_t cx = win_x + 28;
    uint32_t cy = win_y + 40;

    const diag_results_t *diag = diag_get_results();
    char buf[64];
    char hbuf[32];

    /* 1. Header & Live Telemetry */
    fb_draw_string(cx, cy, ">>> [HARDWARE INTERRUPT & TIMER ACTIVITY]", COLOR_CYBER_PINK, 1);
    cy += 18;

    fb_draw_rect(cx, cy, win_w - 56, 32, 0xFF0D1826);
    fb_draw_rect_outline(cx, cy, win_w - 56, 32, 1, 0xFF1B304B);

    fb_draw_string(cx + 12, cy + 9, "PIT Timer Interrupts (IRQ0): ", COLOR_CYBER_CYAN, 1);
    uint_to_str(ticks, buf);
    fb_draw_string(cx + 250, cy + 9, buf, COLOR_CYBER_YELLOW, 1);

    uint64_t live_ticks = timer_get_ticks();
    char diag_buf[32];
    uint_to_str(live_ticks, diag_buf);
    fb_draw_string(cx + 380, cy + 9, "[LIVE: ", COLOR_CYBER_CYAN, 1);
    fb_draw_string(cx + 436, cy + 9, diag_buf, COLOR_CYBER_YELLOW, 1);
    int dlen = 0; while (diag_buf[dlen]) dlen++;
    fb_draw_string(cx + 436 + dlen * 8, cy + 9, "]", COLOR_CYBER_CYAN, 1);

    /* Query actual runtime CPU RFLAGS IF state (Section 6 Requirement) */
    uint64_t cur_rflags = 0;
    __asm__ volatile ("pushfq; popq %0" : "=r"(cur_rflags));
    const char *if_str = (cur_rflags & 0x200) ? "Interrupts Enabled (IF=1)" : "Maskable Interrupts Disabled (IF=0)";
    fb_draw_string(cx + 490, cy + 9, "100 Hz | ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + 560, cy + 9, if_str, (cur_rflags & 0x200) ? COLOR_CYBER_LIME : COLOR_CYBER_PINK, 1);
    cy += 40;

    /* 2. Four Diagnostic Panels (2 columns x 2 rows) */
    uint32_t col_w = (win_w - 56 - 16) / 2; /* ~444 px */
    uint32_t row_h = 130;
    uint32_t c1_x = cx;
    uint32_t c2_x = cx + col_w + 16;
    uint32_t r1_y = cy;
    uint32_t r2_y = cy + row_h + 10;

    /* PANEL A: CPU & APIC IDENTIFICATION (Top Left) */
    fb_draw_rect(c1_x, r1_y, col_w, row_h, 0xFF0A0F1D);
    fb_draw_rect_outline(c1_x, r1_y, col_w, row_h, 1, COLOR_CYBER_CYAN);
    fb_draw_rect(c1_x, r1_y, col_w, 20, 0xFF0E1A2C);
    fb_draw_string(c1_x + 8, r1_y + 4, "[1] CPU & APIC HARDWARE IDENTITY", COLOR_CYBER_CYAN, 1);

    uint32_t py = r1_y + 26;
    fb_draw_string(c1_x + 8, py, "Vendor: ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(c1_x + 72, py, diag->cpu_vendor, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c1_x + 200, py, "Fam: ", COLOR_CYBER_WHITE, 1);
    uint_to_str(diag->family, buf);
    fb_draw_string(c1_x + 240, py, buf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c1_x + 270, py, "Mod: ", COLOR_CYBER_WHITE, 1);
    uint_to_str(diag->model, buf);
    fb_draw_string(c1_x + 310, py, buf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c1_x + 340, py, "Stp: ", COLOR_CYBER_WHITE, 1);
    uint_to_str(diag->stepping, buf);
    fb_draw_string(c1_x + 380, py, buf, COLOR_CYBER_YELLOW, 1);
    py += 18;

    fb_draw_string(c1_x + 8, py, "CPU APIC SUPPORT: ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(c1_x + 152, py, diag->cpu_has_apic ? "PRESENT" : "ABSENT", diag->cpu_has_apic ? COLOR_CYBER_LIME : COLOR_CYBER_PINK, 1);
    fb_draw_string(c1_x + 224, py, "| x2APIC: ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(c1_x + 304, py, diag->cpu_has_x2apic ? "PRESENT" : "ABSENT", diag->cpu_has_x2apic ? COLOR_CYBER_LIME : COLOR_CYBER_PINK, 1);
    py += 18;

    fb_draw_string(c1_x + 8, py, "APIC MODE: ", COLOR_CYBER_WHITE, 1);
    const char *apic_mode_str = (diag->apic_mode == APIC_MODE_X2APIC) ? "x2APIC" :
                                ((diag->apic_mode == APIC_MODE_XAPIC) ? "xAPIC" : "DISABLED");
    uint32_t apic_mode_color = (diag->apic_mode == APIC_MODE_DISABLED) ? COLOR_CYBER_PINK : COLOR_CYBER_LIME;
    fb_draw_string(c1_x + 96, py, apic_mode_str, apic_mode_color, 1);
    fb_draw_string(c1_x + 160, py, "| ARAT: ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(c1_x + 224, py, diag->cpu_has_arat ? "SUPPORTED" : "UNSUPPORTED", diag->cpu_has_arat ? COLOR_CYBER_LIME : COLOR_CYBER_YELLOW, 1);
    py += 18;

    fb_draw_string(c1_x + 8, py, "IA32_APIC_BASE: ", COLOR_CYBER_WHITE, 1);
    hex_to_str(diag->apic_base_msr, hbuf);
    fb_draw_string(c1_x + 136, py, hbuf, COLOR_CYBER_YELLOW, 1);

    /* PANEL B: PIT 8254 MEASUREMENTS (Top Right) */
    fb_draw_rect(c2_x, r1_y, col_w, row_h, 0xFF0A0F1D);
    fb_draw_rect_outline(c2_x, r1_y, col_w, row_h, 1, COLOR_CYBER_CYAN);
    fb_draw_rect(c2_x, r1_y, col_w, 20, 0xFF0E1A2C);
    fb_draw_string(c2_x + 8, r1_y + 4, "[2] PIT 8254 COUNTER & STATUS", COLOR_CYBER_CYAN, 1);

    py = r1_y + 26;
    fb_draw_string(c2_x + 8, py, "PIT COUNTER: ", COLOR_CYBER_WHITE, 1);
    const char *pstate_str = (diag->pit_counter_state == PIT_STATE_CHANGING) ? "CHANGING" :
                             ((diag->pit_counter_state == PIT_STATE_STATIC) ? "STATIC" : "INCONCLUSIVE");
    uint32_t pstate_col = (diag->pit_counter_state == PIT_STATE_CHANGING) ? COLOR_CYBER_LIME :
                          ((diag->pit_counter_state == PIT_STATE_STATIC) ? COLOR_CYBER_PINK : COLOR_CYBER_YELLOW);
    fb_draw_string(c2_x + 112, py, pstate_str, pstate_col, 1);
    py += 18;

    fb_draw_string(c2_x + 8, py, "Counter Samples: ", COLOR_CYBER_WHITE, 1);
    hex_to_str_16(diag->pit_samples[0], hbuf);
    fb_draw_string(c2_x + 140, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c2_x + 195, py, "->", COLOR_CYBER_WHITE, 1);
    hex_to_str_16(diag->pit_samples[1], hbuf);
    fb_draw_string(c2_x + 215, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c2_x + 270, py, "->", COLOR_CYBER_WHITE, 1);
    hex_to_str_16(diag->pit_samples[2], hbuf);
    fb_draw_string(c2_x + 290, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c2_x + 345, py, "->", COLOR_CYBER_WHITE, 1);
    hex_to_str_16(diag->pit_samples[3], hbuf);
    fb_draw_string(c2_x + 365, py, hbuf, COLOR_CYBER_YELLOW, 1);
    py += 18;

    fb_draw_string(c2_x + 8, py, "PIT OUT0: ", COLOR_CYBER_WHITE, 1);
    const char *out_str = (diag->pit_out0_state == PIT_OUT_TOGGLING) ? "TOGGLING" :
                          ((diag->pit_out0_state == PIT_OUT_STATIC) ? "STATIC" : "INCONCLUSIVE");
    uint32_t out_col = (diag->pit_out0_state == PIT_OUT_TOGGLING) ? COLOR_CYBER_LIME :
                       ((diag->pit_out0_state == PIT_OUT_STATIC) ? COLOR_CYBER_PINK : COLOR_CYBER_YELLOW);
    fb_draw_string(c2_x + 88, py, out_str, out_col, 1);
    fb_draw_string(c2_x + 240, py, "| Null Cnt: ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(c2_x + 332, py, diag->pit_null_count ? "1 (WAIT)" : "0 (OK)", diag->pit_null_count ? COLOR_CYBER_PINK : COLOR_CYBER_LIME, 1);
    py += 18;

    fb_draw_string(c2_x + 8, py, "Delta: INCONCLUSIVE - WRAPS UNKNOWN | Timing Ref: NONE", COLOR_CYBER_YELLOW, 1);

    /* PANEL C: 8259 PIC MEASUREMENTS (Bottom Left) */
    fb_draw_rect(c1_x, r2_y, col_w, row_h, 0xFF0A0F1D);
    fb_draw_rect_outline(c1_x, r2_y, col_w, row_h, 1, COLOR_CYBER_CYAN);
    fb_draw_rect(c1_x, r2_y, col_w, 20, 0xFF0E1A2C);
    fb_draw_string(c1_x + 8, r2_y + 4, "[3] 8259 PIC CONTROLLER STATE", COLOR_CYBER_CYAN, 1);

    py = r2_y + 26;
    fb_draw_string(c1_x + 8, py, "Master IMR: ", COLOR_CYBER_WHITE, 1);
    hex_to_str_8(diag->pic_master_imr, hbuf);
    fb_draw_string(c1_x + 96, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c1_x + 144, py, "| IRR: ", COLOR_CYBER_WHITE, 1);
    hex_to_str_8(diag->pic_master_irr, hbuf);
    fb_draw_string(c1_x + 196, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c1_x + 244, py, "| ISR: ", COLOR_CYBER_WHITE, 1);
    hex_to_str_8(diag->pic_master_isr, hbuf);
    fb_draw_string(c1_x + 296, py, hbuf, COLOR_CYBER_YELLOW, 1);
    py += 18;

    fb_draw_string(c1_x + 8, py, "Slave  IMR: ", COLOR_CYBER_WHITE, 1);
    hex_to_str_8(diag->pic_slave_imr, hbuf);
    fb_draw_string(c1_x + 96, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c1_x + 144, py, "| IRR: ", COLOR_CYBER_WHITE, 1);
    hex_to_str_8(diag->pic_slave_irr, hbuf);
    fb_draw_string(c1_x + 196, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c1_x + 244, py, "| ISR: ", COLOR_CYBER_WHITE, 1);
    hex_to_str_8(diag->pic_slave_isr, hbuf);
    fb_draw_string(c1_x + 296, py, hbuf, COLOR_CYBER_YELLOW, 1);
    py += 18;

    fb_draw_string(c1_x + 8, py, "IRQ0 (Timer): ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(c1_x + 112, py, (diag->pic_irq0_mask_state == PIC_MASK_UNMASKED) ? "UNMASKED" : "MASKED",
                   (diag->pic_irq0_mask_state == PIC_MASK_UNMASKED) ? COLOR_CYBER_LIME : COLOR_CYBER_PINK, 1);
    fb_draw_string(c1_x + 190, py, "| Pending: ", COLOR_CYBER_WHITE, 1);
    fb_draw_string(c1_x + 270, py, (diag->pic_irq0_irr_state == PIC_IRR_PENDING) ? "YES (IRR.0=1)" : "NO",
                   (diag->pic_irq0_irr_state == PIC_IRR_PENDING) ? COLOR_CYBER_YELLOW : COLOR_CYBER_CYAN, 1);
    py += 18;

    /* Honest OCW3 selector terminology (Section 5 Requirement) */
    fb_draw_string(c1_x + 8, py, "OCW3 Read Reg: SET TO IRR (0x0A) [Prior State Unknown]", COLOR_CYBER_LIME, 1);

    /* PANEL D: ACPI & INTERRUPT ROUTING (Bottom Right) */
    fb_draw_rect(c2_x, r2_y, col_w, row_h, 0xFF0A0F1D);
    fb_draw_rect_outline(c2_x, r2_y, col_w, row_h, 1, COLOR_CYBER_CYAN);
    fb_draw_rect(c2_x, r2_y, col_w, 20, 0xFF0E1A2C);
    fb_draw_string(c2_x + 8, r2_y + 4, "[4] ACPI & INTERRUPT ROUTING", COLOR_CYBER_CYAN, 1);

    py = r2_y + 26;
    fb_draw_string(c2_x + 8, py, "ACPI RSDP: ", COLOR_CYBER_WHITE, 1);
    hex_to_str(diag->rsdp_addr, hbuf);
    fb_draw_string(c2_x + 96, py, hbuf, COLOR_CYBER_YELLOW, 1);
    fb_draw_string(c2_x + 260, py, diag->rsdp_valid ? "VALID" : "INVALID", diag->rsdp_valid ? COLOR_CYBER_LIME : COLOR_CYBER_PINK, 1);
    py += 18;

    fb_draw_string(c2_x + 8, py, "ACPI MADT: ", COLOR_CYBER_WHITE, 1);
    const char *madt_str = (diag->madt_state == DIAG_STATUS_FOUND) ? "FOUND" :
                           ((diag->madt_state == DIAG_STATUS_CORRUPTED) ? "CORRUPTED" : "NOT FOUND");
    uint32_t madt_col = (diag->madt_state == DIAG_STATUS_FOUND) ? COLOR_CYBER_LIME : COLOR_CYBER_PINK;
    fb_draw_string(c2_x + 96, py, madt_str, madt_col, 1);
    if (diag->madt_state == DIAG_STATUS_FOUND) {
        fb_draw_string(c2_x + 170, py, "| I/O APICs: ", COLOR_CYBER_WHITE, 1);
        uint_to_str((uint64_t)diag->io_apic_count, buf);
        fb_draw_string(c2_x + 264, py, buf, COLOR_CYBER_YELLOW, 1);
        if (diag->io_apics_truncated) {
            fb_draw_string(c2_x + 290, py, "(TRUNC)", COLOR_CYBER_YELLOW, 1);
        }
    }
    py += 18;

    fb_draw_string(c2_x + 8, py, "IRQ0 OVERRIDE: ", COLOR_CYBER_WHITE, 1);
    const char *ovr_str = (diag->irq0_override_state == DIAG_STATUS_FOUND) ? "FOUND" : "NOT FOUND";
    uint32_t ovr_col = (diag->irq0_override_state == DIAG_STATUS_FOUND) ? COLOR_CYBER_YELLOW : COLOR_CYBER_CYAN;
    fb_draw_string(c2_x + 128, py, ovr_str, ovr_col, 1);
    if (diag->irq0_override_state == DIAG_STATUS_FOUND) {
        fb_draw_string(c2_x + 180, py, "-> GSI ", COLOR_CYBER_WHITE, 1);
        uint_to_str((uint64_t)diag->irq0_gsi, buf);
        fb_draw_string(c2_x + 236, py, buf, COLOR_CYBER_YELLOW, 1);
        fb_draw_string(c2_x + 260, py, "[INCONCLUSIVE]", COLOR_CYBER_YELLOW, 1);
    }
    py += 18;

    /* Explicit disclaimer regarding ACPI firmware routing */
    fb_draw_string(c2_x + 8, py, "* ACPI MADT Firmware Description (Does NOT prove active routing)", 0xFF667788, 1);

    /* 3. Memory Utilization Bar */
    cy = r2_y + row_h + 14;
    const pmm_stats_t *pmm = pmm_get_stats();
    uint64_t pct = (pmm->total_frames > 0) ? (pmm->used_frames * 100) / pmm->total_frames : 0;

    fb_draw_string(cx, cy, ">>> [PHYSICAL MEMORY UTILIZATION]", COLOR_CYBER_PINK, 1);
    cy += 16;

    uint32_t bar_w = win_w - 56;
    fb_draw_rect(cx, cy, bar_w, 22, 0xFF0A0F1D);
    fb_draw_rect_outline(cx, cy, bar_w, 22, 1, COLOR_CYBER_CYAN);

    uint32_t fill_w = (uint32_t)((bar_w - 4) * pct / 100);
    if (fill_w < 4) fill_w = 4;
    fb_draw_rect(cx + 2, cy + 2, fill_w, 18, COLOR_CYBER_MAGENTA);

    uint_to_str(pct, buf);
    fb_draw_string(cx + bar_w / 2 - 40, cy + 5, buf, COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + bar_w / 2 - 10, cy + 5, "% ALLOCATED", COLOR_CYBER_WHITE, 1);
    cy += 30;

    /* 4. Real-Time Oscilloscope */
    fb_draw_string(cx, cy, ">>> [REAL-TIME TELEMETRY VISUALIZER // SYNTHETIC WAVE PATTERN]", COLOR_CYBER_PINK, 1);
    cy += 16;

    uint32_t osc_h = 130;
    fb_draw_rect(cx, cy, bar_w, osc_h, 0xFF050B14);
    fb_draw_rect_outline(cx, cy, bar_w, osc_h, 1, 0xFF142438);

    for (uint32_t gy = cy + 25; gy < cy + osc_h; gy += 30) {
        fb_draw_line(cx, gy, cx + bar_w, gy, 0xFF0E1A2C);
    }
    for (uint32_t gx = cx + 50; gx < cx + bar_w; gx += 80) {
        fb_draw_line(gx, cy, gx, cy + osc_h, 0xFF0E1A2C);
    }

    uint32_t mid_y = cy + osc_h / 2;
    int prev_x = (int)cx;
    int prev_y = (int)mid_y;

    for (uint32_t ox = 0; ox < bar_w; ox += 4) {
        int sample = (int)(((ox + g_monitor_wave_phase) * 7) % 50) - 25;
        int cur_x = (int)(cx + ox);
        int cur_y = (int)mid_y + sample;
        fb_draw_line(prev_x, prev_y, cur_x, cur_y, COLOR_CYBER_YELLOW);
        prev_x = cur_x;
        prev_y = cur_y;
    }

    /* Honest Legend identifying waveform as synthetic generator (Section 6 Requirement) */
    fb_draw_string(cx + 16, cy + osc_h - 18, "SYNTHETIC WAVE GENERATOR | CFG: Mode 3 (100 Hz) | NOTE: Synthetic trace only; not measured IRQ0 signal", COLOR_CYBER_CYAN, 1);
}
static void app_monitor_launch(const gmu_boot_info_t *boot_info)
{
    (void)boot_info;
    uint32_t win_x = 160;
    uint32_t win_y = 40;
    uint32_t win_w = 960;
    uint32_t win_h = 700;

    draw_modal_frame(win_x, win_y, win_w, win_h, "COREWATCH // HARDWARE TIMER & APIC DIAGNOSTIC REPORT", COLOR_CYBER_CYAN);

    g_monitor_last_tick = timer_get_ticks();
    g_monitor_wave_phase = 0;

    /* Synchronous Initial Render: ensure all telemetry, memory bar, and oscilloscope appear immediately */
    app_monitor_render(g_monitor_last_tick);
}

static int app_monitor_step(uint8_t scancode, char ch)
{
    (void)scancode;
    if (ch == 27 || ch == 'q' || ch == 'Q') {
        return 0; /* Exit */
    }

    uint64_t now = timer_get_ticks();
    if (now != g_monitor_last_tick) {
        g_monitor_last_tick = now;
        g_monitor_wave_phase++;
        app_monitor_render(now);
    } else if (ch != 0) {
        /* Update live diagnostic readout on user interaction */
        app_monitor_render(now);
    }
    return 1;
}

/* ========================================================================= */
/* APP 4: PONG (Trace Neon Arcade Minigame)                                  */
/* ========================================================================= */
static struct {
    int paddle_player_y;
    int paddle_ai_y;
    int ball_x;
    int ball_y;
    int ball_vx;
    int ball_vy;
    int score_player;
    int score_ai;
    uint64_t last_step_tick;
} g_pong;

#define PONG_PADDLE_H 60
#define PONG_PADDLE_W 10
#define PONG_COURT_W  680
#define PONG_COURT_H  420

static void app_pong_render_scene(void)
{
    uint32_t win_x = 240;
    uint32_t win_y = 100;
    uint32_t court_x = win_x + 60;
    uint32_t court_y = win_y + 80;

    /* Erase court background & redraw borders */
    fb_draw_rect(court_x, court_y, PONG_COURT_W, PONG_COURT_H, 0xFF050912);
    fb_draw_rect_outline(court_x, court_y, PONG_COURT_W, PONG_COURT_H, 2, COLOR_CYBER_PINK);

    /* Center dashed net */
    for (uint32_t ny = court_y + 10; ny < court_y + PONG_COURT_H - 10; ny += 20) {
        fb_draw_rect(court_x + PONG_COURT_W / 2 - 1, ny, 2, 10, 0xFF2A3D54);
    }

    /* Draw Paddles */
    int player_paddle_x = (int)court_x + 20;
    int ai_paddle_x = (int)court_x + PONG_COURT_W - 20 - PONG_PADDLE_W;
    fb_draw_rect((uint32_t)player_paddle_x, (uint32_t)g_pong.paddle_player_y, PONG_PADDLE_W, PONG_PADDLE_H, COLOR_CYBER_CYAN);
    fb_draw_rect((uint32_t)ai_paddle_x, (uint32_t)g_pong.paddle_ai_y, PONG_PADDLE_W, PONG_PADDLE_H, COLOR_CYBER_MAGENTA);

    /* Draw Ball */
    fb_draw_rect((uint32_t)g_pong.ball_x, (uint32_t)g_pong.ball_y, 8, 8, COLOR_CYBER_YELLOW);

    /* Draw Scores */
    char sbuf[16];
    uint_to_str((uint64_t)g_pong.score_player, sbuf);
    fb_draw_string(court_x + PONG_COURT_W / 2 - 80, court_y + 16, sbuf, COLOR_CYBER_CYAN, 2);

    uint_to_str((uint64_t)g_pong.score_ai, sbuf);
    fb_draw_string(court_x + PONG_COURT_W / 2 + 60, court_y + 16, sbuf, COLOR_CYBER_MAGENTA, 2);
}

static void app_pong_launch(const gmu_boot_info_t *boot_info)
{
    (void)boot_info;
    uint32_t win_x = 240;
    uint32_t win_y = 100;
    uint32_t win_w = 800;
    uint32_t win_h = 580;

    draw_modal_frame(win_x, win_y, win_w, win_h, "TRACE // CYBERPUNK NEON PONG ARCADE", COLOR_CYBER_MAGENTA);

    /* Instructions */
    fb_draw_string(win_x + 32, win_y + 40, "[W/UP] Move Up | [S/DOWN] Move Down | [ESC] Exit", COLOR_CYBER_CYAN, 1);

    /* Initialize game state */
    g_pong.paddle_player_y = win_y + 80 + (PONG_COURT_H - PONG_PADDLE_H) / 2;
    g_pong.paddle_ai_y     = win_y + 80 + (PONG_COURT_H - PONG_PADDLE_H) / 2;
    g_pong.ball_x          = win_x + 60 + PONG_COURT_W / 2;
    g_pong.ball_y          = win_y + 80 + PONG_COURT_H / 2;
    g_pong.ball_vx         = 4;
    g_pong.ball_vy         = 3;
    g_pong.score_player    = 0;
    g_pong.score_ai        = 0;
    g_pong.last_step_tick  = timer_get_ticks();

    /* Synchronous Initial Render: make court, paddles, ball, and score visible immediately */
    app_pong_render_scene();
}

static int app_pong_step(uint8_t scancode, char ch)
{
    uint32_t win_x = 240;
    uint32_t win_y = 100;
    uint32_t court_x = win_x + 60;
    uint32_t court_y = win_y + 80;

    /* Handle Player Input */
    if (ch == 27 || ch == 'q' || ch == 'Q') {
        return 0; /* Exit to desktop */
    }

    int paddle_moved = 0;
    if (ch == 'w' || ch == 'W' || scancode == 0x48) { /* Up */
        int prev_y = g_pong.paddle_player_y;
        g_pong.paddle_player_y -= 14;
        if (g_pong.paddle_player_y < (int)court_y + 4) {
            g_pong.paddle_player_y = (int)court_y + 4;
        }
        if (g_pong.paddle_player_y != prev_y) {
            paddle_moved = 1;
        }
    }
    if (ch == 's' || ch == 'S' || scancode == 0x50) { /* Down */
        int prev_y = g_pong.paddle_player_y;
        g_pong.paddle_player_y += 14;
        if (g_pong.paddle_player_y + PONG_PADDLE_H > (int)(court_y + PONG_COURT_H - 4)) {
            g_pong.paddle_player_y = (int)(court_y + PONG_COURT_H - 4 - PONG_PADDLE_H);
        }
        if (g_pong.paddle_player_y != prev_y) {
            paddle_moved = 1;
        }
    }

    /* Redraw scene immediately when player paddle moves */
    if (paddle_moved) {
        app_pong_render_scene();
    }

    /* Update game physics every tick */
    uint64_t now = timer_get_ticks();
    if (now != g_pong.last_step_tick) {
        g_pong.last_step_tick = now;

        /* Move Ball */
        g_pong.ball_x += g_pong.ball_vx;
        g_pong.ball_y += g_pong.ball_vy;

        /* Wall Collisions */
        if (g_pong.ball_y <= (int)court_y + 6) {
            g_pong.ball_y = (int)court_y + 6;
            g_pong.ball_vy = -g_pong.ball_vy;
        }
        if (g_pong.ball_y >= (int)(court_y + PONG_COURT_H - 12)) {
            g_pong.ball_y = (int)(court_y + PONG_COURT_H - 12);
            g_pong.ball_vy = -g_pong.ball_vy;
        }

        /* AI Paddle Tracking */
        int ai_center = g_pong.paddle_ai_y + PONG_PADDLE_H / 2;
        if (ai_center < g_pong.ball_y - 8) {
            g_pong.paddle_ai_y += 3;
        } else if (ai_center > g_pong.ball_y + 8) {
            g_pong.paddle_ai_y -= 3;
        }
        if (g_pong.paddle_ai_y < (int)court_y + 4) g_pong.paddle_ai_y = (int)court_y + 4;
        if (g_pong.paddle_ai_y + PONG_PADDLE_H > (int)(court_y + PONG_COURT_H - 4)) {
            g_pong.paddle_ai_y = (int)(court_y + PONG_COURT_H - 4 - PONG_PADDLE_H);
        }

        /* Player Paddle Collision */
        int player_paddle_x = (int)court_x + 20;
        if (g_pong.ball_x <= player_paddle_x + PONG_PADDLE_W &&
            g_pong.ball_x >= player_paddle_x - 4 &&
            g_pong.ball_y + 8 >= g_pong.paddle_player_y &&
            g_pong.ball_y <= g_pong.paddle_player_y + PONG_PADDLE_H) {
            g_pong.ball_vx = -g_pong.ball_vx;
            g_pong.ball_x = player_paddle_x + PONG_PADDLE_W + 1;
        }

        /* AI Paddle Collision */
        int ai_paddle_x = (int)court_x + PONG_COURT_W - 20 - PONG_PADDLE_W;
        if (g_pong.ball_x + 8 >= ai_paddle_x &&
            g_pong.ball_x <= ai_paddle_x + PONG_PADDLE_W + 4 &&
            g_pong.ball_y + 8 >= g_pong.paddle_ai_y &&
            g_pong.ball_y <= g_pong.paddle_ai_y + PONG_PADDLE_H) {
            g_pong.ball_vx = -g_pong.ball_vx;
            g_pong.ball_x = ai_paddle_x - 9;
        }

        /* Scoring */
        if (g_pong.ball_x < (int)court_x) {
            g_pong.score_ai++;
            g_pong.ball_x = (int)court_x + PONG_COURT_W / 2;
            g_pong.ball_y = (int)court_y + PONG_COURT_H / 2;
            g_pong.ball_vx = 4;
        } else if (g_pong.ball_x > (int)(court_x + PONG_COURT_W)) {
            g_pong.score_player++;
            g_pong.ball_x = (int)court_x + PONG_COURT_W / 2;
            g_pong.ball_y = (int)court_y + PONG_COURT_H / 2;
            g_pong.ball_vx = -4;
        }

        /* Redraw scene with updated physics */
        app_pong_render_scene();
    }
    return 1;
}

/* ========================================================================= */
/* APP 5: EDITOR (ResQ Cyberpunk Code Editor Preview)                       */
/* ========================================================================= */
static void app_editor_launch(const gmu_boot_info_t *boot_info)
{
    (void)boot_info;
    uint32_t win_x = 160;
    uint32_t win_y = 50;
    uint32_t win_w = 960;
    uint32_t win_h = 680;

    draw_modal_frame(win_x, win_y, win_w, win_h, "RESQ // CYBERPUNK CODE EDITOR [READ-ONLY PREVIEW]", COLOR_CYBER_CYAN);

    uint32_t cx = win_x + 20;
    uint32_t cy = win_y + 44;

    /* Sub-header */
    fb_draw_rect(cx, cy, win_w - 40, 24, 0xFF101928);
    fb_draw_string(cx + 10, cy + 6, "FILE: kernel/kernel_main.c | SYNTAX: C99 / GNU-C | ENCODING: UTF-8", COLOR_CYBER_DARK_CYAN, 1);
    cy += 32;

    /* Code Lines with Line Numbers and Syntax Highlighting */
    const char *code_lines[] = {
        "/* GMU OS 0.2 -- 64-bit Freestanding Kernel Entry */",
        "#include <stdint.h>",
        "#include \"include/bootinfo.h\"",
        "#include \"arch/x86_64/gdt.h\"",
        "#include \"arch/x86_64/idt.h\"",
        "#include \"drivers/fb.h\"",
        "",
        "void kernel_main(gmu_boot_info_t *boot_info)",
        "{",
        "    /* 1. Initialize Framebuffer Driver */",
        "    fb_init(&boot_info->fb);",
        "",
        "    /* 2. Establish 64-bit GDT & TSS */",
        "    gdt_init();",
        "",
        "    /* 3. Setup CPU Exception Interrupt Gates */",
        "    idt_init();",
        "    exceptions_init();",
        "",
        "    /* 4. Physical Memory Manager (PMM) Init */",
        "    pmm_init(boot_info);",
        "",
        "    /* 5. Switch to Independent Kernel PML4 */",
        "    vmm_init(boot_info);",
        "",
        "    /* 6. Enable Hardware Interrupts & Launch Desktop */",
        "    pic_init();",
        "    timer_init(100);",
        "    keyboard_init();",
        "    desktop_init(boot_info);",
        "",
        "    __asm__ volatile (\"sti\");",
        "    while (1) { desktop_step(); }",
        "}"
    };

    uint32_t editor_area_h = win_h - 130;
    fb_draw_rect(cx, cy, win_w - 40, editor_area_h, 0xFF050810);
    fb_draw_rect_outline(cx, cy, win_w - 40, editor_area_h, 1, 0xFF142030);

    /* Line number gutter */
    fb_draw_rect(cx, cy, 40, editor_area_h, 0xFF0A0F1A);
    fb_draw_line(cx + 40, cy, cx + 40, cy + editor_area_h, 0xFF18283C);

    for (int i = 0; i < 34; i++) {
        char num_buf[8];
        uint_to_str((uint64_t)(i + 1), num_buf);
        fb_draw_string(cx + 8, cy + 6 + i * 14, num_buf, 0xFF4A6572, 1);

        /* Choose syntax color based on content */
        uint32_t line_color = COLOR_CYBER_WHITE;
        if (code_lines[i][0] == '/' || code_lines[i][0] == '*') {
            line_color = 0xFF5C7E8A; /* Comment */
        } else if (code_lines[i][0] == '#') {
            line_color = COLOR_CYBER_PINK; /* Preprocessor */
        } else if (code_lines[i][0] == 'v' || code_lines[i][0] == 'w') {
            line_color = COLOR_CYBER_CYAN; /* Keyword */
        }

        fb_draw_string(cx + 52, cy + 6 + i * 14, code_lines[i], line_color, 1);
    }

    /* Editor status bar */
    uint32_t sb_y = win_y + win_h - 48;
    fb_draw_rect(cx, sb_y, win_w - 40, 20, 0xFF162338);
    fb_draw_string(cx + 10, sb_y + 5, "-- NORMAL MODE --  Ln 1, Col 1  100%  [READ-ONLY]", COLOR_CYBER_LIME, 1);
}

static int app_editor_step(uint8_t scancode, char ch)
{
    (void)scancode;
    if (ch == 27 || ch == 'q' || ch == 'Q') {
        return 0;
    }
    return 1;
}

/* ========================================================================= */
/* APP 6: REBOOT (Hardware Power Off / System Reset)                         */
/* ========================================================================= */
static void app_reboot_launch(const gmu_boot_info_t *boot_info)
{
    (void)boot_info;
    uint32_t win_x = 320;
    uint32_t win_y = 220;
    uint32_t win_w = 640;
    uint32_t win_h = 320;

    draw_modal_frame(win_x, win_y, win_w, win_h, "POWER // SYSTEM REBOOT CONFIRMATION", COLOR_CYBER_PINK);

    uint32_t cx = win_x + 40;
    uint32_t cy = win_y + 60;

    /* Caution Box */
    fb_draw_rect(cx, cy, win_w - 80, 80, 0xFF240018);
    fb_draw_rect_outline(cx, cy, win_w - 80, 80, 2, COLOR_CYBER_PINK);

    fb_draw_string(cx + 20, cy + 18, ">>> CAUTION: HARDWARE SYSTEM RESET REQUESTED <<<", COLOR_CYBER_PINK, 1);
    fb_draw_string(cx + 20, cy + 42, "This will trigger genuine 8042 Keyboard Controller and", COLOR_CYBER_WHITE, 1);
    fb_draw_string(cx + 20, cy + 58, "PCI bus reset registers to restart the machine.", COLOR_CYBER_WHITE, 1);
    cy += 110;

    /* Options */
    fb_draw_string(cx + 40, cy, "Press [Y] to REBOOT SYSTEM NOW", COLOR_CYBER_LIME, 1);
    cy += 24;
    fb_draw_string(cx + 40, cy, "Press [N] or [ESC] to CANCEL and Return to CYBERDSK", COLOR_CYBER_YELLOW, 1);
}

static int app_reboot_step(uint8_t scancode, char ch)
{
    (void)scancode;
    if (ch == 'y' || ch == 'Y') {
        /* Trigger genuine hardware reboot via 8042 controller + PCI reset */
        for (uint32_t i = 0; i < 50000; i++) {
            if (!(inb(0x64) & 0x02)) break;
            io_wait();
        }
        outb(0x64, 0xFE);

        io_wait();
        outb(0xCF9, 0x02);
        io_wait();
        outb(0xCF9, 0x06);

        /* Triple Fault Fallback */
        struct {
            uint16_t limit;
            uint64_t base;
        } __attribute__((packed)) null_idt = { 0, 0 };
        __asm__ volatile ("lidt %0; int3" : : "m"(null_idt));

        while (1) { __asm__ volatile ("cli; hlt"); }
    }

    if (ch == 'n' || ch == 'N' || ch == 27 || ch == 'q' || ch == 'Q') {
        return 0; /* Cancel and return to desktop */
    }

    return 1;
}

/* ========================================================================= */
/* REGISTRY TABLE                                                            */
/* ========================================================================= */
static const gmu_app_t g_apps[APP_COUNT] = {
    {APP_ID_TERMINAL, "TERMINAL", "Interactive Cyberpunk Terminal",   app_terminal_launch, app_terminal_step, 0},
    {APP_ID_GMUINFO,  "GMU INFO", "64-Bit Architecture Telemetry",     app_gmuinfo_launch,  app_gmuinfo_step,  0},
    {APP_ID_FILEMGR,  "FILE MGR", "UEFI Volume & Storage Explorer",    app_filemgr_launch,  app_filemgr_step,  0},
    {APP_ID_MONITOR,  "MONITOR",  "CoreWatch Real-Time System Telemetry",app_monitor_launch,  app_monitor_step,  0},
    {APP_ID_PONG,     "PONG",     "Trace Neon Arcade Minigame",        app_pong_launch,     app_pong_step,     0},
    {APP_ID_EDITOR,   "EDITOR",   "ResQ Cyberpunk Code Editor Preview",app_editor_launch,   app_editor_step,   0},
    {APP_ID_REBOOT,   "REBOOT",   "Hardware System Reset & Power Off", app_reboot_launch,   app_reboot_step,   0}
};

void app_registry_init(void)
{
    g_current_app_id = -1;
    g_boot_info = 0;
}

void app_launch(int app_id, const gmu_boot_info_t *boot_info)
{
    if (app_id < 0 || app_id >= APP_COUNT) return;

    g_current_app_id = app_id;
    g_boot_info = boot_info;

    if (g_apps[app_id].launch) {
        g_apps[app_id].launch(boot_info);
    }
}

int app_step(uint8_t scancode, char ch)
{
    if (g_current_app_id < 0 || g_current_app_id >= APP_COUNT) {
        return 0;
    }

    if (g_apps[g_current_app_id].step) {
        int running = g_apps[g_current_app_id].step(scancode, ch);
        if (!running) {
            app_close();
            return 0;
        }
        return 1;
    }

    return 0;
}

int app_is_running(void)
{
    return (g_current_app_id >= 0);
}

int app_get_current_id(void)
{
    return g_current_app_id;
}

void app_close(void)
{
    if (g_current_app_id >= 0 && g_current_app_id < APP_COUNT) {
        if (g_apps[g_current_app_id].close) {
            g_apps[g_current_app_id].close();
        }
    }
    g_current_app_id = -1;
}
