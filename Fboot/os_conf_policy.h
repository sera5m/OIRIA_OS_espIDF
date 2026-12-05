#pragma once
/*
 * Conf policy enums. Power mode, remote protocol, UART link role.
 * Live here so the conf parser does not own them.
 */
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    OS_POWER_NORMAL = 0,
    OS_POWER_DEEP_SLEEP,
    OS_POWER_STAY_AWAKE,
} os_power_mode_t;

typedef enum {
    OS_RC_PROTO_NONE = 0,
    OS_RC_PROTO_RSDOM,
    OS_RC_PROTO_UART_RAW,
} os_rc_proto_t;

typedef enum {
    OS_UART_CLIENT = 0,
    OS_UART_SERVER,
    OS_UART_PUPPET,
} os_uart_link_t;
