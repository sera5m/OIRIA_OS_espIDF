# OIRIA OS — master finish list

One device. One boot, one storage, one input path, one window environment, one link to a PC or phone. A watch face, a signal tool, and a desktop-like window are apps on that device. They are not separate products. Completing a subsystem means every app can use it.

Each section below is what it takes to finish that subsystem. Items already done are marked. Vague lines are replaced with the actual work.

Spec for the three foundations (drivers and kernel gaps, kernel rework, loader and builder): [SPEC_FOUNDATION.md](SPEC_FOUNDATION.md). That file is unchanged; its actionable items are folded into this checklist.

This file is the single finish list. It merges the old master finish list, PROJECT_PLAN.md (written 2026-11-27), RELEASE_TODO.md (written 2026-11-27), and stuff i want to do.txt (updated 2026-11-12). Board respin items stay in [BOARD_REVISION_TODO.md](BOARD_REVISION_TODO.md).

How to read it:

- `- [x]` / `- [ ]` states are kept as they were in the source.
- **must** / **should** / **later** marks are the release cut from RELEASE_TODO.md. **must** blocks a release. **should** is needed for the dual wearable/controller claim. **later** is real, but not for that cut.
- Wishlist / someday is at the end. Those came from stuff i want to do.txt and from "add later" lists. They are not release blockers.
- Where two source docs disagree, both wordings are kept and marked `<!-- CONFLICT: ... -->`.

---

## Landed

Work that is in the tree. Not a claim it has been run on hardware.

- Storage door. `fs_api` queue and mutex. `/ext4/` behind it. NTFS dropped.
- Drivers registered. DS3231, IST8310, PN532, LoRa1262 have real protocols and an `hrs_` row. Encoder, button, USB serial have probes.
- Motion. Background steps, tilt, which-way-up. Rate and range with an owner lock.
- NFC. Classic and Ultralight read/write. `.nfc` is `OFV_NFC`. DESFire is not handled.
- LoRa. Messenger base on SPI2. TCXO, PA config, image cal, IRQ map. Compared to RadioLib. Not run.
- Touch. CST816 gesture byte drives the virtual mouse. Single, double, long, swipe.
- Sensor tests. A file next to each untested driver. `/sensortest` runs them. Absent is a skip.

Already recorded as done in stuff i want to do.txt (updated 2026-11-12):

- BMA400 accel driver: modular state machine, probe 0x14/0x15, CHIPID 0x90, ±1.8 g shake-to-wake on INT1, arm ESP32 light-sleep GPIO wake.
- Wake system: wake_reason_t enum (unknown, buttonpush, sensorping, genericInterrupt, power_restored, timer, alarm, periodic, ulp, force). Bitmask still carries multiples. Priority picker for primary.
- BMA force-wake tag: bma400_tag_shake_wake() → RTC force_tag (ULP_WAKE_SHAKE | ULP_WAKE_FORCE). ULP consumes it into wake_reason.
- Early boot: master-first (SOLO until after rescue window), then demote. Menu-held LCD+encoder mode select. Serial /bootseq rescue on UART0. Short listen window even if button not held.
- SSD1351 SPI driver (double FB, dirty rows, chunked push).
- Window highlight border gated on window_highlighted; focus raises layer.
- Vulcan IDE / VM port work already on main (separate from this list).
- Heart rate path (2026-11-11/12): MAX30102 PBA + SpO2, motion gate, hr_metrics passive log (128→8, 5-min RLE, NVS + SD), hr_live session (RAM ring, ENTER writes /sdcard/hr/session_<n>.rle, BACK discards), hr_profile bands + RMSSD, HealthApp overview / graph / live.

UI framework started 2026-11-15 (stuff i want to do.txt). Next items from that note are under Window manager.

- Color byte-swap lives in the ST7789 driver (lcd_byteswap flag, lcd_color() on write, lcd_swap_buffer for bulk). Default true.
- Styles: ui_style_t, dark theme, focus variant. Real uint16_t.
- Fonts: ui_font() picks the existing 6x8 or 8x16.
- Widgets: ui_label, ui_bar (fill fraction), ui_button (focus state). Sit on the existing fb_* primitives. Window manager unchanged.

---

## Inventory (PROJECT_PLAN.md, 2026-11-27)

Written 2026-11-27 as if taking the project over. Inventory first, then the work. This is not a release gate. It is the map of what exists, what is missing, and what has to be built before this is a managed project instead of a pile of experiments.

<!-- CONFLICT: This inventory is a 2026-11-27 snapshot. Later master-list updates mark SettingsApp as registered, and mark DS3231, IST8310, PN532, LoRa1262, and CST816 touch as landed in the tree (not necessarily run on hardware). The snapshot wording is kept below. See also Sensors and drivers, and Desktop environment. -->

### Apps that exist and register themselves

| Name | Path | In menu | In CMake | State |
|---|---|---|---|---|
| WatchApp | applications/watch | yes | yes | face, alarms, ULP time push. Markup text. |
| MenuApp | applications/menu | (launcher) | yes | static menus. Several entries point at apps that do not exist. |
| HealthApp | applications/health | yes | yes | overview / graph / live. SetText. Sensors work. |
| FileViewerApp | applications/fileviewer | yes | yes | SD listing. Remounts if missing. |
| BrowserApp | applications/browser | yes | yes | HTML-to-markup. Offline help. Not a real browser. |
| Game2048App | applications/2048 | Games | yes | playable |
| PongApp | applications/pong | Games | yes | playable |
| SnakeApp | applications/snake | Games | yes | playable |
| SigGenApp | applications/siggen | Utilities | yes | signal gen, see SIGGEN.md |
| ScopeApp | applications/scope | Utilities | yes | scope view |
| ToplethosApp | applications/toplethosApp | Utilities | yes | VM console |

That is 11 registered apps. Three of them are games.

### Apps the menu lists that do not exist

- SettingsApp
- RemoteApp
- WirelessApp
- CalcApp
- StopwatchApp
- TimerApp

Selecting these logs "App not registered" and does nothing.

<!-- CONFLICT: Base layer below marks Settings app done (registered, time / link state / about). The Desktop section still has an open Settings item with a broader feature list. This inventory lists SettingsApp as missing. -->

### Code that exists but is not an app

- toolkit/RemoteKeyboard (rubber ducky). Not in CMake. Not registered. hostusb/todo.txt still lists it.
- discord/discord_rpc.cpp. In CMake. Not an app. A side feature with no UI.
- siglab/trace_plot.hpp. Header only.

### Tooling that the README implies and that is not here

- **App uploader.** README points at https://github.com/sera5m/oiria-index for submitting apps. That repo is a catalog (pending/approved/rejected). There is no tool in this tree that packages an app, uploads it, or installs it on a watch.
- **ELF loader.** rshell_elif_link.cpp can load an ELF from a path. The menu entry is "Load test_app" — a hardcoded name, not a file picker. No build step produces an ELF the watch can load.
- **Desktop builder.** desktop/README.md says the GTK IDE is not part of this repo and lives at https://github.com/sera5m/toplethos-ide. desktop/toplethos_ide/ is a leftover overlay (toplethos_ide.py, toplethos_run.py, companion.py). It is not the builder. There is no command in this repo that takes app source and emits a loadable artifact.
- **Companion app.** https://github.com/sera5m/android_smartlink_app exists. USB works. BLE connect is written but the watch does not advertise because CONFIG_BT_ENABLED is unset in the committed sdkconfig.

### OS subsystems (what is actually in the tree)

- **Boot** (core/com/boot_mode_select.c, boot_role). Master-first, menu-held mode select, /bootseq serial rescue. Works for cold boot.
- **Power.** BMA400 shake-wake and ULP tags exist. app_main forces light_sleep_enable = false. No idle policy.
- **WindowManager** (window_env/MWenv). Compositor, dirty rows, 45 fps. Works.
- **UI framework** (window_env/ui). ui_widget tree, styles, fonts. No app uses it. Everything is SetText markup.
- **DOM** (mwenv_dom, rs_dom_link). Pack and parse. No apply-to-LCD. UART TX/RX start is stubbed in places.
- **Input** (middle_layer/input). Encoder and buttons. No keyboard, mouse, touch, or phone-as-input.
- **rshell** (core/rShell). App lifecycle, focus, pipes, DataItem, pump skeleton. Capabilities declared; some checks landed (GPIO, wireless, wake). ELF load exists but is not a product path.
- **Streams.** DataPool, InterProcessPipe, InterDevicePipe, PoolRing. CBOR sink logs and drops. Pump routing incomplete.
- **Notifications** (notification_sys). Local alerts. ULP alarm stubs.
- **VM** (rs_vm). Interpreter in firmware (RSVM_IN_FIRMWARE=1). No JIT. Desktop AOT is elsewhere.
- **Sensors.** BMA400 driver (shake-wake). MAX30102 + hr_metrics + hr_live + hr_profile. /sensor command replies "na" because devices are not global.
- **Display drivers.** ST7789v2 (primary), SSD1351 (added). fb_circle and fb_triangle are stubs.
- **Storage.** SD driver. File viewer. HR log flushes to /sdcard/hr.
- **Wireless.** WiFi autoconnect parser. BT code present, disabled in sdkconfig. LoRa and NFC are on the BOM only.
- **Multi-chip.** Collective UART initializes. InterDevice flush writes when ready. No hardware test. Tyrant does not open local apps.

<!-- CONFLICT: Input and Wireless lines above say there is no touch, and that LoRa and NFC are BOM only. Landed (later) records CST816 touch and LoRa/NFC drivers in the tree, not run. -->

---

## Order of work

<!-- CONFLICT: Several order lists exist and they do not agree. All are kept. The first two were already in the master finish list. The others are from PROJECT_PLAN.md, RELEASE_TODO.md, and SPEC_FOUNDATION.md. -->

Shared pieces first. An app that needs a piece waits. (master finish list)

1. Storage door. One API. Every format behind it. Unmount on eject.
2. App loader. Load from storage. Bad ELF returns to the menu. Menu lists only real apps.
3. Window environment. Hit test, draw, modes. Apps draw into it. They do not own the screen.
4. Input. One path. Touch, encoder, on-screen keys, phone packets. Translated before the app sees them.
5. Link. USB serial, then BLE. Phone and PC use the same command set.
6. Apps. Only after the door, the loader, and the window exist.

Also from the master finish list (later section, different cut):

1. Touch hit testing and the on-screen keyboard. The UI is unusable without them.
2. Bluetooth advertise, connect, heartbeat. The companion is half-finished without it.
3. Settings app and a menu that only lists real apps.
4. Filesystem. exFAT and the 1 MiB system partition.
5. ELF loader that can install a desktop-built app.
6. Everything else.

PROJECT_PLAN.md — do these in order. Each one unblocks the next.

1. **Dev infrastructure.** Desktop build command, uploader, install directory, file picker instead of "Load test_app." Until this exists, every app change is a firmware rebuild.
2. **Missing everyday apps.** Settings, stopwatch, timer, calculator. The menu already promises them.
3. **Power and BT.** Light sleep on. BT enabled. Phone holds the link.
4. **One app on the widget tree.** Health or Menu. Proves the UI framework.
5. **Watch face and health as the demo.** Time after sleep. One recorded HR session.
6. **Finish or delete** rubber ducky, and hide or describe scope/siggen/browser.
7. **Tag a release** with a version string and a "what works" list that matches the tree.

Everything else — multi-chip, CBOR, 1-Wire, LoRa, Health Connect, more games — is after that.

RELEASE_TODO.md — suggested order:

1. Power policy and a measured sleep current. (Boot and power)
2. Enable BT, confirm advertise, confirm the phone holds the link and the sleep window works. (Bluetooth)
3. One app on the widget tree, title bar, and `fb_circle`. (Display and UI)
4. Menu + watch face + health overview as the three apps you will demo. (Apps)
5. One recorded HR session and a shake wake on the hardware. (Sensors)
6. Clean `sdkconfig`, quiet logs, tag. (Release hygiene)

Multi-chip, CBOR, 1-Wire, extra apps, and Health Connect are after that.

SPEC_FOUNDATION.md — order of work:

1. Finish probes and BOM rows. Apps cannot target a device the table hides.
2. Resource table and wake subscribe. Kernel rework, no new scheduler.
3. Loader picker and failure path. Builder repo emits the artifact.
4. Apps. After the three above.

SPEC_FOUNDATION.md also says: Drivers are registered. The next gap is sleep and wake. Loader and builder wait on this. An app that is not loaded cannot subscribe.

---

## Hardware and board revision

Board respin items are in [BOARD_REVISION_TODO.md](BOARD_REVISION_TODO.md). That file is left alone.

Note (2026-12-04): the plan for battery measurement changed from an ADC resistor divider to an I2C fuel gauge (MAX17048). The divider item in BOARD_REVISION_TODO.md is the old board work. The current plan is the MAX17048 item below.

From PROJECT_PLAN.md:

- BOM is at hardware/docs/components_bom.csv. PCB is in the Drive zip. Manufacturing is paused.
- Next physical step is a hand-built test unit, not a watch-shaped spin.
- Drivers present: ST7789, SSD1351, BMA400, MAX30102, encoders, SD.
- Drivers absent: LoRa1262, PN532, IST8310, DS3231 (RTC is ULP/software), haptic, touch.

<!-- CONFLICT: Drivers absent (PROJECT_PLAN.md, 2026-11-27) vs Landed, which records DS3231, IST8310, PN532, LoRa1262, and CST816 touch as in the tree. Haptic is still unconfirmed. -->

- [ ] Battery. No fuel gauge on the current board. Charger is a TP4056. Next spin: MAX17048 (I2C, single cell, no sense resistor, ~3 uA hibernate). LC709203F is the alternate.
- [ ] `wiring.h:93` TODO: new LCD has bigger dims and ~80 MHz support. (from stuff i want to do.txt)

---

## Window manager and graphics

Complete when: an app creates a window, draws into it, receives input only for its visible area, and a second app can do the same without either knowing about the panel.

Shared: one compositor, one framebuffer, one hit-test cache. Apps do not draw to the panel. They draw to a window. The compositor composites.

Android equivalent: WindowManager + SurfaceFlinger. Arch equivalent: a compositor (sway/hyprland) plus a toolkit.

### Hit testing

- [ ] Build a visible-bounds cache. On every z-order change, walk windows front to back and record the exposed (x1,y1,x2,y2) of each.
- [ ] Query function: `hit_test(x, y) -> (window_id, element_id)`. Top window that contains the point wins. If the point is outside every window, return background.
- [ ] Element hit. Once the window is known, walk its canvas shapes or DOM nodes in paint order and return the first whose bounds contain the point.
- [ ] Cache invalidation. Any `set_layer`, `SortWindowsByLayer`, window move, or window resize marks the cache dirty. Rebuild lazily on the next hit.
- [ ] Unit test with two overlapping windows. Confirm a point in the overlap hits the top one, and a point in the exposed part of the bottom one hits the bottom one.

### Touch

- [x] CST816D driver. I2C read of the point and the gesture byte. One point. Gesture drives the mouse.
- [x] Pointer model. Touch down repositions the pointer. Chip single-click does the same.
- [x] Double-tap. 500 ms on the same element selects. Chip double-click does the same.
- [x] Pointer hide. 8 s of no activity.
- [ ] Debug crosshair. Optional draw of the current point, gated on a conf var.
- [ ] Register the touch as an input device at boot if the chip is present. Absent chip is not an error.

<!-- CONFLICT: SPEC_FOUNDATION.md (CST816 row) says: one point, no pointer model, no double-tap, no hit-test into a window. The four items above mark the pointer model and double-tap done; hit testing is still open in this section. PROJECT_PLAN.md Input also says "Touch, if the hardware ever has it. Not in the current BOM." -->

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

- [ ] Toolbar is a subclass of Window. It is created at boot and lives at a reserved layer. **should** — make the toolbar a `Window` subclass for real. The class exists; the old free functions and fixed 24/32 px offsets are still what runs.
- [ ] Layer 255 is the OS layer. Confirm the sort is one direction. Audit every place that assumes biggest-first or smallest-first.
- [ ] DOM layer direction matches the window manager. Fix any place that draws biggest-last when the rest draws biggest-first.
- [ ] Draw the title bar. `WIN_OPT_SHOW_TOP_BAR_MENU` is checked and then ignored. Every window needs a name. **must** (`MWenv.cpp:468` TODO: title-bar rect with window name, the -[]x thing.)

### Drawing correctness

- [ ] Clip every widget draw to its window bounds. A bar that extends past the window is cut. **should** — clip is parent-bounds only. A dirty-region clip (or at least a window clip that the widgets respect) stops the overdraw that makes the UI feel unfinished.
- [ ] Color inversion. ST7789 has top/bottom reversed. On color creation, if the driver is inverse, swap with `__builtin_bswap16` or the bitwise form. The flag lives on the screen driver, not in each widget.
- [ ] SSD1351 path does not invert. Confirm the flag is off for it.
- [ ] Implement `fb_circle` and `fb_triangle`. They are stubs that log. Rounded corners and the pie/arc widgets depend on them or on the span fallback. A release UI should not log on every draw. **must** (`lcDriver.c`: `fb_circle`, `fb_triangle`, `fb_ngon` are stubs.)
- [ ] `MWenv.cpp:177` TODO: interpolation when interpolate == true. (from stuff i want to do.txt)
- [ ] `MWenv.cpp:1557` TODO: dump canvas objects if shape list is exposed. (from stuff i want to do.txt)

### Fonts and icons

- [ ] Monospaced fonts at 8, 12, 16 px. Convert with the existing font tools.
- [ ] One cyberpunk-leaning display font if the license allows. Fallback is the existing font. **later** — more fonts, patterns, and the cyberpunk face. Polish, not a gate.
- [ ] 16×16 and 32×32 BMP icons. Adafruit-style assets are fine. Menu and toolbar use them.
- [ ] Icon cache in PSRAM. Do not decode the BMP on every draw.
- [ ] Pick a font set and stop hardcoding the AVR face at draw sites. `ui_font()` is the fallback; a few call sites still name the face directly. **should**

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

- [ ] `mwdom_apply`. A DomFrame becomes draws. Pack and parse exist. The apply loop does not. **later** for a single-watch release. Required for the second chip.
- [ ] Collective UART write. `rs_coll_uart_write` is called. Confirm the driver is installed and the bytes leave.
- [ ] Puppet paints. A DomFrame from the tyrant appears on the puppet panel. Hardware test required.

### Rendering efficiency

- [ ] Audit dirty rows. Every widget marks only the rows it covers.
- [ ] No full-frame clear when only a bar moves.
- [ ] Double buffer and 45 fps cap stay. Do not raise the cap until the dirty path is proven.
- [ ] Profile one frame. Count rows pushed. If more than the dirty set, find the extra.

### Widget tree (release cut)

- [ ] One real screen on the widget tree. Health and the menu still call `SetText` with markup. Until one of them builds a `ui_widget_t` root (`ui_w_title`, `ui_w_list`, `ui_w_bar`) and draws through `Window::root`, the framework is untested and the old path stays the default. **must**
- [ ] Next (from the 2026-11-15 UI note): more widgets (list/encoder selection), tile backgrounds, radius once the primitives grow it.

SPEC_FOUNDATION.md, ST7789 row: color swap is per-driver. Dirty-row redraw is not the default path.

---

## Desktop environment and apps

Complete when: the menu lists only apps that exist, a system panel shows battery/link/time, notifications land in one place, and switching apps does not leak windows.

This is not a separate environment. It is windows plus a launcher plus a panel, all on the same compositor.

Android equivalent: launcher + status bar + notification shade. Arch equivalent: a panel + a menu.

### Menu

- [ ] Menu lists only apps that exist. Remove Settings, Remote, Wireless, Calc, Stopwatch, Timer from the list until they are real. **must** — menu that launches the apps you intend to ship, and only those. Dead or half-broken entries should be hidden.
- [ ] Menu reads `list_registered_apps`. It does not hard-code names. Confirm `list_registered_apps` is complete.
- [ ] Icon next to each name. Fallback is a generic glyph.

<!-- CONFLICT: Menu item still says remove Settings until it is real. Base layer marks Settings app registered. Inventory (2026-11-27) lists SettingsApp as missing. -->

### Apps that must exist

- [ ] Settings. Conf vars, brightness, sleep timeout, connections, about. **must** (PROJECT_PLAN.md also: brightness, sleep timeout, boot role, BT on/off, about/version. The menu already has the entry.)
- [ ] Calculator. Four functions, one line of input. Menu entry exists.
- [ ] Stopwatch. Start, stop, reset. One time shown. PROJECT_PLAN.md: start / stop / lap. Menu entry exists.
- [ ] Timer. Set minutes, start, alert on zero. PROJECT_PLAN.md: set, run, notify. Menu entry exists.
- [ ] Notes. Simple text. Saves to SD or the system partition.
- [ ] Alarms. The watch app has alarm structs and ULP bits. Surface them as their own screen or a clear mode inside WatchApp. (from PROJECT_PLAN.md)

### Apps that should exist for the controller claim (PROJECT_PLAN.md)

- [ ] **Remote.** Media keys over USB/BLE to the phone. The companion already sends media packets the other way. Menu entry exists.
- [ ] **Wireless.** WiFi status, BT status, scan. Menu entry exists. rs_autoconnect parses a conf; there is no UI.
- [ ] **File manager actions.** File viewer lists. Add open, delete, and "install this ELF."
- [ ] **Sensor viewer.** Live accel, temp, HR, SpO2. Health shows HR. Nothing shows the BMA400.

### Apps that exist and need to be finished

- [ ] Watch face that shows time after sleep and after a time push to the ULP. This is the app a layman opens. **must** PROJECT_PLAN.md: survive sleep. Show time from ULP on wake. Alarms that fire. Widget tree instead of markup.
- [ ] `MS_watchapp.cpp`: NTP sync is a placeholder (fake delay, then success). (from stuff i want to do.txt)
- [ ] Health overview that uses the widget tree and shows the last BPM / SpO2 / band without requiring the live mode. **must** PROJECT_PLAN.md: one screen on the widget tree (title, BPM, SpO2, bar, sparkline). Passive log survives reboot. Label die temp as die temp.
- [ ] File viewer that does not fall over when the SD card is absent. It already remounts; it should show a clear empty state. **should** PROJECT_PLAN.md: empty state when SD is absent. Install action.
- [ ] BrowserApp. Decide: ship as a local markup viewer, or hide it. It is not a browser. **later** as an extra. `MS_browserapp.cpp`: http/https is a stub page until esp_http_client is hooked into html_to_mwenv.
- [ ] Finish or remove the rubber ducky app. `hostusb/todo.txt` still lists it. A half-finished HID injector is a support burden. **should** Add to CMake, register it, or delete it.
  - `app_rubberducky.cpp:46` TODO: FATFS directory scan. File list is a placeholder (payload1.duck, payload2.duck).
  - `kb_rd.cpp:160` TODO: improve string→key mapping.
  - `keymap.cpp:69` TODO: expand key names for debugging.
- [ ] Scope and siggen: decide if they ship in this cut. If yes, they need a one-line description in the menu and a known-good input path. If no, hide them. **should**

**later** / extras: Browser, Discord RPC, 2048, pong, snake, toplethos console. They can stay as extras. They are not the release.

### System panel

- [ ] Privileged window, not a full app. Battery, time, connection state.
- [ ] Lives at the OS layer. Does not take focus.
- [ ] Updates on a slow tick. Does not redraw every frame.

### Notifications

- [ ] One path. Alarm or timer fires → notification object → screen or haptic.
- [ ] Local notify works. Confirm it draws.
- [ ] ULP alarm is a stub. Either implement or remove from the menu.
- [ ] Haptic. Confirm the hardware has a driver. If not, notifications are screen-only. No haptic driver is obvious in the tree. Confirm hardware before promising vibration.
- Alert handler in `os_code/core/notification_sys/rs_notif_dispatcher.c` is a stub. Alarm set and timer are log-only ("stub - implement later"). Not wired as a stream sink. (from stuff i want to do.txt)

### Switching and screenshot

- [ ] User can move between apps without the menu. Encoder or a gesture changes focus.
- [ ] Screenshot. One function. Framebuffer to `/sdcard/shot_<n>.bmp`.

---

## Input system

Complete when: touch, encoder, button, on-screen keys, and a phone packet all arrive as the same event type. An app reads events. It does not read GPIO.

Shared: one queue, one translator, one focus. Hot-focus is a second consumer, not a second system.

Android equivalent: InputManager + InputReader. Arch equivalent: libinput + evdev.

### Event path

- [ ] Document. Queue → `route_input_to_focused` → `receive_event_input`. One page in the README or a comment at the top of the input handler.
- [ ] Source tag on every event. Encoder, button, touch, phone, USB. The consumer can ignore it.
- [ ] Multi-source. Two devices can inject in the same tick. The queue serializes them.

### Peripherals

- [ ] USB HID host. Keyboard attaches, keys become events. The middle layer notes are the start.
- [ ] Watch as HID device. Macro keys, media keys, mouse. A mode, not the default. **later** — BLE as a HID (keyboard/media) so the watch can drive a PC without the companion app.
- [ ] Reading other local peripherals. An attached USB or BLE device can inject. The path is the same queue.
- [ ] Phone-as-input. Companion sends knob/button packets. The watch consumes them as events.
- [ ] `ipt_x.cpp` TODO: route to wireless HID backend. (from stuff i want to do.txt)
- [ ] `ipt_x.cpp` TODO: route to StreamCore. (from stuff i want to do.txt)
- Encoder is ticked directly "to save time"; device manager should tick every present device, high-frequency first. (from stuff i want to do.txt)

SPEC_FOUNDATION.md, button row: no general press event. Menu-hold path exists.

### Translation

- [ ] Mapping table. Touch zone → key. Encoder → scroll. Phone packet → button. Not hard-coded in each app.
- [ ] On-screen HID flag. When a zone is active, the raw (x,y) is dropped and the zone emits the translated event.
- [ ] Deadzone and debounce are conf vars. Defaults are the current values.

---

## rshell, loader, and builder

Complete when: an app is loaded from storage, owns its pools and pipes, can be unloaded without a reboot, and the master can say what it holds.

Shared: one scheduler, one capability table, one ELF loader. Apps do not start tasks that the master does not know about.

Android equivalent: ActivityManager + PackageManager. Arch equivalent: systemd + a package manager, minus the mmu.

The package is a `.orp`. The header is the identity. The ELF is the code. Symbols are exported by component, not as one flat list.

<!-- CONFLICT: SPEC_FOUNDATION.md specifies install directory `/sdcard/apps/<name>/app.elf` plus `app.json` (name, version, capabilities). The master finish list and ORP.md specify a `.orp` package with a fixed header (magic ORP1, perms, offsets to ELF, assets, info, prereq). PROJECT_PLAN.md also says: decide the artifact. ELF for native apps, or .bvul / source for Toplethos apps. They are different paths. Both wordings are kept. -->

### Resources

- [ ] Master tracks. Which app owns which pool, which pipe, which GPIO. A table, not a comment. (SPEC_FOUNDATION.md: on start, the app declares pools, pipes, GPIO, wireless. The master records it. On stop, the master releases it. A second app asking for the same GPIO is refused.)
- [ ] Capability checks at every remaining call site. GPIO, wireless, wake, SD. Or document which are enforced. SPEC_FOUNDATION.md: GPIO, wireless, wake, SD are gated. Not every call site.
- [ ] Unload drops the shared_ptr before `esp_elf_unload`. Confirm no use-after-free. SPEC_FOUNDATION.md: unload drops pools, pipes, GPIO, and the shared_ptr before `esp_elf_unload`. Bad ELF still risks a reboot.

### ELF and apps

- [ ] File picker for ELF load. Not a hard-coded "Load test_app".
- [ ] Install directory. `/sdcard/apps` or the system partition.
- [ ] Error surface when the ELF is bad. A message, not a crash.
- [ ] Exported symbols. The app can call the documented host functions. List them.
- [ ] Desktop builder. The README implies one. It is not in this repo. Either add a stub or remove the claim.

SPEC_FOUNDATION.md loader spec (kept; see conflict above):

- Install directory: `/sdcard/apps/<name>/app.elf` plus `app.json` (name, version, capabilities).
- Picker: file viewer, or a loader entry, lists `app.json` files and loads the matching ELF.
- Load calls the existing ELF path. No second loader.
- Failure: bad magic, missing import, or crash on start unloads and returns to the menu. A message. No reboot.
- Capabilities in `app.json` are checked against the resource table before start. Denied means not started.
- Menu lists only apps that are registered or present in the install directory. Settings, Remote, Wireless, Calc, Stopwatch, Timer stay out until a real app is there.

Done when (SPEC_FOUNDATION.md): you copy `app.elf` and `app.json` to `/sdcard/apps/<name>/`, pick it on the device, and it draws a window. A bad file returns to the menu. Removing the directory removes the app.

### Package

- [x] App package is `.orp`. Fixed header. 128-byte perms (caps, services, name, ver, dev), 64 reserved, then offsets to elf, assets, info, and a prereq file inside assets.
- [x] `.orp` is `OFV_ORP`. The filesystem does not treat it as text.
- [x] Header. Magic `ORP1`. 128-byte perms: `caps` is `AppCapability`, `hw` is the device bits, name, version, dev.
- [x] 64 bytes reserved.
- [x] Offsets to the ELF, the assets, an info blob, and a prereq file inside the assets.
- [ ] Desktop packer. Writes the header and concatenates the ELF and the assets. No compression.
- [ ] Prereq file format. A list of names and where to get them. The watch reads it. It does not fetch.

### Loader door

- [x] `app_load_orp`. Reads the file, parses the header, asks the hardware check.
- [x] A critical miss refuses the load. Same check boot uses.
- [ ] Hand the ELF bytes to `RshellElifLoader` without writing a side file.
- [ ] Register the loaded app with the app manager under the header name.
- [ ] Unload drops the window, the symbol use, and the ELF. No leftover.
- [ ] Bad package returns to the menu with a message. Not a crash.
- [ ] Menu entry is "Load app", not "Load test_app".

### Symbol linking

Exported by component. An app only resolves what that component published.

- [ ] `fs_api`. open, read, write, close.
- [ ] Window. create, destroy, raise.
- [ ] Input. subscribe, the event struct.
- [ ] Log. `ESP_LOG*`.
- [ ] Device table. `device_table_find`, `device_table_check`.
- [ ] Nothing else. No raw GPIO, no task create, unless `caps` allows it and the component exported it.
- [ ] `symbols.py` against the firmware ELF, or `ESP_ELFSYM_EXPORT` per component. One table, generated.
- [ ] A missing symbol fails the load. It does not run half-linked.

### Desktop builder

- [ ] An ESP-IDF project that ends in `project_elf`. Output is a Xtensa ELF, not a host binary.
- [ ] Packer wraps it in a `.orp` with the header filled from a manifest.
- [ ] The README claim matches this. Until the packer exists, the claim is ahead of the code.

From PROJECT_PLAN.md development infrastructure:

- [ ] Decide the artifact. ELF for native apps, or .bvul / source for Toplethos apps. They are different paths.
- [ ] One command that builds a native app against the watch SDK and emits an ELF the loader can read.
- [ ] One command that compiles a Toplethos script to bytecode the watch VM runs.
- [ ] The IDE (toplethos-ide repo) should call these, not reimplement them.
- [ ] Remove or clearly mark desktop/toplethos_ide/ as non-canonical so nobody edits the wrong tree.
- [ ] A tool that takes the artifact, sends it to the watch (USB serial now, BLE later), and places it where the loader expects (SD path or a known directory).
- [ ] The watch side: a real "install" that writes the file, registers the app, and shows it in Misc without a rebuild.
- [ ] Replace the "Load test_app" menu entry with a file picker over the install directory.
- [ ] Define the package format (manifest: name, version, capabilities, entry).
- [ ] The uploader pushes to the user's own index, or to a PR on oiria-index.
- [ ] The watch only runs approved=true, matching the existing catalog rule.
- None of this (catalog path) exists as code. The README already points at the repo.

SPEC_FOUNDATION.md builder (off device; not in this repo): a desktop tool takes app source and emits `app.elf` and `app.json`. This repo consumes the artifact. The README claim of an in-tree builder is removed or pointed at the other repo.

- `app.elf`: Xtensa ELF, linked against the exported host symbols. The list of symbols is generated from the firmware build and checked in.
- `app.json`: name, version, capabilities (`sd`, `gpio`, `wireless`, `wake`), entry symbol.
- The builder refuses to emit an ELF that imports a symbol not in the list.

### Offload

- [ ] Companion eval/dsp/build. Confirm a watch app can send a blob and get a result on a pipe.
- [ ] Confirm-per-item for fetch/push. Deny fs.delete, power.off, shell.
- [ ] Second chip offload. A task marked "offload" runs on the puppet if the collective link is up.
- [ ] Phone offload. Same pipe, different transport.

### Pipes and performance

- [ ] One real app uses Pipe and DataItem. Or stop advertising them.
- [ ] Profile the input task and the draw path. Note the numbers. Do not optimize before that.
- [ ] `rshell_pool.cpp`: some storage types "not yet supported", fall back to RAM. (from stuff i want to do.txt)

---

## Kernel, boot, power, sleep and wake

Complete when: boot reaches a usable state on rescue, default, and product configs; a missing degraded device does not rescue; performance mode can pin one app plus screen plus input and release it.

Shared with rshell. Kernel owns CPU and wake. rshell owns apps. Do not duplicate the app table here.

The scheduler and the resource focus. rshell owns apps. The kernel owns who gets the CPU.

SPEC_FOUNDATION.md: the kernel is the boot machine, the device table, wake, and who gets the CPU. rshell owns apps. Do not merge them.

### Performance mode

- [ ] Performance mode. Kernel focuses high resources on only a single task, screen updates, and input. Other apps are paused or closed. Gaming mode. Enter and leave are explicit. Leaving restores the previous set. (SPEC_FOUNDATION.md: this is a mode, not a new scheduler. It waits on the resource table.)

### Sleep, wake, heartbeat

- [ ] Wake reasons. Enum and priority exist. Every path that can wake sets the right bit. Audit.
- [ ] An app registers for a wake reason. On that wake, the kernel resumes it. Today the reason is logged and dropped. (from SPEC_FOUNDATION.md)
- [ ] ULP force-wake. Works. Confirm the BMA400 path on hardware. ULP force tag and BMA400 shake-wake exist. Nothing resumes an app from them.
- [ ] Sleep window. Companion can request it. Confirm the watch sleeps and wakes on the heartbeat.
- [x] Heartbeat over BT. Timer notifies on connect when CONFIG_BT_ENABLED. Off in the current build.
- [ ] Boot order. Master-first is in. Rescue window is in. Confirm a bad conf does not brick. Serial rescue always available.
- [ ] Menu-held boot. LCD and encoder only. Path is in. Confirm on hardware.
- [ ] Turn on light sleep for real. `app_main` still forces `light_sleep_enable = false`. The BMA400 shake-wake and ULP path exist; the main CPU never enters the sleep they were built for. **must**
- [ ] Confirm the early rescue window and `/bootseq` still work after a sleep cycle. Cold boot is tested. Wake-from-sleep is not. **must**
- [ ] Decide the idle policy: how long with no input before light sleep, and what wakes it (encoder, button, BMA shake, BLE notify, ULP alarm). Write it down and implement that one policy. **must**
- [ ] Measure current draw in the three states (active UI, BLE connected idle, light sleep) and put the numbers in the README. A release without a power number is a demo. **should**
- [ ] Deep sleep with ULP keeping time and alarms. The watch app already pushes time to the ULP; the return path is not a product. **later**

### Boot system rework (dplbs)

Data-table polymorphic lean boot system. Ordered state machine. Merges /sss, ULP, boot reason, device table, serial rescue. See `os_code/core/com/BOOT_NOTES.md` for pre-rework inventory. Do not remove capabilities.

SPEC_FOUNDATION.md keep: dplbs states, in order: debug terminal, time, ULP, boot reason, emergency exit, light hardware, screen, table check, role resolve, medium, heavy, optional. Configs: rescue, default, product. Rescue is serial-only. Degraded never rescues. Device table: generated registry plus runtime status. Wake reason enum and priority. ULP force tag.

#### Sequence (ordered states)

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

#### Tables

- [ ] Hardware table: name, category, criticality, probe, roles that care.
- [ ] Per-role sequence table: SOLO, TYRANT, PUPPET. Ordered stage list.
- [ ] Runner: walk sequence for current role, consult device table, skip or rescue.

#### Preserve

- [ ] Every current call remains reachable (see BOOT_NOTES.md capability list).
- [ ] Serial rescue always available.
- [ ] Master-first until role resolve.
- [ ] Device table add/find/dump.
- [ ] /sss, ULP force-wake, wake reason enum.

SPEC_FOUNDATION.md, done when: boot on a bare board reaches the menu or the serial prompt. A missing sensor is a log line. An app can be pinned and released. The master can print what every running app holds.

---

## Scripting (Toplethos)

- [ ] Host syscalls. DOM ops, sensor reads, file ops, input injection. Real entries, not stubs.
- [ ] Every new capability gets a host call. Touch, msvg, fs mount, BT.
- [ ] On-device compile stays incomplete. Do not advertise it.
- [ ] Desktop IDE stays separate. This repo consumes `.bvul`.
- [ ] Bytecode load over UART. RSDOM_TYPE_VM is defined. Confirm a puppet can receive and run it.
- [ ] `os_code/core/rs_vm/INTEROP.md`: live memory interop is noted as not implemented. (from stuff i want to do.txt)

Interpreter is in the build. Desktop IDE and language repo stay separate. This repo consumes bytecode. (PROJECT_PLAN.md)

---

## Filesystem

Complete when: an app calls one API and gets a file, whether the card is FAT, the sys partition, ext4, or NTFS read. Eject unmounts. A second app waits its turn.

<!-- CONFLICT: The complete-when line still names NTFS read. Formats below marks NTFS dropped. -->

Shared: one queue, one block layer, many formats behind it. Apps do not call `fopen` on a path that may not be FAT.

Android equivalent: a storage volume with several mountable formats. Arch equivalent: a VFS with FAT, ext, and friends.

### Door

- [x] `fs_api` open/read/write/close. Queue and mutex. One op at a time.
- [x] ext4 paths go through `fs_api`. `/ext4/` uses lwext4. Unmount on eject.
- [x] NTFS dropped. Not useful here.
- [x] Apps that are not sure of the format use `fs_api`. Raw `fopen` only for known FAT. Stated on the door.
- [x] Unmount on eject and on shutdown. `fs_shutdown` closes ext4 then FAT.
- [x] Second caller blocks. One worker. Each caller waits on its own completion.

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

### Storage notes from PROJECT_PLAN.md

- [ ] SD mount failure is handled in the file viewer. Make it a system state the menu can show.
- [ ] HR log path (`/sdcard/hr`) documented.
- CBOR sink: later. It logs and drops today. See Wishlist.

---

## Sensors and drivers

Complete when: each sensor has a driver, a presence bit in the device table, a read function, and one app that shows the value. Absent is degraded, not fatal.

Shared: one I2C bus, one device table. Health, motion, and a phone read all use the same read function.

SPEC_FOUNDATION.md, complete when: every BOM part is a row. A row has a probe or an explicit "no probe, assume present". A present device has a read or write function an app can call. An absent device is degraded, not fatal, unless the active config says critical.

<!-- CONFLICT: SPEC_FOUNDATION.md and PROJECT_PLAN.md (2026-11-27) list LoRa1262, IST8310, DS3231, and PN532 as missing or BOM-only, and CST816 as partial (no pointer model). Landed and the checked items below record protocol drivers and `hrs_` rows in the tree, not run on hardware. The older "write or drop" wording is kept. -->

- [x] Motion service. Steps, tilt, which-way-up, linear g. Rate 12/25/50/100/200. Range 2/4/8/16. Owner lock.
- [x] DS3231, IST8310, PN532, LoRa1262. Protocol and `hrs_` row. Tests adjacent. Not run on hardware.
- [x] Sensor test runner. `/sensortest`.
- [ ] MAX30102. BPM and SpO2 work. Motion gate is a threshold. Die temp is not skin temp. Say so in the app. **should** — do not claim fusion in the release notes. Label die temp, or do not show it. SPEC_FOUNDATION.md: Health app reads it. Not a shared sensor read.
- [ ] BMA400. Shake-to-wake works. Confirm on the shipping hardware with one recorded session. **must** SPEC_FOUNDATION.md: no app-facing read of x/y/z.
- [ ] IST8310. BOM only. Driver does not exist. Write or drop from the BOM claim.
- [ ] DS3231. BOM only. Driver does not exist. Write or drop.
- [ ] PN532. BOM only. Driver does not exist. Write or drop.
- [ ] Global snapshot. `/sensor` returns real numbers. Not zeros. **should** — wire `/sensor accel|temp|hr|spo2` to the real drivers. `remote_cmds.c` replies `na` because the BMA400 and MAX30102 devices are not reachable from the command handler. Expose the live device (or a snapshot) so the phone can read them.
- [ ] Health export. Phone can pull the RLE or the CSV. Dropdown of writers exists. Confirm one works end to end.
- [ ] Confirm the MAX30102 and BMA400 paths on the hardware you will ship. The drivers exist and the HealthApp shows numbers; a release needs one recorded session that matches a known source (finger on the sensor, shake wake that actually wakes). **must**
- [ ] Passive HR log must survive a reboot. NVS block and the SD flush exist. Test the 80% flush and the reload. **must**
- [ ] Full sensor fusion, SpecMAR, always-on HR via ULP. The ULP cannot drive the MAX30102 today. **later**

SPEC_FOUNDATION.md probe / BOM notes (kept next to the conflict above):

- Encoder, button, USB serial get probes. BLE and LoRa stay absent until a driver exists, and the table says so.
- IST8310, DS3231, PN532 get `hrs_*.h` rows with a null probe and a note. They are visible. They are not pretended to work.

---

## Communication

This is under-established.

### Bluetooth

- [ ] `CONFIG_BT_ENABLED`. Set it. **must** — enable BT in the real `sdkconfig`. `sdkconfig.defaults` asks for NimBLE; the committed `sdkconfig` still has `CONFIG_BT_ENABLED` unset, so `ble_link_start()` logs and returns. Rebuild with it on and confirm the watch advertises as "Oiria".
- [ ] Advertise. Name, service UUID.
- [ ] Connect. Companion can pair and hold.
- [ ] Sleep window. Watch sleeps. Heartbeat keeps the link. **must** — confirm a sleep-window packet (`53 4C <sec>`) actually changes the connection interval and that heartbeats arrive while the watch is otherwise idle.
- [ ] Heartbeat. Periodic packet. Missed heartbeats drop the link cleanly.
- [ ] Autoconnect block. Currently parsed only. Make it do something or remove it. `rs_autoconnect` parses a bluetooth_autoconnect block (name/pass) into v_env, but nothing opens a BT/BLE stack, advertises, or maintains a link. Need: enable NimBLE or Bluedroid, a pairing flow the phone can complete, and a reconnect path that survives sleep.
- [ ] Keep the link alive in the background. The phone needs a foreground service (or CompanionDeviceService) so Android does not kill the GATT connection when the app is backgrounded. **must**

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
- [ ] Collective UART. RSDOM pack exists. Apply and the UART write are stubs. Hardware test before calling it supported. **should** — confirm a second ESP32-S3 actually receives a frame. `InterDevicePipe::flush` writes when the link is ready; the ready path needs a hardware test.
- [ ] Companion. USB terminal, capture, media, sleep window work. BLE connect is coded. Watch must advertise first.
- [ ] Remote config. Companion sets boot role and conf vars. Sensor read returns real values. **should** — make the phone the place you set boot role and config vars over BLE, not only USB. The text commands already exist; they need to work on the notify/write chars after boot, not only in the early serial window.

### Multi-chip and controller mode (RELEASE_TODO.md)

**must** — nothing in this section is required for a single-watch release. Do not block on it.

- RSDOM exec (CMD/RESULT) is designed. The puppet worker and the host UART send are not a product. Leave it documented as experimental. **should**
- [ ] Tyrant/puppet as a supported mode with a setup step in the companion app. **later**
- [ ] External hardware (LoRa, NFC, raw modules) as a controller. The BOM lists the parts; the firmware does not speak them yet. **later**

<!-- CONFLICT: External-hardware line (RELEASE_TODO.md, 2026-11-27) says the firmware does not speak LoRa/NFC yet. Landed records LoRa and NFC protocol drivers in the tree, not run. -->

---

## Base layer

- [x] Settings app. Time, link state, about. Registered as SettingsApp.
- [x] Time. S_TIME probes DS3231. No RTC means uptime baseline.
- Battery: same open item as under Hardware and board revision (MAX17048 on the next spin).
- [ ] File manager. List, open, delete on SD. Confirm.
- [ ] Installer. No uploader in this repo. Desktop builder is implied. Either add or remove the claim.
- [ ] Package catalog. oiria-index exists. Confirm a watch can pull an approved package.
- [x] Logs. /sys/lastboot.txt or /sdcard/lastboot.txt written at optional.

<!-- CONFLICT: Settings app is marked done here and still open under Desktop environment (broader feature list). Inventory lists it as missing. -->

---

## Companion app

From PROJECT_PLAN.md and RELEASE_TODO.md:

- USB: terminal, capture, media, sleep window. Works.
- BLE: connect and write are coded. Watch must advertise first.
- Health export: dropdown of writers. File CSV/JSON work. Health Connect is queued, SDK not linked.
- Missing for dev: file push, app install, log pull, sensor read that returns real values.
- Missing for product: background hold on the GATT link, settings sync.
- [ ] Add: push file, list installed apps, launch app, pull logs.
- [ ] BLE variants of the same once the watch advertises.
- [ ] Health Connect writer in the Android app. The dropdown and the queued file exist; the SDK is not linked. **later**
- [ ] Packaging for the companion app (signed APK, version). The app is a tool; it can stay sideload for this cut. **later**

---

## Release hygiene

**must**

- [ ] One command that builds, flashes, and opens the monitor, and it works on a clean ESP-IDF export. `BUILD.md` exists. Follow it on a clean machine once and fix what breaks.
- [ ] `sdkconfig` committed state matches what you ship. Right now BT is off in `sdkconfig` and on in `sdkconfig.defaults`. Pick one.
- [ ] Remove or gate the debug prints that fire on every frame or every command. A release log should be quiet unless something failed.
- [ ] Version the release. A tag, a version string in the firmware, and a one-paragraph changelog.

**should**

- [ ] README already has the what/why/how. Add the power number, the known limits (no fusion, die temp, BT requires reconfigure), and a "what works today" list that matches the tree.
- [ ] The lowercase `readme.md` man page is useful. Link it and keep it in sync, or fold the still-true parts into `README.md` and archive the rest.

**later**

- [ ] CI that builds on push. Not required for a first release you flash yourself.

Repo hygiene (PROJECT_PLAN.md 1.5), updated after this merge:

- One place for "what works." This file is the map and the finish list. The release cut is the **must** / **should** / **later** marks. stuff i want to do.txt was folded in; do not revive the old files.
- sdkconfig committed state must match sdkconfig.defaults, or the defaults are a lie.
- A version string in the firmware and a tag when you cut.

---

## Wishlist / someday

From stuff i want to do.txt (updated 2026-11-12) and from "add later" lists. Not release blockers. Detailed work that already has a home above is not repeated here; the original wording is kept.

OPEN — from the working list

- UI less gross: fonts, background patterns, DOM optimization. (detailed items are under Window manager and graphics)
- Reduce energy use. (detailed items are under Kernel, boot, power, sleep and wake)
- Finish the rubber ducky app. (detailed items are under Desktop environment and apps)
- Add 1-Wire. No driver in the tree. Add it when a real sensor needs it. **later**
- Make the device more of a mini cyberdeck.
- Clean bad code.

OPEN — older notes that were already in that file

Gamepad / stick

  https://www.reddit.com/r/esp32/comments/1rfi1s5/finally_turned_this_into_a_gamepad/
  Turn the encoder/stick into a gamepad-style twist input.

CBOR

  https://cborbook.com/part_1/practical_introduction_to_cbor.html
  Replace internal JSON with CBOR. Add storage so we can save CBOR files.
  (architectureGoal.md already assumes CBOR tags on DataItem; sink not done.)
  **later** — CBOR storage sink. `architectureGoal.md` assumes CBOR tags on DataItem; the sink logs and drops.
  From the tree (2026-11-12):
  - `rshell_pump.cpp:99` TODO: CBOR serialize + d_sdc write.
  - `rshell_streamdefs.c:66` TODO (returns false).
  - architectureGoal.md TODO: finish pump routing + sinks, PSRAM ring template, real CBOR (qcbor), notifications as sink, end-to-end test Knob → Streamer → Screen + SD log.

Input handling

  Revise input manager to check sources from a list of connected devices built on HID connect. Constructed as-is, not a slow polled list.
  Future: combos as a listed array via bitmask so any number of combos works.

Data streamer core

  Extend streamcompatabilitytable with external plugins and ext symbol linkings. Add an ext table for it.
  (rshell_streamdefs / pump skeleton exists; routing and CBOR storage sink still incomplete. See os_code/core/architectureGoal.md.)

Notes

hostusb/todo.txt also has: mass storage (SD over SPI or read USB drives, later) and rubber ducky.

Apps to add later (PROJECT_PLAN.md)

- Notifications inbox.
- Music control that is not just media keys.
- Maps or navigation (needs a data source).
- Camera (no sensor).
- App store UI over the oiria-index catalog.

---

## Foundation constraints (from SPEC_FOUNDATION.md)

Not new tasks. Kept so the checklist does not lose the rules.

Keep:

- dplbs states, in order: debug terminal, time, ULP, boot reason, emergency exit, light hardware, screen, table check, role resolve, medium, heavy, optional.
- Configs: rescue, default, product. Rescue is serial-only. Degraded never rescues.
- Device table: generated registry plus runtime status.
- Wake reason enum and priority. ULP force tag.

Do not:

- Do not add a second scheduler.
- Do not give apps a way to start a task the master does not know about.
- Do not make a missing optional device a rescue.

Kernel pieces apps need, as of that spec: boot state machine exists (rescue, default, product; role resolve is after table check). Device table exists (mutable runtime table; immutable registry is generated). Wake reason exists (enum and priority; apps cannot subscribe to a wake). App manager exists (starts registered apps; does not load from storage). Capability checks partial. Resource table missing. Performance mode missing. Unload partial.

Full text: [SPEC_FOUNDATION.md](SPEC_FOUNDATION.md).
