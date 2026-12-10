#include "yap_backend.h"
#include "hardware/drivers/lora/lora1262.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include <cstdlib>
#include <cstring>

static const char* TAG = "yap";

static char http_url[192];
static yap_rx_fn rx_fn;
static void* rx_user;

static uint8_t acc[1024];
static int acc_len;
static int acc_seq;
static int acc_count;

esp_err_t yap_set_http(const char* url)
{
    http_url[0] = 0;
    if (!url) return ESP_OK;
    if (strlen(url) >= sizeof(http_url)) return ESP_ERR_INVALID_SIZE;
    memcpy(http_url, url, strlen(url) + 1);
    return ESP_OK;
}

void yap_on_recv(yap_rx_fn fn, void* user)
{
    rx_fn = fn;
    rx_user = user;
}

static void deliver(msg_comm_type_t via, const uint8_t* frame, size_t n)
{
    if (rx_fn && frame && n) rx_fn(via, frame, n, rx_user);
}

static esp_err_t check_compat(msg_comm_type_t via, const yap_msg_t* msg)
{
    if (via <= COMM_NONE || via >= COMM_COUNT) return ESP_ERR_INVALID_ARG;
    for (int i = 0; i < msg->n; ++i) {
        OFV_Mode m = msg->parts[i].mode;
        uint8_t k;
        if ((unsigned)m >= OFV_COUNT) return ESP_ERR_INVALID_ARG;
        k = yap_compat[via][m];
        if (k == YAP_NO) {
            ESP_LOGW(TAG, "part %d refused on %d", i, (int)via);
            return ESP_ERR_NOT_SUPPORTED;
        }
        if (k == YAP_OVERRIDE && !msg->allow_override) return ESP_ERR_INVALID_STATE;
    }
    return ESP_OK;
}

static esp_err_t build(const yap_msg_t* msg, uint8_t** out, int* nout)
{
    yap_piece_t tmp[8];
    int n;
    int need;
    uint8_t* buf;
    if (!msg || msg->n <= 0 || !msg->parts) return ESP_ERR_INVALID_ARG;
    if (msg->n > 8) return ESP_ERR_INVALID_SIZE;
    for (int i = 0; i < msg->n; ++i) {
        tmp[i].name = msg->parts[i].name ? msg->parts[i].name : (i == 0 ? "body.md" : "att");
        tmp[i].data = msg->parts[i].data;
        tmp[i].len = msg->parts[i].len;
    }
    n = msg->n;
    need = 12;
    for (int i = 0; i < n; ++i) {
        need += 48 + (int)tmp[i].len;
    }
    if (need <= 0 || need > 48 * 1024) return ESP_ERR_INVALID_SIZE;
    buf = (uint8_t*)malloc((size_t)need);
    if (!buf) return ESP_ERR_NO_MEM;
    need = yap_frame(buf, (size_t)need, tmp, n);
    if (need < 0) { free(buf); return ESP_ERR_INVALID_ARG; }
    *out = buf;
    *nout = need;
    return ESP_OK;
}

static esp_err_t send_lora(const uint8_t* frame, int n)
{
    return yap_queue_lora(frame, n);
}

static esp_err_t send_http(const uint8_t* frame, int n)
{
    esp_http_client_config_t cfg = {};
    esp_http_client_handle_t c;
    esp_err_t e;
    if (!http_url[0]) return ESP_ERR_INVALID_STATE;
    cfg.url = http_url;
    cfg.timeout_ms = 15000;
    cfg.method = HTTP_METHOD_POST;
    c = esp_http_client_init(&cfg);
    if (!c) return ESP_FAIL;
    esp_http_client_set_header(c, "Content-Type", "application/octet-stream");
    e = esp_http_client_open(c, n);
    if (e == ESP_OK) {
        int wrote = esp_http_client_write(c, (const char*)frame, n);
        int status = -1;
        if (wrote == n) {
            esp_http_client_fetch_headers(c);
            status = esp_http_client_get_status_code(c);
        }
        if (wrote == n && status >= 200 && status < 300) {
            char reply[1024];
            int got = esp_http_client_read(c, reply, sizeof(reply));
            if (got > 0) deliver(COMM_WIFI_STA, (const uint8_t*)reply, (size_t)got);
        } else if (e == ESP_OK) {
            e = ESP_FAIL;
        }
        esp_http_client_close(c);
    }
    esp_http_client_cleanup(c);
    return e;
}

esp_err_t yap_send(msg_comm_type_t via, const yap_msg_t* msg)
{
    uint8_t* frame = nullptr;
    int n = 0;
    esp_err_t e;
    if (!msg) return ESP_ERR_INVALID_ARG;
    e = check_compat(via, msg);
    if (e != ESP_OK) return e;
    e = build(msg, &frame, &n);
    if (e != ESP_OK) return e;
    if (via == COMM_LORA) e = send_lora(frame, n);
    else if (via == COMM_WIFI_STA || via == COMM_WIFI_AP) e = send_http(frame, n);
    else e = ESP_ERR_NOT_SUPPORTED;
    free(frame);
    return e;
}

static void take_lora(const uint8_t* pkt, size_t n)
{
    int seq, count, chunk;
    if (n >= 4 && pkt[0] == 'Y' && pkt[1] == '1') {
        seq = pkt[2];
        count = pkt[3];
        chunk = (int)n - 4;
        if (count < 1 || seq >= count || chunk < 0) return;
        if (seq == 0) {
            acc_len = 0;
            acc_seq = 0;
            acc_count = count;
        }
        if (seq != acc_seq || count != acc_count) return;
        if (acc_len + chunk > (int)sizeof(acc)) {
            acc_seq = -1;
            return;
        }
        if (chunk) memcpy(acc + acc_len, pkt + 4, (size_t)chunk);
        acc_len += chunk;
        acc_seq++;
        if (acc_seq == acc_count) {
            deliver(COMM_LORA, acc, (size_t)acc_len);
            acc_seq = 0;
            acc_len = 0;
        }
        return;
    }
    deliver(COMM_LORA, pkt, n);
}

static uint8_t qframe[1024];
static int q_n;
static int q_seq;
static int q_count;
static int tx_armed;

esp_err_t yap_queue_lora(const uint8_t* frame, int n)
{
    int count;
    if (!frame || n <= 0) return ESP_ERR_INVALID_ARG;
    if (n > (int)sizeof(qframe)) return ESP_ERR_INVALID_SIZE;
    count = (n + 250) / 251;
    if (count < 1 || count > 255) return ESP_ERR_INVALID_SIZE;
    memcpy(qframe, frame, (size_t)n);
    q_n = n;
    q_seq = 0;
    q_count = count;
    tx_armed = 0;
    return ESP_OK;
}

int yap_tx_armed(void) { return tx_armed; }

void yap_lora_kick(void)
{
    int off, chunk;
    uint8_t pkt[255];
    if (tx_armed) {
        if (!lora1262_tx_done()) return;
        tx_armed = 0;
        q_seq++;
    }
    if (q_n > 0 && q_seq < q_count) {
        off = q_seq * 251;
        chunk = q_n - off;
        if (chunk > 251) chunk = 251;
        if (chunk < 0) chunk = 0;
        pkt[0] = 'Y';
        pkt[1] = '1';
        pkt[2] = (uint8_t)q_seq;
        pkt[3] = (uint8_t)q_count;
        if (chunk) memcpy(pkt + 4, qframe + off, (size_t)chunk);
        if (lora1262_send_arm(pkt, (size_t)(4 + chunk)) == ESP_OK)
            tx_armed = 1;
    }
    yap_poll();
}

esp_err_t yap_poll(void)
{
    uint8_t pkt[255];
    size_t got = 0;
    esp_err_t e = lora1262_poll(pkt, sizeof(pkt), &got);
    if (e == ESP_ERR_NOT_FOUND || e == ESP_ERR_INVALID_ARG || e == ESP_ERR_INVALID_STATE)
        return ESP_OK;
    if (e != ESP_OK) return e;
    if (got) take_lora(pkt, got);
    return ESP_OK;
}
