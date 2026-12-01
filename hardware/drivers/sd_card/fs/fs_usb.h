/*
 * USB-C block device. Same ops as the SD path.
 * Host: MSC SCSI. Device: TinyUSB MSC exposing the card.
 * Local mount and host mount are mutually exclusive.
 */
#pragma once
#include "fs_block.h"

typedef enum {
    FS_USB_IDLE = 0,
    FS_USB_HOST_MOUNTED,    /* we mounted a stick */
    FS_USB_DEVICE_EXPOSED   /* PC has the card */
} fs_usb_state_t;

/* Host path. ctx is an opaque MSC handle supplied by the USB host stack. */
void fs_block_from_usb_host(fs_blockdev_t* out, void* msc_handle);

/* Device path. Returns false if the card is already mounted locally. */
bool fs_usb_device_claim(void);
void fs_usb_device_release(void);
fs_usb_state_t fs_usb_state(void);
