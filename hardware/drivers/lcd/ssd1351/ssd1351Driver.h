/* ssd1351Driver.h
 * SSD1351 128x128 RGB565 SPI panel driver. Panel only, same structure as
 * st7789v2: the framebuffer, dirty tracking and drawing come from
 * hardware/drivers/lcd/fb, and al_scr plugs ssd1351_send_runs in as the fb
 * sink. The framebuffer stays SCREEN_W x SCREEN_H; this panel shows the
 * top-left 128x128 (runs are cropped).
 * Not in the build (see main/CMakeLists.txt). README.md lists the panel
 * differences.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "hardware/drivers/generic/dev_sm.h"
#include "hardware/drivers/lcd/fb/structs_fb.h"
#include "structs_ssd1351.h"
#include "ssd1351_cmds.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SSD1351_W
#define SSD1351_W 128
#endif
#ifndef SSD1351_H
#define SSD1351_H 128
#endif

esp_err_t ssd1351_attach(void);
esp_err_t ssd1351_detach(void);
esp_err_t ssd1351_select(void);
esp_err_t ssd1351_init(void);
esp_err_t ssd1351_send_runs(const uint16_t* front, const fb_run_t* runs, uint16_t n_runs);
dev_sm_t  ssd1351_state(void);

#ifdef __cplusplus
}
#endif
