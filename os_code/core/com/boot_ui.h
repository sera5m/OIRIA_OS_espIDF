#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Call once the framebuffer is allocated and the panel can be written. */
void boot_ui_begin(void);

/**
 * Show a boot stage on both serial and (if panel ready) the screen.
 * detail may be NULL.
 * ok = true draws [OK] in green; false draws [...] in gray.
 */
void boot_ui_stage(const char* stage, const char* detail, bool ok);

/** Rapid address update used by the I2C scan. Always serial + screen. */
void boot_ui_scan_addr(uint8_t addr);

/** Append a short device line to the vertical list shown under the stage. */
void boot_ui_device_line(const char* line);

#ifdef __cplusplus
}
#endif
