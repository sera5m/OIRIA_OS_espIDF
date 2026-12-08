#include "boot_ui.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/fonts/font_avr_classics.h"
#include "hardware/drivers/abstraction_layers/al_scr.h"

/* Left edge and wrap width (fb_draw_text maxTLen) of the boot log. */
#define BOOT_UI_X       4
#define BOOT_UI_WRAP_W  230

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

static void draw_panel(const char* stage, const char* detail, bool ok)
{
    if (!panel_ready) return;

    fb_clear(C_BG);

    fb_draw_text(0, BOOT_UI_X, 6, "OIRIA OS", C_GREEN, 2, 0, true, C_BG, BOOT_UI_WRAP_W, ft_AVR_classic_6x8);
    fb_draw_text(0, BOOT_UI_X, 28, stage, C_CYAN, 1, 0, true, C_BG, BOOT_UI_WRAP_W, ft_AVR_classic_6x8);

    if (detail && detail[0])
        fb_draw_text(0, BOOT_UI_X, 48, detail, C_WHITE, 1, 0, true, C_BG, BOOT_UI_WRAP_W, ft_AVR_classic_6x8);

    const char* st = ok ? "[OK]" : "[...]";
    uint16_t stcol = ok ? C_GREEN : C_GRAY;
    fb_draw_text(0, 170, 28, st, stcol, 1, 0, true, C_BG, 60, ft_AVR_classic_6x8);

    for (int i = 0; i < device_count && i < MAX_DEV_LINES; ++i)
        fb_draw_text(0, BOOT_UI_X, 72 + i * 14, device_lines[i], C_WHITE, 1, 0, true, C_BG, BOOT_UI_WRAP_W, ft_AVR_classic_6x8);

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
