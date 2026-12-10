# Master checklist

This file was one line, `PLACEHOLDER_FULL_CONTENT_WILL_BE_REPLACED`, from the first commit that added it. The event list below was written into that line. Nothing else was deleted from git, because nothing else was in this file.

The rest of the project list was already in other files. Those are the source. This page is the index, then the items that are still open, then the event work.

| File | What it holds |
|---|---|
| [prereqs.md](prereqs.md) | What has to exist before a system counts as done. Boundaries, boot, filesystem door, loader, input, wireless. |
| [SPEC_FOUNDATION.md](SPEC_FOUNDATION.md) | Drivers, kernel pieces, loader, and the order of work. |
| [ashtodo.md](ashtodo.md) | Things only you can do: exFAT, LittleFS, ext4 write, USB MSC, the first panel run, sdkconfig. |
| [BOARD_REVISION_TODO.md](BOARD_REVISION_TODO.md) | The next board: battery sense, charge pins, USB-C flip, temp sensor, protection, expansion port. |
| [assetfinderlocations.md](assetfinderlocations.md) | Where to get fonts and icons. Not a task list. |

## Still open, from those files

### Boundaries

- [ ] rShell does not include driver headers. `remote_cmds.c` does not include filesystem backends. Input does not include an app header.
- [ ] One storage door. Apps, rShell, and remote commands go through the filesystem manager. The backend stays inside it.
- [ ] One claim door. `on_syscall` is never called. The VM has its own opcodes. A GPIO write that skips `claim_gpio` still works.

### Boot, sleep, power

- [ ] Idle policy: the rule is decided (menu, 5 minutes, no touch, no encoder, no stay request). `wake_service_return` is not wired to the menu. `light_sleep_enable` is still forced off. Current is not measured.
- [ ] `Fboot` stays the toolbox. `dplbs` stays the checklist. Do not split them. Do reconcile the duplicate `boot_role.c`.
- [ ] Fuel gauge, charge-status pins, and battery sense are a board spin. See `BOARD_REVISION_TODO.md`. Firmware does not invent the pins.

### Apps

- [ ] Loader: scan `/sdcard/apps/<name>/`, read `app.json`, call `app_load_orp`. A bad file unloads and returns to the menu. The apps themselves are in `_deprecated`.
- [ ] Menu reads the install directory. It does not hardcode a missing app.
- [ ] Streams: the app manager drops a pipe before the app is destroyed. Pools and pipes are rows in the resource table.

### Display and input

- [ ] ST7789 probe is a stub that returns not-found on a critical row, so a probe pass can enter rescue. The first hardware run has not happened (`ashtodo.md`).
- [ ] Hit-testing and the widget tree exist. One shipping app on that tree does not. Health is in `_deprecated`.
- [ ] Toolbar is a window. Title bar uses the window name. Confirm that on the panel, not only on the desktop renderer.

### Radios and files

- [ ] BLE is written and compiled out (`CONFIG_BT_ENABLED`). Replies from `remote_handle_line` still go to the UART, not back out the notify.
- [ ] LoRa shares the microSD SPI (SPI2: MOSI 15, MISO 16, SCK 17). `LORA_CS`, `LORA_RST`, `LORA_BUSY`, and `LORA_DIO1` in `wiring.h` are GPIO 10–13, which are the panel. Those four numbers are unnamed. Do not arm `DIO1` on GPIO 13.
- [ ] CC1101 has no driver. `SPI_CS_RADIO` is commented out.
- [ ] exFAT, LittleFS, ext4 write, and USB mass storage are decisions in `ashtodo.md`. FAT already mounts.
- [ ] yapSys sends and receives. The compose screen is still the empty stub.

### Not required to leave experimental

Full DOM for a second chip. More fonts. ext4 write. USB MSC. A yap compose window. The board respin.

## Event listen

`wake_subscribe` resumes an app and leaves it up. `wake_listen` runs a function and returns. Listeners run first. `wake_service_return` sleeps afterward unless `wake_request_stay` or `force_wake` is set. Boot does not call it. The frame loop does not call it.

### The service

- [x] `wake_listen` / `wake_unlisten` beside `wake_sub`.
- [x] `wake_service_return` dispatches, then light-sleeps unless someone asked to stay. Nothing enters the first sleep yet.
- [x] Listeners registered from `wake_services_init` at the end of dplbs optional.

### Who listens

- [x] **LoRa send.** `yap_send` queues. The periodic listener arms one piece and does not spin. `DIO1` is not a wake source until its pin is a real GPIO, not the panel.
- [x] **LoRa receive.** The same kick calls `yap_poll` once.
- [x] **Notifications.** A stored note that asked to run during sleep fires here, and beeps if it asked. Alarm and timer writes go to the ULP fields when those symbols are linked.
- [x] **Buzzer.** That beep is `audio_tone`. It does not block.
- [x] **Heart rate.** One sample on the periodic wake, skipped while a live session is running. The LED is shut down after the drain.
- [x] **Shake.** Logs the motion sample and beeps if it is moving. Does not resume an app.
- [x] **BLE heartbeat.** No-op while BT is compiled out.
- [x] **Charge beep.** The listener is in. The pin is `GPIO_NUM_NC`, so it logs once.

These stay on `wake_subscribe`, not `wake_listen`: button, encoder, and an app the user opened. HTTP yap is not a sleep event. CC1101 is not a listener until a driver exists.
