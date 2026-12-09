#include "boot_ui.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/fonts/font_avr_classics.h"
#include "hardware/drivers/abstraction_layers/al_scr.h"

/* Left edge of the boot log, and the box the detail line wraps in (from
   y 48 to just above the device lines at 72). */
#define BOOT_UI_X       4
#define BOOT_UI_WRAP_W  230
#define BOOT_UI_DETAIL_Y 48
#define BOOT_UI_DETAIL_H 22

#define C_BG    0x0000
#define C_GREEN 0x07E0
#define C_CYAN  0x07FF
#define C_WHITE 0xFFFF
#define C_GRAY  0x8410

static const char* TAG = "BOOT";
static bool panel_ready = false;

#define MAX_DEV_LINES 8
static char device_lines[MAX_DEV_LINES][40];
static int  device_count = 0;

void boot_ui_begin(void)
{
    panel_ready = true;
    device_count = 0;
    memset(device_lines, 0, sizeof(device_lines));
    fb_clear(C_BG);
    refreshScreen();
}

/* One boot-log line: the 6x8 font on C_BG blocks. */
/* TODO: unfuck this — boot stays on plain fb_draw_text, not a text block. */
static void boot_text(int x, int y, const char* s, uint16_t color, uint8_t size)
{
    fb_text_style_t st = fb_text_style(ft_AVR_classic_6x8, color);
    st.size = size;
    st.draw_bg = true;
    st.bg_color = C_BG;
    fb_draw_text(x, y, s, &st);
}

static void draw_panel(const char* stage, const char* detail, bool ok)
{
    if (!panel_ready) return;

    fb_clear(C_BG);

    boot_text(BOOT_UI_X, 6, "OIRIA OS", C_GREEN, 2);
    boot_text(BOOT_UI_X, 28, stage, C_CYAN, 1);

    // The detail wraps in its box (the wrap width was passed before but
    // not used, so a long detail ran off the right edge).
    if (detail && detail[0]) {
        fb_text_style_t st = fb_text_style(ft_AVR_classic_6x8, C_WHITE);
        st.draw_bg = true;
        st.bg_color = C_BG;
        fb_draw_text_box(BOOT_UI_X, BOOT_UI_DETAIL_Y, BOOT_UI_WRAP_W, BOOT_UI_DETAIL_H,
                         detail, strlen(detail), &st);
    }

    const char* st = ok ? "[OK]" : "[...]";
    uint16_t stcol = ok ? C_GREEN : C_GRAY;
    boot_text(170, 28, st, stcol, 1);

    for (int i = 0; i < device_count && i < MAX_DEV_LINES; ++i)
        boot_text(BOOT_UI_X, 72 + i * 14, device_lines[i], C_WHITE, 1);

    refreshScreen();
}

void boot_ui_stage(const char* stage, const char* detail, bool ok)
{
    if (detail && detail[0])
        ESP_LOGI(TAG, "%s  %s  %s", stage, detail, ok ? "[OK]" : "[...]");
    else
        ESP_LOGI(TAG, "%s  %s", stage, ok ? "[OK]" : "[...]");

    draw_panel(stage, detail, ok);
}

void boot_ui_scan_addr(uint8_t addr)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "0x%02X", addr);
    boot_ui_stage("[I2C PERIPHERALS]", buf, false);
}

void boot_ui_device_line(const char* line)
{
    if (!line || device_count >= MAX_DEV_LINES) return;
    strncpy(device_lines[device_count], line, 39);
    device_lines[device_count][39] = '\0';
    device_count++;
}
