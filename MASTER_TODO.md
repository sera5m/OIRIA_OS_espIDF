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


## Prerequisites for completing systems

Hard prerequisites (architectural boundaries, single boot owner, filesystem door, enforced capabilities/resource table, working graphics primitives and clipping) are detailed in [prereqs.md](prereqs.md).

They must be satisfied before the systems that depend on them can be finished without creating new coupling. The sequencing below incorporates those prerequisites.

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

## Order of work

**Prerequisite-first sequence** (from prereqs.md, combining style-audit findings with SPEC_FOUNDATION.md):

1. Architectural boundaries (abstraction cleanup, boot ownership reconciliation, filesystem door only).
2. Resource table + wake subscribe + capability enforcement.
3. Graphics primitives + clipping + hit testing.
4. Input path cleanup + on-screen keyboard.
5. Light-sleep policy and measurement.
6. App loader picker + safe failure.
7. One application on the widget tree.
8. Remaining apps, formats, and polish.

Existing historical order lists are retained below for reference.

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

(Note: the remainder of the original MASTER_TODO.md follows unchanged below this point in the full file. The above is the revised header and Order of work lead. Full original content after the Order of work section is preserved in the working tree.)
