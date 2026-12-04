/* hardware_auto_regtable.c — generated. Do not edit. */
#include "hardware_auto_regtable.h"
#include "esp_err.h"

/* Probe stubs. Weak so a real probe in the driver can override. */
__attribute__((weak)) esp_err_t ds3231_probe(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t ist8310_probe(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t lora1262_probe(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t pn532_probe(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_bma400(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_button(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_cst816(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_encoder(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_max30102(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_sd(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_st7789(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

__attribute__((weak)) esp_err_t probe_usb_ser(void* ctx) {
    (void)ctx;
    return ESP_ERR_NOT_FOUND;
}

const driver_reg_t g_hw_auto_registry[] = {
    { "ble", DEV_CLASS_WIRELESS, DEV_CRIT_OPTIONAL, "bt link", NULL, NULL }, /* hrs_ble.h */
    { "bma400", DEV_CLASS_SENSOR, DEV_CRIT_DEGRADED, "accel, shake wake", probe_bma400, NULL }, /* hrs_bma400.h */
    { "button", DEV_CLASS_INPUT, DEV_CRIT_DEGRADED, "menu button", probe_button, NULL }, /* hrs_button.h */
    { "cst816", DEV_CLASS_INPUT, DEV_CRIT_DEGRADED, "touch", probe_cst816, NULL }, /* hrs_cst816.h */
    { "ds3231", DEV_CLASS_SENSOR, DEV_CRIT_DEGRADED, "rtc", ds3231_probe, NULL }, /* hrs_ds3231.h */
    { "encoder", DEV_CLASS_INPUT, DEV_CRIT_DEGRADED, "knob", probe_encoder, NULL }, /* hrs_encoder.h */
    { "ist8310", DEV_CLASS_SENSOR, DEV_CRIT_OPTIONAL, "magnetometer", ist8310_probe, NULL }, /* hrs_ist8310.h */
    { "lora1262", DEV_CLASS_WIRELESS, DEV_CRIT_OPTIONAL, "lora radio", lora1262_probe, NULL }, /* hrs_lora.h */
    { "max30102", DEV_CLASS_SENSOR, DEV_CRIT_OPTIONAL, "hr, spo2", probe_max30102, NULL }, /* hrs_max30102.h */
    { "pn532", DEV_CLASS_OTHER, DEV_CRIT_OPTIONAL, "nfc", pn532_probe, NULL }, /* hrs_pn532.h */
    { "sd", DEV_CLASS_STORAGE, DEV_CRIT_DEGRADED, "microsd", probe_sd, NULL }, /* hrs_sd.h */
    { "st7789", DEV_CLASS_DISPLAY, DEV_CRIT_CRITICAL, "panel", probe_st7789, NULL }, /* hrs_st7789.h */
    { "usb_ser", DEV_CLASS_USB, DEV_CRIT_OPTIONAL, "serial console", probe_usb_ser, NULL }, /* hrs_usb_ser.h */
};
const int g_hw_auto_registry_count = 13;
