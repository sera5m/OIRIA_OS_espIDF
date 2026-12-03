#pragma once
#include "yapSys_enums.h"
#include <vector>
#include <cstdint>

typedef enum {
    SVC_RAW = 0,
    SVC_SIRRCS,
    SVC_IRC,
    SVC_EMAIL,
    SVC_SMS,
    SVC_DISCORD,
    SVC_COUNT
} msg_service_builtin_t;

typedef uint16_t msg_service_id_t;   //built-ins < SVC_COUNT, user ones >= SVC_COUNT

typedef struct {
    msg_service_id_t id;
    const char *name;
    const char *description;
    uint32_t transports;   //bitmask: (1u << COMM_LORA) | (1u << COMM_WIFI_STA) ...
} msg_service_info_t;

#define T(x) (1u << (x))

//built in, set at compile time
static const msg_service_info_t builtin_services[SVC_COUNT] = {
    [SVC_RAW]     = { SVC_RAW,     "raw",     "bytes to a device",        0xFFFFFFFFu },
    [SVC_SIRRCS]  = { SVC_SIRRCS,  "sirrcs",  "seras relay rich chat",    0xFFFFFFFFu },
    [SVC_IRC]     = { SVC_IRC,     "irc",     "internet relay chat",      T(COMM_WIFI_STA) | T(COMM_BLE) },
    [SVC_EMAIL]   = { SVC_EMAIL,   "email",   "smtp out, imap in",        T(COMM_WIFI_STA) | T(COMM_BLE) },
    [SVC_SMS]     = { SVC_SMS,     "sms",     "relayed via phone",        T(COMM_BLE) },
    [SVC_DISCORD] = { SVC_DISCORD, "discord", "webhook/bot",              T(COMM_WIFI_STA) | T(COMM_BLE) },
};

//user extensions, dynamic
static std::vector<msg_service_info_t> user_services;

msg_service_id_t msg_service_register(msg_service_info_t info) {
    info.id = SVC_COUNT + user_services.size();
    user_services.push_back(info);
    return info.id;
}

const msg_service_info_t *msg_service_get(msg_service_id_t id) {
    if (id < SVC_COUNT) return &builtin_services[id];
    id -= SVC_COUNT;
    return id < user_services.size() ? &user_services[id] : NULL;
}