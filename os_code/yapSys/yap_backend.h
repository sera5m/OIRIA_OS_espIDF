#pragma once
/* Send and receive. Apps draw the screen and pick the output.
   This frames the body plus attachments and hands the bytes to the
   link that was selected. It does not open a window.
   LoRa and an HTTP POST are implemented. CC1101 is refused. */
#include "yap_frame.h"
#include "yapSys_enums.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char* name;
    const uint8_t* data;
    size_t len;
    OFV_Mode mode;             /* body is OFV_TXT. checked against yap_compat */
} yap_part_t;

typedef struct {
    const yap_part_t* parts;   /* [0] is the message, the rest are attachments */
    int n;
    int allow_override;        /* required when the matrix says YAP_OVERRIDE */
} yap_msg_t;

typedef void (*yap_rx_fn)(msg_comm_type_t via, const uint8_t* frame, size_t n, void* user);

/* URL used when the selected output is COMM_WIFI_STA or COMM_WIFI_AP.
   Copied. Pass null to clear. */
esp_err_t yap_set_http(const char* url);

/* ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE (override, or HTTP
   with no URL), ESP_ERR_INVALID_SIZE, or ESP_ERR_NOT_SUPPORTED. */
esp_err_t yap_send(msg_comm_type_t via, const yap_msg_t* msg);

void yap_on_recv(yap_rx_fn fn, void* user);
/* Pull one LoRa packet, if the radio has one, and deliver a full frame.
   No packet is ESP_OK. The radio not being up is ESP_OK. */
esp_err_t yap_poll(void);
/* Queue one LoRa frame. The periodic listener sends a single piece. */
esp_err_t yap_queue_lora(const uint8_t* frame, int n);
/* One piece if the radio is idle, then one receive poll. */
void yap_lora_kick(void);
int yap_tx_armed(void);

#ifdef __cplusplus
}
#endif
