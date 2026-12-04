#include "esp_err.h"
#include "dev_sm.h"
/*
 * USB serial probe. Why: the console is the rescue path. The table should
 * say it is present. How: UART0 is installed by the IDF console before we
 * run. Connection: hrs_usb_ser.h.
 */
static dev_sm_t s = DEV_SM_IDLE;
esp_err_t probe_usb_ser(void* ctx) {
    (void)ctx;
    s = DEV_SM_READY;
    return ESP_OK;
}
dev_sm_t usb_ser_state(void) { return s; }
