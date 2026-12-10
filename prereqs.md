# OIRIA OS — Prerequisites for completing major systems

**Source documents reviewed:**  
MASTER_TODO.md, SPEC_FOUNDATION.md, ashtodo.md, BOARD_REVISION_TODO.md, styleguide.md, and the prior style-guide audit (OIRIA_style_audit_file_by_file.md).  

**Purpose:** Identify the hard prerequisites (architectural, interface, and sequencing) that must exist before a listed system can be considered complete. Completing a subsystem means every app can use it without knowing lower-layer implementation details (per style guide and MASTER_TODO framing).  

Missing features are not style violations; incomplete interfaces that higher layers already depend on are.  

---

## Cross-cutting architectural prerequisites

These block multiple systems. They come from the style guide’s layer direction and the confirmed violations in the prior audit.

1. **Stable abstraction boundaries**  
   - rShell (including streams) must not include driver headers (`rshell_pool.hpp` → `d_sdc.h`).  
   - Core communication (`remote_cmds.c`) must not include individual filesystem backend headers.  
   - Input middle layer must not include application-specific headers (`keymap.hpp` from RemoteKeyboard) or rShell internals beyond the public app-manager API.  
   **Blocks:** Streams/IPC, remote commands, input, capability enforcement, any future external app.

2. **Single authoritative boot state machine**  
   - `dplbs` is the intended owner. `Fboot` and duplicate `boot_role.c` must be reconciled (migrate remaining useful pieces, then quarantine).  
   **Blocks:** Power/sleep policy, wake subscription, reliable hardware registration order, multi-role behavior.

3. **Filesystem API as the only storage door**  
   - All higher layers (apps, rShell, remote commands, notifications that persist) go through one interface. Backend selection lives only in the filesystem manager.  
   **Blocks:** App loader, file viewer completeness, HR session persistence, any storage-backed pool.

4. **Capability and resource ownership that is enforced, not just declared**  
   - Every protected operation (GPIO, wireless, wake, SD, pools, pipes) checks the requesting app’s capabilities and records ownership in a resource table.  
   **Blocks:** External ELF apps, performance mode, safe unload, multi-app coexistence.

5. **Graphics primitives and clipping that actually draw**  
   - `fb_circle`, `fb_triangle`, `fb_ngon` must be implemented (or replaced by a non-logging fallback). Window clipping must be respected by widgets.  
   **Blocks:** Widget framework migration, any non-trivial UI, title-bar, arcs, sparklines.

---

## System-by-system prerequisites

### Window manager, graphics, and UI framework

**Complete when:** An app creates a window, draws into it, receives input only for its visible area, and a second app can do the same without knowing the panel.

**Hard prerequisites:**
- Implemented `fb_circle` / `fb_triangle` / `fb_ngon` (or equivalent non-stub path) in `hardware/drivers/lcd/fb/fb_draw.c`. (Done December 2026: midpoint circle, scanline triangle, n-gon fan; filled and outline.)
- Window clipping integrated so widgets cannot draw outside their window bounds.
- Hit-testing cache (visible-bounds, element hit, invalidation on layer/move/resize).
- Input path that delivers events only to the focused window (and hot-focus zones consume their events).
- Toolbar as a real `Window` subclass (eliminate free-function offsets).
- Title bar drawing that uses the window name.
- One application (recommended: Health) migrated to the widget tree as the integration test.

**Soft / later:**
- Additional fonts/icons, background patterns, msvg/nanosvg/WebP paths, DOM apply for second chip.

### Input system

**Complete when:** One path. Touch, encoder, on-screen keys, and phone packets are translated before the app sees them.

**Hard prerequisites:**
- Abstraction cleanup (no application headers, no direct driver includes from the processor).
- Separation of device polling from event routing (device manager owns ticks; processor only consumes the queue).
- Shared keymap moved to a reusable HID subsystem.
- Hit-testing available so touch can target windows and elements.
- On-screen keyboard as a privileged system window that owns its zone and emits key events (raw points discarded when `isUsingOnscreenHID`).
- Timing constants and WDT registration moved to config / proper error returns (no `ESP_ERROR_CHECK` outside boot).

### Storage and filesystem

**Complete when:** One API. Every supported format behind it. Unmount on eject. Apps never know the backend.

**Hard prerequisites:**
- Higher layers stop including backend headers (`remote_cmds.c`, any rShell storage path).
- Decision and implementation for the formats that are still incomplete (exFAT requires IDF `FF_FS_EXFAT`; LittleFS requires component; ext4 write requires vendored lwext4 + adapter — see ashtodo.md).
- USB host MSC or device-mode MSC if that is part of the claimed door (currently blocked on component + config).
- Resource table recording of SD/file ownership so unload can release it.

**Note:** Probe, FAT mount, and read-only inspection already exist. Write paths and higher-layer coupling are the gaps.

### Boot, power, sleep, and wake

**Complete when:** Light sleep works, idle policy is defined and implemented, an app can subscribe to a wake reason, and current draw is measured.

**Hard prerequisites:**
- `dplbs` is the single boot owner (`Fboot` reconciled).
- Resource table and wake subscription are in (`res_table`, `wake_sub`). Light sleep is still not entered by an idle policy, and current draw is not measured.
- Idle policy written down (timeout, wake sources: encoder, button, BMA, BLE, ULP).
- `light_sleep_enable` no longer forced false; early rescue and `/bootseq` verified after a sleep cycle.
- Shared-state contract between main CPU and ULP documented and synchronized (no silent zero defaults).

**Hardware note:** Fuel gauge (MAX17048), charge status pins, and battery sense are board-respin items (BOARD_REVISION_TODO.md / ashtodo.md). Firmware can stub or degrade until the next spin.

### App loader, ELF, and external applications

**Complete when:** You copy `app.elf` + `app.json` to `/sdcard/apps/<name>/`, pick it, and it draws a window. A bad file returns to the menu. Removing the directory removes the app.

**Hard prerequisites:**
- Stable filesystem door.
- Enforced capabilities + resource table (so start can be denied and unload is safe).
- Failure path that unloads without rebooting.
- Menu that queries the registry + install directory instead of hardcoding missing apps.
- Desktop builder (out of tree) that emits only symbols present in the host export list.

**Current state:** ELF load path exists; picker, install directory, and safe failure do not.

### rShell application framework and streams

**Complete when:** Capabilities are authoritative. Streams have clear ownership and lifetime. CBOR and routing are either finished or explicitly marked incomplete.

**Hard prerequisites:**
- Abstraction cleanup (no driver includes from rShell).
- Resource table recording of pools, pipes, and other claimed resources.
- Documented ownership: the app manager unregisters before destroy; no dangling pump pointers.
- Every protected operation goes through a check API.

### Notifications and ULP integration

**Hard prerequisites:**
- Shared-state synchronization contract (owning processor per field, typed indexes, error on invalid).
- ULP alarm/timer hooks either completed or clearly marked incomplete in the subsystem notes.
- Notification dispatch already integrated into the app manager; the remaining work is the wake path.

### Wireless link (BLE / remote commands)

**Hard prerequisites:**
- `CONFIG_BT_ENABLED` and advertise path.
- Remote command handlers use only the stable filesystem and other subsystem APIs (no backend includes).
- Shared command set between USB serial and BLE.

### Hardware drivers and registration

**Hard prerequisites:**
- Consistent interface per driver (study BMA400 and display drivers).
- Single source of truth for configuration (resolve duplicate `touchscreen_cfg.hpp`).
- Enum-indexed registration tables have `_Static_assert` count checks.
- Empty or header-only sketches (buzzermotor, secondary_cpu) either implemented or quarantined.

---

## Suggested sequencing (prerequisites first)

1. **Architectural boundaries** (abstraction cleanup, boot ownership, filesystem door).  
2. **Resource table + wake subscribe + capability enforcement**.  
3. **Graphics primitives + clipping + hit testing**.  
4. **Input path cleanup + on-screen keyboard**.  
5. **Light-sleep policy and measurement**.  
6. **App loader picker + safe failure**.  
7. **One application on the widget tree** (proves the stack).  
8. **Remaining apps, formats, and polish**.

This order matches the spirit of SPEC_FOUNDATION.md and the shared-pieces-first rule in MASTER_TODO.md while incorporating the concrete coupling issues found in the style audit.

---

## What is not a prerequisite for a minimal release

- Full DOM apply / second-chip puppeting.  
- Cyberpunk fonts, background patterns, WebP/SVG.  
- ext4 write or USB MSC (unless claimed in the release notes).  
- yapSys UI (the compose screen is still a stub). The send/receive backend is in: LoRa and an HTTP POST. CC1101 is refused.  
- Board respin items (fuel gauge, charge pins, etc.).

Document limitations clearly rather than leaving silent stubs.
