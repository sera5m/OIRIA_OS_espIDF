# Filesystem layer

## Real today

- **FAT12/16/32.** Mount and format through `esp_vfs_fat`. POSIX via VFS.
- **Probe.** FAT, exFAT, NTFS, ext4 signatures. No mount required.
- **MBR and GPT.** Full entry walk.
- **ext4 read.** Superblock, root directory, journal inode and dirty flag.
- **Reformat.** Explicit. Wipe path formats FAT. In-place path stages the
  lower half to the upper half in PSRAM chunks, formats, copies back.
  Halt checked between chunks.
- **USB.** Host blockdev ops are compiled. They call the MSC reader when
  the component is present; otherwise they return not supported.
  Device claim/release enforces mutual exclusion with host mount.
- **LittleFS.** Mount and format when the component is in the build.

## Still external

- **exFAT mount.** Needs `FF_FS_EXFAT 1` in the IDF fatfs `ffconf.h`.
- **ext4 write.** Needs lwext4 pointed at `fs_block`.
- **USB host MSC component.** Not in `idf_component.yml` yet. Ops are ready.

## Rules

- No auto-format on the boot path.
- Reformat checks the probed type before it runs.
- Unknown filesystems stay raw.
