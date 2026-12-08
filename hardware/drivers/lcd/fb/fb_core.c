/*
 * fb_core.c - framebuffer ownership, dirty tracking, present/push handoff.
 * Generic layer, no panel code. Design and history: fb_notes.md.
 */
#include "fb_core.h"

#include <string.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char* TAG = "fb_core";

const fb_cfg_t fb_cfg_default = {
    .buffer_align       = 16,    /* 16 B: PIE 128-bit loads; see structs_fb.h */
    .run_merge_slack_px = 64,    /* about one window-set in pixel time at 40 MHz */
    .present_wait_ms    = 1000,  /* a full push is ~27 ms; 1 s = push task stuck */
};

_Static_assert(FB_DIRTY_BAND_PX * FB_DIRTY_BANDS >= SCREEN_W,
               "dirty bands must cover the screen width");
_Static_assert(SCREEN_W <= UINT16_MAX && SCREEN_H <= UINT16_MAX,
               "fb_run_t uses uint16_t coordinates");

uint16_t* framebuffer       = NULL;
uint16_t* framebuffer_front = NULL;

/* One mask word per row, one bit per column band. Written by any task with
   __atomic_fetch_or, consumed with __atomic_exchange_n in fb_present(). */
static uint32_t s_dirty[SCREEN_H];

/* Run list. Written by the token holder in present, read by the token
   holder in the sink. Never touched without the token. */
static fb_run_t   s_runs[FB_MAX_RUNS];
static uint16_t   s_n_runs = 0;
static fb_sink_fn s_pending_sink = NULL;

static fb_sink_fn s_sink = NULL;     /* __atomic load/store */
static bool       s_ready = false;   /* __atomic load/store */

static StaticSemaphore_t s_idle_buf;
static StaticSemaphore_t s_work_buf;
static SemaphoreHandle_t s_idle = NULL;   /* the push token */
static SemaphoreHandle_t s_work = NULL;   /* a frame is PENDING */

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static TickType_t ms_to_ticks(uint32_t ms)
{
    if (ms == UINT32_MAX) return portMAX_DELAY;
    TickType_t t = pdMS_TO_TICKS(ms);
    /* pdMS_TO_TICKS rounds down: at 100 Hz anything under 10 ms is 0, which
       would turn a wait into a poll. */
    if (ms > 0 && t == 0) t = 1;
    return t;
}

static inline uint32_t band_mask(int x0, int x1)
{
    const int b0 = x0 / FB_DIRTY_BAND_PX;
    const int b1 = x1 / FB_DIRTY_BAND_PX;
    const uint32_t hi = (b1 >= FB_DIRTY_BANDS - 1) ? 0xFFFFFFFFu : ((1u << (b1 + 1)) - 1u);
    return hi & (0xFFFFFFFFu << b0);
}

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

// ---------------------------------------------------------------------------
// Allocation
// ---------------------------------------------------------------------------

esp_err_t framebuffer_alloc(void)
{
    //static bool framebuffer_allocd = false;//initially to prevent double alloc, but now variable is used in multiple fns
    if (__atomic_load_n(&s_ready, __ATOMIC_ACQUIRE)) return ESP_OK;

    const size_t sz = (size_t)SCREEN_W * SCREEN_H * sizeof(uint16_t);
    const size_t al = fb_cfg_default.buffer_align;

    /* PSRAM only. The PSRAM heap has no MALLOC_CAP_DMA capability in IDF 5.x,
       so asking for SPIRAM | DMA returns NULL. DMA never reads these
       buffers directly: the panel driver gathers rows into internal staging
       buffers. */
    uint16_t* back  = (uint16_t*)heap_caps_aligned_alloc(al, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint16_t* front = (uint16_t*)heap_caps_aligned_alloc(al, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!back || !front) {
        /* No partial state: free whichever one succeeded. */
        if (back)  heap_caps_free(back);
        if (front) heap_caps_free(front);
        ESP_LOGE(TAG, "framebuffer allocation failed (2 x %u B PSRAM)", (unsigned)sz);
        return ESP_ERR_NO_MEM;
    }
    memset(back, 0, sz);
    memset(front, 0, sz);

    if (!s_idle) {
        s_idle = xSemaphoreCreateBinaryStatic(&s_idle_buf);
        s_work = xSemaphoreCreateBinaryStatic(&s_work_buf);
        xSemaphoreGive(s_idle);   /* token starts free */
    }

    framebuffer       = back;
    framebuffer_front = front;
    /* front is zero, the panel GRAM is unknown: send everything once. */
    fb_mark_all_dirty();
    __atomic_store_n(&s_ready, true, __ATOMIC_RELEASE);
    ESP_LOGI(TAG, "framebuffers allocated (back + front, %u KB total)", (unsigned)((sz * 2) / 1024));
    return ESP_OK;
}

esp_err_t framebuffer_delete(void)
{
    if (!__atomic_load_n(&s_ready, __ATOMIC_ACQUIRE)) {
        ESP_LOGI(TAG, "framebuffer is already deleted.");
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_idle, ms_to_ticks(fb_cfg_default.present_wait_ms)) != pdTRUE) {
        ESP_LOGE(TAG, "delete: push did not finish");
        return ESP_ERR_TIMEOUT;
    }
    __atomic_store_n(&s_ready, false, __ATOMIC_RELEASE);
    uint16_t* back  = framebuffer;
    uint16_t* front = framebuffer_front;
    framebuffer       = NULL;
    framebuffer_front = NULL;
    heap_caps_free(back);
    heap_caps_free(front);
    s_n_runs = 0;
    xSemaphoreGive(s_idle);
    //should free up memory if it's fucked up, that way we auto retry at least once
    //this feels like a bad idea
    /* (the old partial-free path is gone: framebuffer_alloc() never leaves
       one buffer allocated, so there is no half state to clean up here) */
    return ESP_OK;
}

bool fb_ready(void)
{
    return __atomic_load_n(&s_ready, __ATOMIC_ACQUIRE);
}

// ---------------------------------------------------------------------------
// Dirty marks
// ---------------------------------------------------------------------------

void fb_mark_rect_dirty(int x0, int y0, int x1, int y1)
{
    if (x0 > x1 || y0 > y1) return;
    x0 = imax(x0, 0);
    y0 = imax(y0, 0);
    x1 = imin(x1, SCREEN_W - 1);
    y1 = imin(y1, SCREEN_H - 1);
    if (x0 > x1 || y0 > y1) return;
    const uint32_t m = band_mask(x0, x1);
    for (int y = y0; y <= y1; ++y) {
        __atomic_fetch_or(&s_dirty[y], m, __ATOMIC_RELEASE);
    }
}

void fb_mark_rows_dirty(int y0, int y1)
{
    fb_mark_rect_dirty(0, y0, SCREEN_W - 1, y1);
}

void fb_mark_all_dirty(void)
{
    fb_mark_rect_dirty(0, 0, SCREEN_W - 1, SCREEN_H - 1);
}

static void remark_runs(const fb_run_t* runs, uint16_t n)
{
    for (uint16_t i = 0; i < n; ++i)
        fb_mark_rect_dirty(runs[i].x0, runs[i].y0, runs[i].x1, runs[i].y1);
}

// ---------------------------------------------------------------------------
// Present
// ---------------------------------------------------------------------------

esp_err_t fb_set_sink(fb_sink_fn sink)
{
    __atomic_store_n(&s_sink, sink, __ATOMIC_RELEASE);
    return ESP_OK;
}

/* Snapshot and clear the mask, then build runs. O(SCREEN_H). Consecutive
   dirty rows join one run while the union rectangle wastes at most
   run_merge_slack_px pixels. */
static uint16_t collect_runs(fb_run_t* runs)
{
    const int slack = fb_cfg_default.run_merge_slack_px;
    uint16_t n = 0;
    bool have = false;
    fb_run_t cur = {0, 0, 0, 0};

    for (int y = 0; y < SCREEN_H; ++y) {
        const uint32_t m = __atomic_exchange_n(&s_dirty[y], 0u, __ATOMIC_ACQ_REL);
        if (m == 0) {
            if (have) { runs[n++] = cur; have = false; }
            continue;
        }
        const int x0 = __builtin_ctz(m) * FB_DIRTY_BAND_PX;
        const int x1 = imin(SCREEN_W - 1,
                            (31 - __builtin_clz(m)) * FB_DIRTY_BAND_PX + FB_DIRTY_BAND_PX - 1);
        if (have) {
            const int ux0 = imin(cur.x0, x0);
            const int ux1 = imax(cur.x1, x1);
            const int uw  = ux1 - ux0 + 1;
            const int rw  = cur.x1 - cur.x0 + 1;
            const int rh  = cur.y1 - cur.y0 + 1;
            const int w   = x1 - x0 + 1;
            const int waste = (uw - rw) * rh + (uw - w);
            if (waste <= slack) {
                cur.x0 = (uint16_t)ux0;
                cur.x1 = (uint16_t)ux1;
                cur.y1 = (uint16_t)y;
                continue;
            }
            runs[n++] = cur;
        }
        cur.x0 = (uint16_t)x0;
        cur.y0 = (uint16_t)y;
        cur.x1 = (uint16_t)x1;
        cur.y1 = (uint16_t)y;
        have = true;
    }
    if (have) runs[n++] = cur;
    return n;
}

static void copy_runs_to_front(const fb_run_t* runs, uint16_t n)
{
    for (uint16_t i = 0; i < n; ++i) {
        const size_t bytes = (size_t)(runs[i].x1 - runs[i].x0 + 1) * sizeof(uint16_t);
        for (int y = runs[i].y0; y <= runs[i].y1; ++y) {
            const size_t off = (size_t)y * SCREEN_W + runs[i].x0;
            memcpy(framebuffer_front + off, framebuffer + off, bytes);
        }
    }
}

/* Takes the token and prepares a frame. On ESP_OK with *n_out > 0 the
   caller holds the token and must send and give it back. */
static esp_err_t present_prepare(fb_sink_fn* sink_out, uint16_t* n_out)
{
    *n_out = 0;
    if (!__atomic_load_n(&s_ready, __ATOMIC_ACQUIRE)) return ESP_ERR_INVALID_STATE;
    const fb_sink_fn sink = __atomic_load_n(&s_sink, __ATOMIC_ACQUIRE);
    if (!sink) return ESP_ERR_INVALID_STATE;   /* marks stay for later */

    if (xSemaphoreTake(s_idle, ms_to_ticks(fb_cfg_default.present_wait_ms)) != pdTRUE) {
        ESP_LOGW(TAG, "present: previous push still running after %u ms",
                 (unsigned)fb_cfg_default.present_wait_ms);
        return ESP_ERR_TIMEOUT;
    }
    const uint16_t n = collect_runs(s_runs);
    if (n == 0) {
        xSemaphoreGive(s_idle);
        return ESP_OK;
    }
    copy_runs_to_front(s_runs, n);
    s_n_runs = n;
    *sink_out = sink;
    *n_out = n;
    return ESP_OK;
}

esp_err_t fb_present(void)
{
    fb_sink_fn sink = NULL;
    uint16_t n = 0;
    const esp_err_t err = present_prepare(&sink, &n);
    if (err != ESP_OK || n == 0) return err;
    s_pending_sink = sink;
    xSemaphoreGive(s_work);   /* PENDING: the push task owns the token now */
    return ESP_OK;
}

esp_err_t fb_present_sync(void)
{
    fb_sink_fn sink = NULL;
    uint16_t n = 0;
    esp_err_t err = present_prepare(&sink, &n);
    if (err != ESP_OK || n == 0) return err;
    err = sink(framebuffer_front, s_runs, n);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "sync push failed: %s", esp_err_to_name(err));
        remark_runs(s_runs, n);
    }
    xSemaphoreGive(s_idle);
    return err;
}

esp_err_t fb_push_service(uint32_t wait_ms)
{
    if (!s_work) return ESP_ERR_INVALID_STATE;
    if (xSemaphoreTake(s_work, ms_to_ticks(wait_ms)) != pdTRUE) return ESP_ERR_TIMEOUT;
    esp_err_t err = s_pending_sink ? s_pending_sink(framebuffer_front, s_runs, s_n_runs)
                                   : ESP_ERR_INVALID_STATE;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "push failed: %s", esp_err_to_name(err));
        remark_runs(s_runs, s_n_runs);
    }
    xSemaphoreGive(s_idle);   /* back to IDLE */
    return err;
}

esp_err_t fb_front_acquire(uint32_t wait_ms)
{
    if (!__atomic_load_n(&s_ready, __ATOMIC_ACQUIRE)) return ESP_ERR_INVALID_STATE;
    return xSemaphoreTake(s_idle, ms_to_ticks(wait_ms)) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

void fb_front_release(void)
{
    if (s_idle) xSemaphoreGive(s_idle);
}
