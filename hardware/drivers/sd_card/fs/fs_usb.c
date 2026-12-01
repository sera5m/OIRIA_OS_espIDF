#include "fs_usb.h"
#include "esp_log.h"

static const char* TAG = "fs";
static fs_usb_state_t s_usb = FS_USB_IDLE;

/* Host ops are filled when the USB host MSC stack is linked.
   Until then, reads return not supported. */
static esp_err_t usb_host_read(fs_blockdev_t* d, uint64_t lba, void* buf, size_t n)
{
    if (!d || !d->ctx || !buf) return ESP_ERR_INVALID_ARG;
    /* ctx is an esp_blockdev_handle_t from msc_host_get_blockdev when linked.
       Until the USB host MSC component is in the build, this returns not supported. */
#if defined(CONFIG_USB_HOST_MSC) || __has_include("msc_host.h")
    extern esp_err_t msc_block_read(void* h, uint64_t lba, void* buf, size_t n);
    return msc_block_read(d->ctx, lba, buf, n);
#else
    ESP_LOGW(TAG, "usb host MSC not in build");
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

static uint64_t usb_host_cap(fs_blockdev_t* d) { (void)d; return 0; }
static uint32_t usb_host_ss(fs_blockdev_t* d) { (void)d; return 512; }

static esp_err_t usb_host_write(fs_blockdev_t* d, uint64_t lba, const void* buf, size_t n)
{
    (void)d; (void)lba; (void)buf; (void)n;
    return ESP_ERR_NOT_SUPPORTED;
}
static esp_err_t usb_host_flush(fs_blockdev_t* d) { (void)d; return ESP_OK; }

static const fs_block_ops_t usb_host_ops = {
    .read = usb_host_read,
    .write = usb_host_write,
    .flush = usb_host_flush,
    .capacity_sectors = usb_host_cap,
    .sector_size = usb_host_ss,
};

void fs_block_from_usb_host(fs_blockdev_t* out, void* msc_handle)
{
    if (!out) return;
    out->ops = &usb_host_ops;
    out->ctx = msc_handle;
    out->name = "usb0";
    s_usb = FS_USB_HOST_MOUNTED;
    ESP_LOGI(TAG, "usb host blockdev attached");
}

bool fs_usb_device_claim(void)
{
    if (s_usb == FS_USB_HOST_MOUNTED) {
        ESP_LOGW(TAG, "cannot expose card while host is mounted");
        return false;
    }
    s_usb = FS_USB_DEVICE_EXPOSED;
    ESP_LOGI(TAG, "card claimed by USB device MSC");
    return true;
}

void fs_usb_device_release(void)
{
    if (s_usb == FS_USB_DEVICE_EXPOSED) {
        s_usb = FS_USB_IDLE;
        ESP_LOGI(TAG, "USB device MSC released");
    }
}

fs_usb_state_t fs_usb_state(void) { return s_usb; }
