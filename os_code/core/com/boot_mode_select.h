#pragma once
// Early boot: wake-reason check + hold-menu mode select (BIOS-like) + serial rescue.
// Only the GPIO is touched unless the menu button is held or a serial command arrives.
// Chosen role is written to NVS so boot_role_resolve() picks it up.

#include "os_code/core/com/boot_role.hpp"
#include "ulp/wake_bits.h"
#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// wake_reason_t and WAKE_MSG_* live in ulp/wake_bits.h.
// The ULP writes those bits into its RTC byte. This struct is that byte
// plus the one primary the boot path acts on.

typedef struct {
    wake_reason_t primary;     // single best reason (enum above)
    uint32_t      reasons;     // bitmask above
    bool          force_wake;  // true if any reason should keep the CPU up
    uint8_t       ulp_raw;     // raw ULP wake_reason if available
} wake_check_t;

const char *wake_reason_name(wake_reason_t r);

// Call as early as possible, before boot_role_resolve().
wake_check_t boot_check_why_awake(void);
wake_check_t boot_get_last_wake(void);

// Poll the menu button (ENCODER0_SW / "sel") for ~200 ms.
bool boot_menu_button_held(void);

// If menu was held, run the minimal mode-select UI (LCD + encoder) and
// accept the same /bootseq commands over the console UART.
// If menu was not held, still listens briefly for a serial rescue command.
// Returns the role that should be used this boot (SOLO if nothing chosen).
boot_role_t boot_mode_select_if_held(void);

/* 1 if the menu or /bootseq picked a role this boot. That pick beats os.conf. */
int boot_role_was_chosen(void);
boot_role_t boot_role_chosen(void);

// Process one line of the early serial protocol (no leading whitespace).
// Returns true if the command requested an immediate role change / exit.
// Same text can later be fed to rshell.
bool boot_serial_handle_line(const char *line, boot_role_t *out_role);

#ifdef __cplusplus
}
#endif
