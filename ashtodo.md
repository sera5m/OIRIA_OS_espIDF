# Things only you can do

These are blocked on a decision, a build change, or hardware. The code around them is already in the tree.

## Filesystem

- [ ] **exFAT.** Detection works. Mount does not. In your ESP-IDF install, open `components/fatfs/src/ffconf.h` and set `#define FF_FS_EXFAT 1`. Rebuild the fatfs component. After that, a >32 GB card and a >4 GB file should mount. Until then the probe marks exFAT as raw.
- [ ] **LittleFS.** The component is not in `main/idf_component.yml`. If you want it: `idf.py add-dependency "joltwallet/littlefs^1.14"` and enable `CONFIG_LITTLEFS_SDMMC_SUPPORT`. Mount and format calls are already written; they no-op until the component is present.
- [ ] **ext4 write.** Read, directory list, and journal-dirty check work from raw sectors. Writing needs the lwext4 library copied into the tree and pointed at the block layer. See the note below. Do this only if you actually want to create or modify ext4 files on the watch.
- [ ] **USB host MSC.** The block ops are compiled. They return not-supported until the USB host MSC component is added and a stick is attached. Device-mode MSC (exposing the card to a PC) is a separate path and also needs the TinyUSB MSC config turned on.

## Hardware / boot

- [ ] Confirm a real SDXC card (>32 GB) enumerates and reports capacity. The driver claims it does. One card on the bench settles it.
- [ ] If you want the card to appear as a USB drive when plugged into a PC, enable TinyUSB MSC in menuconfig and decide the mutual-exclusion rule (local mount vs host mount). The claim/release functions exist.

## Not blocked on you

Probe, MBR/GPT walk, FAT mount, reformat (wipe and in-place), ext4 inspection, and the state machines are in the tree and do not need a decision.

---

## What "lwext4 vendored" means

lwext4 is a C library that implements ext2/ext3/ext4 for microcontrollers. It is not part of ESP-IDF. "Vendored" means we copy its source into this repo (usually under `third_party/lwext4`) instead of depending on a package manager or a system install.

Why vendor it:
- ESP-IDF has no ext4 component.
- The library is small and has no heavy dependencies.
- We need to point its block-device callbacks at our `fs_block` layer so it reads and writes through the same SD/USB path as everything else.

What you would actually do:
1. Clone https://github.com/gkostka/lwext4 into `third_party/lwext4`.
2. Add its sources to the CMake build.
3. Write a thin adapter that implements lwext4's `ext4_blockdev` using `fs_block_read` / `fs_block_write`.
4. Call its mount function when the probe says ext4.

Until that adapter exists, ext4 stays read-only analysis. That is intentional. Writing ext4 from a watch is optional; reading a Linux-formatted card is the useful part.

## Design and planning

- [ ] Make a Signalis-like UI moodboard to inform design patterns for the visual surface.
- [ ] Establish a master list with Grok of the improvements still needed to finish the project.
- [ ] **Expansion port spec (flagship feature).** Write `expansion_port_spec.md` before the board spin locks pins, and share it with the phone designer so both devices match. Cover: pinout (current J8: 3V3, GND, SDA, SCL, GPIO5, GPIO6; consider 8 pins with `INT` and `DET`), 3.3 V logic, 3V3 current budget, backfeed protection, GND mating first; port on its own I2C bus (`i2c_2`); dumb I2C sensors identified by read-only scan + chip ID register, never magic-byte writes; smart accessories identify over a UART hello + header (magic, version, vendor/product ID, capabilities, CRC); alternate modes (e.g. SPI) only when the accessory owns the whole port, with timeout/`DET` fallback to UART.

## Next board spin

- [ ] **Fuel gauge.** Bare MAX17048. I2C 0x36. Single cell. No sense resistor. Not on the current board.
- [ ] **Charge CE.** TP4056 CE pin to a GPIO. Active low. Policy stops charge at 95%.
- [ ] **Buzzer.** One GPIO. Beep on full.
- [ ] **LED.** GPIO 48. Yellow while charging. Off when full or idle. Red only on a fault, not on low battery.
- [ ] **LED breakout.** Through-hole pins on the onboard LED data line so a strip or more LEDs can plug in. Same GPIO 48 chain.

