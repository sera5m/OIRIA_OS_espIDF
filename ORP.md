# .orp

An app package. One file. No compression.

```
ORP1                  4
fmt_ver, flags        4
perms                 128
  caps                AppCapability bits
  hw                  ORP_HW_* device bits
  name[32]
  ver[16]
  dev[32]
reserved              64
elf_off, elf_len
assets_off, assets_len
info_off, info_len
prereq_off            offset inside assets, 0 if none
```

Little-endian. The ELF is a Xtensa ELF from `project_elf`. The assets are raw.

Only `.orp` is fetched. The watch streams it to the SD card in 4 KB chunks.

Catalog: `https://raw.githubusercontent.com/sera5m/oiria-index/main/approved/<name>.orp`

Pack: `python3 desktop/orp_pack.py app.elf assets.bin MyApp`
