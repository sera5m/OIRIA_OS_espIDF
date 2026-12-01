# Filesystem layer

## How it is built

One block device interface (`fs_block`). SD implements it. USB-C host and
device use the same ops. 64-bit LBA on the interface. All logs use tag `fs`.

Card state: absent → init → ready → removed.
Volume state: unprobed → probed → mounting → mounted → unmounted → error.
USB state: idle ↔ host-mounted ↔ device-exposed. Local and host mounts
are mutually exclusive.

Boot mounts FAT with the existing `esp_vfs_fat` path, then hands the card
to this layer. The layer scans partitions, probes filesystems, and records
access. It does not auto-format.

## What each filesystem does

**FAT32.** Existing `esp_vfs_fat_sdspi_mount`. POSIX through VFS. 4 GiB
per file. Card size is not limited by that.

**exFAT.** Same FatFs. ESP-IDF hardcodes `FF_FS_EXFAT 0`. Detection works.
Mount works after the patch in `exfat_patch.md`. If the flag is off, the
volume is marked raw.

**LittleFS.** Component `joltwallet/esp_littlefs` is listed. Mount only
when the probe matches. Format only on an explicit command. OIRIA-native,
not an interchange format.

**ext4.** `fs_ext4` reads the superblock and the root directory. State
(clean/errors), block count, label, and entry names. Full read/write is
lwext4; this is the analysis path. Write stays off by default.

**NTFS.** Detected. Raw only.

## Commands

Over the serial terminal:

- `/fs list` — capacity, table type, partitions, access.
- `/fs ext4` — superblock state and root entries for each ext4 partition.

## Large disks

Capacity comes from the card CSD or USB SCSI READ CAPACITY, as a 64-bit
byte count. SDXC works at the SDMMC layer. Files over 4 GiB need exFAT.

## Still external

- Patch `FF_FS_EXFAT` and rebuild to mount exFAT.
- Vendor lwext4 and point its callbacks at `fs_block` for full ext4.
- USB Host MSC: fill `fs_block_from_usb_host` ops when the stack is linked.
- USB Device MSC: call `fs_usb_device_claim` before exposing the card.
