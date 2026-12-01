# exFAT enable

ESP-IDF FatFs supports exFAT but hardcodes it off.

1. Edit `$IDF_PATH/components/fatfs/src/ffconf.h`.
2. Change `#define FF_FS_EXFAT 0` to `#define FF_FS_EXFAT 1`.
3. Rebuild the fatfs component (`idf.py fullclean && idf.py build`).

No menuconfig option exists. After the patch, `esp_vfs_fat_sdspi_mount`
mounts exFAT volumes. Detection already works without the patch;
mount falls back to raw if the flag is off.

License: review Microsoft exFAT terms for your distribution.
