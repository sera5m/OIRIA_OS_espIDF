#include "hw_report.h"
#include "device_table.h"
#include "esp_log.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/fonts/font_basic_types.h"
#include <stdio.h>

/*
 * One report. Serial and LCD. Same lists the check returned.
 * Why both: the bench is a serial monitor. The device is a screen.
 */
static const char* TAG = "hw";

/* One report line: the 6x8 font, no background. */
/* TODO: unfuck this — boot report stays on plain fb_draw_text, not a text block. */
static void report_line(int y, const char* s, uint16_t color)
{
    const fb_text_style_t st = fb_text_style(ft_AVR_classic_6x8, color);
    fb_draw_text(4, y, s, &st);
}

void hw_report(void) {
    const char* degraded[16];
    const char* critical[16];
    int nd = 0, nc = 0;
    device_table_check_full(degraded, &nd, critical, &nc, 16);

    printf("\r\n--- hardware ---\r\n");
    printf("ok: %d present\r\n", g_device_table_count - nd - nc);
    for (int i = 0; i < nd; ++i) printf("degraded: %s\r\n", degraded[i]);
    for (int i = 0; i < nc; ++i) printf("critical: %s\r\n", critical[i]);
    if (!nd && !nc) printf("all present\r\n");
    printf("---\r\n");

    int y = 4;
    report_line(y, "hardware", 0xFFFF);
    y += 12;
    if (!nd && !nc) {
        report_line(y, "all present", 0x07E0);
        return;
    }
    for (int i = 0; i < nc && y < 220; ++i, y += 10) {
        char line[24];
        snprintf(line, sizeof(line), "! %s", critical[i]);
        report_line(y, line, 0xF800);
    }
    for (int i = 0; i < nd && y < 220; ++i, y += 10) {
        char line[24];
        snprintf(line, sizeof(line), "~ %s", degraded[i]);
        report_line(y, line, 0xFFE0);
    }
}
