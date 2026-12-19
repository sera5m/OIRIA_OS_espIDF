#pragma once
/* os.conf. The SD file wins as a whole. If it is missing or empty, the
   embedded factory file is used. Keys that are not in that file stay at
   the EnvConfig defaults. NVS is not a second copy of the file. */
#include "Fboot/os_conf_policy.h"
#include "os_code/core/com/boot_role.hpp"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    os_power_mode_t power_mode;
    bool            is_remote_control;
    os_rc_proto_t   rc_proto;
    os_uart_link_t  uart_link;
    bool            boot_role_set;
    boot_role_t     boot_role;
} os_conf_extras_t;

/* 1 if a file was parsed. bootRole in the file is ignored when a mode
   was already chosen this boot (menu or /bootseq). */
bool os_conf_load(const char* sd_path);
void os_conf_apply_power(void);
const os_conf_extras_t* os_conf_get(void);

#ifdef __cplusplus
}
#endif
