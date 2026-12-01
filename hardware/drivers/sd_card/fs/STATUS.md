# Filesystem layer status

## Done
- Block device abstraction (`fs_block`). SD implements it. USB-C host can implement the same ops.
- MBR parse. GPT header + entry walk. Partition names.
- Probe: FAT12/16/32, exFAT, NTFS, ext4 signatures.
- Volume and card state machines.
- `fs_list` summary.
- ext4 superblock read (blocks, free, state, features, label).
- Boot scans and logs after the existing FAT mount.

## Still external
- **exFAT mount.** FatFs supports it. ESP-IDF hardcodes `FF_FS_EXFAT 0` in `components/fatfs/src/ffconf.h`. Patch that to 1 and rebuild the fatfs component. No menuconfig. Detection already works; mount will succeed once the flag is on.
- **LittleFS.** Add `joltwallet/esp_littlefs` via the component manager. Enable `CONFIG_LITTLEFS_SDMMC_SUPPORT`. Mount only when the probe matches. Format only on explicit command.
- **ext4 read/write.** Vendor `lwext4`. Point its block device callbacks at `fs_block`. Read-only first. Journal recovery is in the library.
- **USB-C.** ESP32-S3 USB OTG. Host: USB Host MSC gives a block device; implement `fs_block_ops_t`. Device: TinyUSB MSC can expose the SD card; enforce local-mounted XOR host-mounted.

## Rule
Never auto-format. Unknown or failed mounts stay raw.
