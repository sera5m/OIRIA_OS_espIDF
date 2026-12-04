

## What this is

Three faces. One firmware. Do not build a face until the one under it can be used.

| Face | Means | Done when |
|---|---|---|
| Watch | Time, health, notifications, a menu that only lists real apps | You wear it for a day and the missing apps are not in the menu |
| Tool | Flipper-shaped: signal gen, scope, USB HID, serial, file tools | You can open a tool, use it, save a capture, without a rebuild |
| Desk | Windows, a loader, a link to a PC or phone | You load an app from storage and it draws a window |

Short-term work serves Desk and Watch. Tool already has siggen and scope.

---

## Short-term, expanded

### 1. Storage

- [x] One door. `fs_api` open/read/write/close. Queue + mutex. One op at a time.
- [ ] ext4 behind the same door. `/ext4/...` opens through `fs_api`, not a second API.
- [ ] NTFS read behind the same door. `ntfs:` list exists. Read by path does not.
- [ ] Unmount on eject and shutdown. `fs_lwext4_unmount` is never called.
- [ ] exFAT. One IDF `ffconf.h` flag and a rebuild. Probe already sees it.
- [ ] Apps use `fs_api`, not raw `fopen`, for anything that may not be FAT.

### 2. App loader

- [ ] Replace "Load test_app" with a path from storage.
- [ ] File viewer or a loader app picks an ELF and calls the existing load path.
- [ ] Fail clean. Bad ELF unloads and returns to the menu. No reboot.
- [ ] Desktop builder is a separate repo. This repo only consumes the artifact.
- [ ] Menu stops listing Settings, Remote, Wireless, Calc, Stopwatch, Timer until they exist.

### 3. Screen

- [ ] Fonts beyond the one fallback. At least one small and one readable.
- [ ] Widgets that exist: bar, label, button. Used by one app, not only the canvas demo.
- [ ] Background that redraws dirty rows only. No full-frame fill per tick.
- [ ] Color swap lives in the driver. One flag. Callers pass normal RGB565.

### 4. Window environment

- [ ] Hit test. Visible-bounds cache. Top window wins. Background returns none.
- [ ] Parser. Measure cost on a real markup page. Cut the worst path.
- [ ] Modes. Normal (stack, focus raises). Tiling (split). Isolation (one window, rest hidden).
- [ ] A window can move and resize from input. Not only from code.
- [ ] Taskbar is a window. Icons or it is removed.

### 5. PC and phone

- [ ] USB serial. Works. Keep it.
- [ ] Android app. USB open works. Add the commands the watch already answers.
- [ ] BLE. Pair, hold, sleep with a heartbeat. `CONFIG_BT_ENABLED` is unset.
- [ ] Phone can set boot role and read a sensor. One command each.

### 6. Compat

- [ ] exFAT flag. Same as storage.
- [ ] Safe unmount. Same as storage.
- [ ] Git fetch. After the loader can use a pulled file. Not before.
- [ ] aria2 stays deferred.

---

# OIRIA OS — master finish list

Sectioned against the README services. Each item is an Android/Arch equivalent that is missing or incomplete. Sub-items are the concrete steps. "Done enough for a demo" is noted where it is true.

---

## Window manager and graphics

Android equivalent: WindowManager + SurfaceFlinger. Arch equivalent: a compositor (sway/hyprland) plus a toolkit.

### Hit testing

- [ ] Build a visible-bounds cache. On every z-order change, walk windows front to back and record the exposed (x1,y1,x2,y2) of each.
- [ ] Query function: `hit_test(x, y) -> (window_id, element_id)`. Top window that contains the point wins. If the point is outside every window, return background.
- [ ] Element hit. Once the window is known, walk its canvas shapes or DOM nodes in paint order and return the first whose bounds contain the point.
- [ ] Cache invalidation. Any `set_layer`, `SortWindowsByLayer`, window move, or window resize marks the cache dirty. Rebuild lazily on the next hit.
- [ ] Unit test with two overlapping windows. Confirm a point in the overlap hits the top one, and a point in the exposed part of the bottom one hits the bottom one.

### Touch

- [ ] CST816D driver. I2C read of the single touch point. Event-driven or polled. Confirm the chip reports one point only.
- [ ] Pointer model. Touch down repositions the pointer to the point. Touch up is a click if the point has not moved more than a deadzone.
- [ ] Double-tap. Two clicks within 0.5 s on the same element id are a select. After 0.5 s the first click is forgotten.
- [ ] Pointer hide. After 8 s with no touch, the pointer is not drawn. Next touch shows it again.
- [ ] Debug crosshair. Optional draw of the current point, gated on a conf var.
- [ ] Register the touch as an input device at boot if the chip is present. Absent chip is not an error.

### Focus and hot-focus

- [ ] Focused window is what receives the event. `set_focused_app` already raises and highlights. Confirm the input path only delivers to it.
- [ ] Hot-focus. A second pointer that tracks the on-screen keyboard or touchpad zone. It does not change the focused window.
- [ ] When a point lands in a hot-focus zone, the event is consumed by the zone and not delivered to the focused window.
- [ ] Unfocus clears highlight and drops the focused pointer. Hot-focus is independent.

### On-screen keyboard

- [ ] Reserve half the screen along the long axis. 0,0 to height, width/2. Rotate with the panel.
- [ ] Keyboard is a privileged system window. It owns its zone.
- [ ] Touch in the zone maps to a key or macro. The zone emits a key event. The raw (x,y) is discarded.
- [ ] Flag `isUsingOnscreenHID` so the input system knows to drop the raw point.
- [ ] Layout is a simple grid. Letters, numbers, backspace, enter. No prediction.

### Toolbar and layers

- [ ] Toolbar is a subclass of Window. It is created at boot and lives at a reserved layer.
- [ ] Layer 255 is the OS layer. Confirm the sort is one direction. Audit every place that assumes biggest-first or smallest-first.
- [ ] DOM layer direction matches the window manager. Fix any place that draws biggest-last when the rest draws biggest-first.

### Drawing correctness

- [ ] Clip every widget draw to its window bounds. A bar that extends past the window is cut.
- [ ] Color inversion. ST7789 has top/bottom reversed. On color creation, if the driver is inverse, swap with `__builtin_bswap16` or the bitwise form. The flag lives on the screen driver, not in each widget.
- [ ] SSD1351 path does not invert. Confirm the flag is off for it.

### Fonts and icons

- [ ] Monospaced fonts at 8, 12, 16 px. Convert with the existing font tools.
- [ ] One cyberpunk-leaning display font if the license allows. Fallback is the existing font.
- [ ] 16×16 and 32×32 BMP icons. Adafruit-style assets are fine. Menu and toolbar use them.
- [ ] Icon cache in PSRAM. Do not decode the BMP on every draw.

### Canvas widgets

- [ ] Filled horizontal bar. Value 0..1, color, bounds.
- [ ] Circular bar. Arc from 0 to value. Used for battery or progress.
- [ ] Line chart. Array of points, scaled to bounds. Used for the health graph.
- [ ] Pie or radial. Optional. Low priority.
- [ ] Canvas shape list is the source. Widgets add shapes; they do not draw pixels directly.

### Backgrounds and patterns

- [ ] Subtle background pattern. Grid, dots, or slanted lines. Drawn once into a buffer, blitted on dirty.
- [ ] Zoned redraw. Changing a pattern only marks the rows it covers.
- [ ] Panel for important elements. A solid or semi-transparent rect behind text so it stays readable over the pattern.

### Vector and image paths

- [ ] n-gon draw. `fb_ngon` in `lcDriver.c` is a stub. Fill it so a point list in `shape->data` is drawn. Fan triangulation is enough for convex.
- [ ] msvg path. `mwdom_shape_from_msvg` already creates the shape. Confirm the point list lands in `data` and the draw uses it.
- [ ] WebP. Wire a single-header decoder (tiny-webp or simplewebp) to `webp_decode_file`.
- [ ] SVG. Wire nanosvg to `svg_decode_file`. Rasterize to a temp buffer, then blit.
- [ ] msvg is the binary path. nanosvg is the XML path. Do not parse XML on the watch for icons.

### DOM and second chip

- [ ] `mwdom_apply`. A DomFrame becomes draws. Pack and parse exist. The apply loop does not.
- [ ] Collective UART write. `rs_coll_uart_write` is called. Confirm the driver is installed and the bytes leave.
- [ ] Puppet paints. A DomFrame from the tyrant appears on the puppet panel. Hardware test required.

### Rendering efficiency

- [ ] Audit dirty rows. Every widget marks only the rows it covers.
- [ ] No full-frame clear when only a bar moves.
- [ ] Double buffer and 45 fps cap stay. Do not raise the cap until the dirty path is proven.
- [ ] Profile one frame. Count rows pushed. If more than the dirty set, find the extra.

---

## Desktop environment

Android equivalent: launcher + status bar + notification shade. Arch equivalent: a panel + a menu.

### Menu

- [ ] Menu lists only apps that exist. Remove Settings, Remote, Wireless, Calc, Stopwatch, Timer from the list until they are real.
- [ ] Menu reads `list_registered_apps`. It does not hard-code names.
- [ ] Icon next to each name. Fallback is a generic glyph.

### Apps that must exist

- [ ] Settings. Conf vars, brightness, sleep timeout, connections, about.
- [ ] Calculator. Four functions, one line of input.
- [ ] Stopwatch. Start, stop, reset. One time shown.
- [ ] Timer. Set minutes, start, alert on zero.
- [ ] Notes. Simple text. Saves to SD or the system partition.

### System panel

- [ ] Privileged window, not a full app. Battery, time, connection state.
- [ ] Lives at the OS layer. Does not take focus.
- [ ] Updates on a slow tick. Does not redraw every frame.

### Notifications

- [ ] One path. Alarm or timer fires → notification object → screen or haptic.
- [ ] Local notify works. Confirm it draws.
- [ ] ULP alarm is a stub. Either implement or remove from the menu.
- [ ] Haptic. Confirm the hardware has a driver. If not, notifications are screen-only.

### Switching and screenshot

- [ ] User can move between apps without the menu. Encoder or a gesture changes focus.
- [ ] Screenshot. One function. Framebuffer to `/sdcard/shot_<n>.bmp`.

---

## Input system

Android equivalent: InputManager + InputReader. Arch equivalent: libinput + evdev.

### Event path

- [ ] Document. Queue → `route_input_to_focused` → `receive_event_input`. One page in the README or a comment at the top of the input handler.
- [ ] Source tag on every event. Encoder, button, touch, phone, USB. The consumer can ignore it.
- [ ] Multi-source. Two devices can inject in the same tick. The queue serializes them.

### Peripherals

- [ ] USB HID host. Keyboard attaches, keys become events. The middle layer notes are the start.
- [ ] Watch as HID device. Macro keys, media keys, mouse. A mode, not the default.
- [ ] Reading other local peripherals. An attached USB or BLE device can inject. The path is the same queue.
- [ ] Phone-as-input. Companion sends knob/button packets. The watch consumes them as events.

### Translation

- [ ] Mapping table. Touch zone → key. Encoder → scroll. Phone packet → button. Not hard-coded in each app.
- [ ] On-screen HID flag. When a zone is active, the raw (x,y) is dropped and the zone emits the translated event.
- [ ] Deadzone and debounce are conf vars. Defaults are the current values.

---

## rshell and runtime

Android equivalent: ActivityManager + PackageManager. Arch equivalent: systemd + a package manager, minus the mmu.

### Resources

- [ ] Master tracks. Which app owns which pool, which pipe, which GPIO. A table, not a comment.
- [ ] Capability checks at every remaining call site. GPIO, wireless, wake, SD.
- [ ] Unload drops the shared_ptr before `esp_elf_unload`. Confirm no use-after-free.

### ELF and apps

- [ ] File picker for ELF load. Not a hard-coded "Load test_app".
- [ ] Install directory. `/sdcard/apps` or the system partition.
- [ ] Error surface when the ELF is bad. A message, not a crash.
- [ ] Exported symbols. The app can call the documented host functions. List them.
- [ ] Desktop builder. The README implies one. It is not in this repo. Either add a stub or remove the claim.

### Offload

- [ ] Companion eval/dsp/build. Confirm a watch app can send a blob and get a result on a pipe.
- [ ] Confirm-per-item for fetch/push. Deny fs.delete, power.off, shell.
- [ ] Second chip offload. A task marked "offload" runs on the puppet if the collective link is up.
- [ ] Phone offload. Same pipe, different transport.

### Pipes and performance

- [ ] One real app uses Pipe and DataItem. Or stop advertising them.
- [ ] Profile the input task and the draw path. Note the numbers. Do not optimize before that.

---


## Kernel

The scheduler and the resource focus. rshell owns apps. The kernel owns who gets the CPU.

### Performance mode

- [ ] Performance mode. Kernel focuses high resources on only a single task, screen updates, and input. Other apps are paused or closed. Gaming mode. Enter and leave are explicit. Leaving restores the previous set.

---
## Scripting (Toplethos)

- [ ] Host syscalls. DOM ops, sensor reads, file ops, input injection. Real entries, not stubs.
- [ ] Every new capability gets a host call. Touch, msvg, fs mount, BT.
- [ ] On-device compile stays incomplete. Do not advertise it.
- [ ] Desktop IDE stays separate. This repo consumes `.bvul`.
- [ ] Bytecode load over UART. RSDOM_TYPE_VM is defined. Confirm a puppet can receive and run it.

---

## Filesystem

Android equivalent: a storage volume with several mountable formats. Arch equivalent: a VFS with FAT, ext, and friends.

### Formats

- [x] FAT16/32. Works. Keep the path.
- [ ] exFAT. External. Needs `FF_FS_EXFAT 1` in the IDF `ffconf.h` and a rebuild. Probe sees the signature.
- [x] LittleFS. Wrapper exists. Mount, write, read, unmount. System partition uses it.
- [x] ext4. Inspection path stays. Read/write mount is lwext4 at /ext4/.
- [x] MBR and GPT. Probe without mount. `fs list` shows partitions.
- [x] No auto-format. Unsupported card is read-only analysis or a prompt.

### Transports

- [x] SD. Mount, eject, poll. Done enough.
- [ ] USB-C block. External. Ops compile. Host MSC component is not linked. Returns not supported.
- [x] Reformat. Wipe path works. Reachable as `/fs reformat`. In-place is a stub.
- [x] Journal parse. ext4 inode 8, clean/dirty. Done enough for inspection.

### System partition

- [x] 1 MiB on the on-device flash. For when there is no microSD. `sys` partition in partitions.csv.
- [x] Mounted at a fixed path. `/sys`. LittleFS, from S_MEDIUM_HW.
- [x] Small files only. Config, a note, a script. Not media.
- [x] Survives a reflash of the app partition. `sys` is at 0x310000, after `factory`. An app reflash does not touch it. A partition-table flash does.

### Downloads

- [x] HTTP GET. One function. URL to a file on SD. `/fs get`.
- [x] aria2. Deferred. `/fs get` is the path.

---

## Sensors

- [ ] MAX30102. BPM and SpO2 work. Motion gate is a threshold. Die temp is not skin temp. Say so in the app.
- [ ] BMA400. Shake-to-wake works. Confirm on the shipping hardware with one recorded session.
- [ ] IST8310. BOM only. Driver does not exist. Write or drop from the BOM claim.
- [ ] DS3231. BOM only. Driver does not exist. Write or drop.
- [ ] PN532. BOM only. Driver does not exist. Write or drop.
- [ ] Global snapshot. `/sensor` returns real numbers. Not zeros.
- [ ] Health export. Phone can pull the RLE or the CSV. Dropdown of writers exists. Confirm one works end to end.

---

## Communication

This is under-established.

### Bluetooth

- [ ] `CONFIG_BT_ENABLED`. Set it.
- [ ] Advertise. Name, service UUID.
- [ ] Connect. Companion can pair and hold.
- [ ] Sleep window. Watch sleeps. Heartbeat keeps the link.
- [ ] Heartbeat. Periodic packet. Missed heartbeats drop the link cleanly.
- [ ] Autoconnect block. Currently parsed only. Make it do something or remove it.

### WiFi

- [ ] Conf parser exists. Status screen does not.
- [ ] Connect, show IP, drop. One screen.
- [ ] Scan. List SSIDs. Optional.

### USB

- [ ] Serial monitor works. Keep it.
- [ ] HID host. Keyboard.
- [ ] HID device. Watch as keyboard/mouse.
- [ ] MSC host/device. Block device for the filesystem layer.

### Others

- [ ] LoRa. BOM only. No driver. Do not promise it.
- [ ] Collective UART. RSDOM pack exists. Apply and the UART write are stubs. Hardware test before calling it supported.
- [ ] Companion. USB terminal, capture, media, sleep window work. BLE connect is coded. Watch must advertise first.
- [ ] Remote config. Companion sets boot role and conf vars. Sensor read returns real values.

---

## Sleep, wake, heartbeat

- [ ] Wake reasons. Enum and priority exist. Every path that can wake sets the right bit. Audit.
- [ ] ULP force-wake. Works. Confirm the BMA400 path on hardware.
- [ ] Sleep window. Companion can request it. Confirm the watch sleeps and wakes on the heartbeat.
- [ ] Heartbeat over BT. Required for passive mode. Not implemented.
- [ ] Boot order. Master-first is in. Rescue window is in. Confirm a bad conf does not brick. Serial rescue always available.
- [ ] Menu-held boot. LCD and encoder only. Confirm it still works.

---

## Base layer

- [ ] Settings app. Does not exist. Conf vars, brightness, sleep, connections, about.
- [ ] Time. RTC or NTP. Clock is not wrong after reboot.
- [ ] Battery. Fuel gauge if present. If not, say so.
- [ ] File manager. List, open, delete on SD. Confirm.
- [ ] Installer. No uploader in this repo. Desktop builder is implied. Either add or remove the claim.
- [ ] Package catalog. oiria-index exists. Confirm a watch can pull an approved package.
- [ ] Logs. Last boot and last error readable without a serial cable. A screen or a file.

---


## Boot system rework (dplbs)

Data-table polymorphic lean boot system. Ordered state machine. Merges /sss, ULP, boot reason, device table, serial rescue. See `os_code/core/com/BOOT_NOTES.md` for pre-rework inventory. Do not remove capabilities.

### Sequence (ordered states)

- [ ] S_DEBUG_TERM. Serial rescue ready immediately. `/bootseq` commands live. UART0 115200.
- [ ] S_TIME. RTC or uptime baseline. Clock not wrong after this state.
- [ ] S_ULP. `load_ulp`. Shared state (/sss) can read hour/minute/wake.
- [x] S_BOOT_REASON. `boot_check_why_awake`. Full record stored (primary, reasons, force, ulp_raw). stay_awake set on force. ULP force tag cleared after read.
- [ ] S_EMERGENCY_EXIT. Menu-held or `/bootseq` can abort to rescue. Master-first still holds.
- [ ] S_LIGHT_HW. Buses (I2C, SPI), encoders, input queue + task. Device table probes that need buses.
- [ ] S_SCREEN. Panel init. Critical. Failure → stay in rescue, do not continue to apps.
- [ ] S_TABLE_CHECK. Device table dump. Non-critical absences logged. Critical miss sets rescue.
- [ ] S_ROLE_RESOLVE. After table check. `boot_role_resolve`. May demote. Subsequent stages are role-aware. Apps start only if no rescue.
- [ ] Recovery options. When a critical device fails, list what is still alive (serial, screen if present, input if present) and offer the paths that work. Do not assume a screen.
- [ ] Default hardware detection. Probe decides the config if none is set. Bench if only screen and input answer. Shipping if the expected set answers. Handheld if the co-processor answers. Persist the choice.
- [ ] S_MEDIUM_HW. SD mount, conf load (fallback to NVS if no SD), notifications.
- [ ] S_HEAVY_HW. HR init, BLE start, other optional radios.
- [ ] S_OPTIONAL. Extra probes, virtual device registration (phone, second chip).

### Tables

- [ ] Hardware table: name, category, criticality, probe, roles that care.
- [ ] Per-role sequence table: SOLO, TYRANT, PUPPET. Ordered stage list.
- [ ] Runner: walk sequence for current role, consult device table, skip or rescue.

### Preserve

- [ ] Every current call remains reachable (see BOOT_NOTES.md capability list).
- [ ] Serial rescue always available.
- [ ] Master-first until role resolve.
- [ ] Device table add/find/dump.
- [ ] /sss, ULP force-wake, wake reason enum.

## Order

1. Touch hit testing and the on-screen keyboard. The UI is unusable without them.
2. Bluetooth advertise, connect, heartbeat. The companion is half-finished without it.
3. Settings app and a menu that only lists real apps.
4. Filesystem. exFAT and the 1 MiB system partition.
5. ELF loader that can install a desktop-built app.
6. Everything else.
