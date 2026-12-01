# Filesystem layer

## Real today

- **FAT12/16/32.** `esp_vfs_fat_sdspi_mount` in boot. POSIX via VFS.
  `fs_mount_first` records the mount; it does not pretend to mount.
- **Probe.** Signatures for FAT, exFAT, NTFS, ext4. No mount required.
- **MBR and GPT.** Partition table parse, including GPT entry walk.
- **ext4 read.** Superblock and root directory listing from raw sectors.
  No write. No journal replay.
- **Unmount.** Calls `esp_vfs_fat_sdcard_unmount`.
- **Reformat.** Explicit only. Refuses unless probed type matches and
  target is FAT12/16/32. Uses the FatFs formatter. Preserve path refused.

## Requires a build change

- **exFAT.** Detection works. Mount needs `#define FF_FS_EXFAT 1` in
  the IDF fatfs `ffconf.h` and a rebuild. Until then, marked raw.
- **LittleFS.** `joltwallet/littlefs` is in `idf_component.yml`.
  `fs_littlefs_mount` calls it when the header is present. Format is
  explicit. Not an interchange format.

## Not linked

- **ext4 write / journal.** Needs lwext4 vendored and pointed at
  `fs_block`. Read path is the analysis tool.
- **USB host MSC.** Ops return `ESP_ERR_NOT_SUPPORTED`. No writes.
- **NTFS.** Detected. Raw only.

## Rules

- No auto-format. `format_if_mount_failed` is false on the boot path.
- Reformat is a separate call and checks the probed type first.
- Unknown filesystems stay raw.
