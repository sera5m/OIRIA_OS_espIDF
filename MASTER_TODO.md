# OIRIA OS — master finish list

Sectioned against the README services. Each item is an Android/Arch equivalent that is missing or incomplete. "Done enough for a demo" is noted where it is true.

---

## Window manager and graphics

Android equivalent: WindowManager + SurfaceFlinger. Arch equivalent: a compositor (sway/hyprland) plus a toolkit.

- [ ] Hit testing. Touch at (x,y) → which window, then which element. Cache of visible bounds per window, rebuilt on z-order change. Top window wins if the point is inside; otherwise walk down. Background hit does nothing.
- [ ] Touch support, broadly. CST816D is single-point. Treat it as pointer reposition + click. Double-tap on the same element is select. Pointer hides after 8 s. Double-tap window is 0.5 s.
- [ ] Focus vs hot-focus. Focused window is what receives input. Hot-focus is an on-screen keyboard or touchpad zone that intercepts points before they enter the normal path. Pressing an on-screen key does not move the focused window.
- [ ] On-screen keyboard. Reserved half of the screen (long axis). Rotates with the panel. Maps touch zones to keys / macros. Sets a flag so the input system discards the raw (x,y) while the zone is active.
- [ ] Toolbar as a Window subclass. Currently not. It should be a privileged window at a reserved layer.
- [ ] Layer 255 reserved for the OS. Confirm the sort is consistent (one direction, not two).
- [ ] Clip every widget draw to its window bounds.
- [ ] Color inversion. ST7789 has top/bottom reversed. Swap on color creation when the driver is inverse. `__builtin_bswap16` or the equivalent bitwise form.
- [ ] More fonts. Monospaced at several sizes. Cyberpunk-leaning if the license allows. Convert with the existing font tools.
- [ ] Icons. 16×16 and 32×32 BMP. Adafruit-style assets are fine. Taskbar and menu need them.
- [ ] Canvas widgets. Filled bars, circular bars, line charts. Canvas is underused. These are the primitives the health graph and the desktop want.
- [ ] Background patterns. Subtle, zoned redraw. Not a full-screen redraw for a pattern change.
- [ ] msvg in the DOM. `mwdom_shape_from_msvg` creates a `SHAPE_NGON` with the point list in `shape->data`. The n-gon draw in `lcDriver.c` is still a stub. Fill it so the points appear.
- [ ] WebP / SVG decode hooks. `webp_decode_file` and `svg_decode_file` are weak. Wire a single-header WebP decoder (tiny-webp or simplewebp) and nanosvg for SVG. msvg is the binary path; nanosvg is the XML path.
- [ ] DOM apply-to-LCD. Pack exists. The loop that turns a DomFrame into draws does not. Required for the second chip.
- [ ] Rendering efficiency. Dirty rows exist. Audit that widgets mark only their own rows. Avoid full-frame clears when only a bar moves.

---

## Desktop environment

Android equivalent: launcher + status bar + notification shade. Arch equivalent: a panel + a menu.

- [ ] Menu lists only apps that exist. It currently lists Settings, Remote, Wireless, Calc, Stopwatch, Timer. Those do not exist.
- [ ] Everyday apps that must exist: Settings, Calculator, Stopwatch, Timer, Notes or a simple text editor.
- [ ] Status / system panel. Battery, time, connection state. Privileged window, not a full app.
- [ ] Notifications. Local notify works. One path: alarm or timer → notification → screen or haptic. ULP alarm is a stub. No haptic driver is obvious.
- [ ] App switching. Focus is a pointer + highlight + layer. Confirm the user can move between apps without the menu.
- [ ] Screenshot. Framebuffer to a file on the microSD. One function.

---

## Input system

Android equivalent: InputManager + InputReader. Arch equivalent: libinput + evdev.

- [ ] Document the event path. Queue → `route_input_to_focused` → `receive_event_input`.
- [ ] Desktop peripheral support. USB HID host for a keyboard. The middle layer has notes; the path is not product.
- [ ] Acting as a programmable peripheral. Watch as a USB HID device to a computer. Macro keys, media keys, mouse. Rubber-ducky style is noted; make it a mode.
- [ ] Reading triggers from other local peripherals. Encoder and buttons exist. Add a path for an attached USB or BLE device to inject events.
- [ ] Multi-input send and source. One event can come from the encoder, the touch, or a phone. The queue should not care. Confirm the source is tagged.
- [ ] Translation between input types. Touch zone → key. Encoder → scroll. Phone packet → button. A small mapping table, not hard-coded in each app.
- [ ] Phone-as-input. Companion sends knob/button events over the link. The watch consumes them as normal events.
- [ ] On-screen HID flag. When a zone is an on-screen keyboard or touchpad, discard the raw (x,y) before it enters the standard path. The zone emits the translated event instead.

---

## rshell and runtime

Android equivalent: ActivityManager + PackageManager. Arch equivalent: systemd + a package manager, minus the mmu.

- [ ] Master tracks resources. Which app owns which pool, which pipe, which GPIO. The capability flags exist. The accounting does not.
- [ ] ELF loader is feature complete for desktop-developed apps. File picker, install directory, error when the ELF is bad. Symbols the app needs are exported. Capability checks at the call sites that are still open.
- [ ] Heavy task handoff. Companion already allows eval/dsp/build. Confirm a watch app can send a blob to the phone or PC, get a result, and continue. Confirm-per-item for fetch/push. Deny fs.delete, power.off, shell.
- [ ] Other device help. If a second chip is on the collective UART, or a phone is on the link, a task can be marked "offload" and the result returns on the same pipe.
- [ ] Pipe and DataItem. Either use them in one real app or stop advertising them as the data path.
- [ ] Performance. Step-limit sampling and the existing opt passes are fine. Profile the input task and the draw path before adding more.

---

## Scripting (Toplethos)

- [ ] Syscalls for the watch. The VM host needs real entries for DOM ops, sensor reads, file ops, and input injection. Stubs are not enough.
- [ ] Subsystem API updates. Every new capability (touch, msvg, fs mount) needs a host call the script can reach.
- [ ] On-device compile stays incomplete. Do not advertise it. Desktop compiles; watch runs bytecode.
- [ ] Desktop IDE stays separate. This repo consumes `.bvul`.

---

## Filesystem

Android equivalent: a storage volume with several mountable formats. Arch equivalent: a VFS with FAT, ext, and friends.

- [ ] FAT16/32 mount works. Keep it.
- [ ] exFAT. Requires an IDF rebuild with `FF_FS_EXFAT`. Needed for files over 4 GiB.
- [ ] LittleFS. Wrapper exists. Confirm mount and use.
- [ ] ext4. Superblock and journal check exist. Full write needs lwext4 vendored. Read-only is the default for unfamiliar formats.
- [ ] MBR and GPT. Probe without mount. `fs list` shows what is there.
- [ ] USB-C block device. TinyUSB MSC host/device. Same blockdev interface as the SD.
- [ ] Reformat. Wipe or in-place, task with halt at a chunk boundary. Done enough. Confirm it is reachable from a menu.
- [ ] Journal parse for ext4. Inode 8, clean/dirty state. Done enough for inspection.
- [ ] 1 MiB system partition on the on-device flash. For when there is no microSD and a small file must be stored. NVS is for config; this is for files.
- [ ] aria2. Not in the tree. A download client is useful for the controller claim. Low priority. A simple HTTP GET is enough first.
- [ ] No auto-format. Ever. Unsupported card is read-only analysis or a prompt.

---

## Sensors

- [ ] MAX30102. BPM and SpO2 work. Motion gate is a threshold. Die temp is not skin temp. Say so in the app.
- [ ] BMA400. Shake-to-wake works. Confirm on the shipping hardware.
- [ ] IST8310 magnetometer. BOM only. Driver does not exist.
- [ ] DS3231 RTC. BOM only. Driver does not exist.
- [ ] PN532 NFC. BOM only. Driver does not exist.
- [ ] Global sensor snapshot. `/sensor` should return real numbers, not zeros.
- [ ] Health app. Overview, graph, live session. Done enough. Export to the phone is the next step.

---

## Communication

This is under-established.

- [ ] Bluetooth. `CONFIG_BT_ENABLED` is unset. Autoconnect block is parsed only. Enable, advertise, connect, hold a link, sleep window with heartbeat.
- [ ] WiFi. Conf parser exists. A status screen does not. Connect, show IP, drop.
- [ ] USB. Serial monitor works. HID host and HID device do not. MSC host/device is a stub.
- [ ] LoRa. BOM only. No driver.
- [ ] Collective UART. RSDOM pack exists. Apply and the actual UART write are stubs. Hardware test before calling it supported.
- [ ] Companion link. USB terminal, capture, media packets, sleep window work. BLE connect is coded; the watch must advertise first.
- [ ] Remote config. Companion can set boot role and conf vars. Sensor read that returns real values is missing.

---

## Sleep, wake, heartbeat

- [ ] Wake reasons. Enum and priority exist. Confirm every path that can wake sets the right bit.
- [ ] ULP force-wake tag. Works. Confirm the BMA400 path on hardware.
- [ ] Sleep window. Companion can request it. Confirm the watch actually sleeps and wakes on the heartbeat.
- [ ] Heartbeat over BT. Required for the passive mode where the watch sleeps outside of the heartbeat. Not implemented.
- [ ] Boot order. Master-first is in. Rescue window is in. Confirm a bad conf does not brick the device.

---

## Base layer that makes an OS usable

- [ ] Settings app. Does not exist. Needed for conf vars, brightness, sleep, connections.
- [ ] Time. RTC or NTP. The clock app should not be wrong after a reboot.
- [ ] Battery. If the hardware has a fuel gauge, show it. If not, say so.
- [ ] File manager. File viewer exists. Confirm it can list, open, and delete on the SD.
- [ ] Installer. No app uploader in this repo. Desktop builder is implied by the README and is not here.
- [ ] Package catalog. oiria-index exists. Confirm a watch can pull an approved package.
- [ ] Logs. A place to read the last boot and the last error without a serial cable.

---

## Order

1. Touch hit testing and the on-screen keyboard. The UI is unusable without them.
2. Bluetooth advertise + connect + heartbeat. The companion is half-finished without it.
3. Settings app and the menu that only lists real apps.
4. Filesystem: exFAT and the 1 MiB system partition.
5. ELF loader that can install a desktop-built app.
6. Everything else.
