# Master checklist

The event list is the hole. `wake_subscribe` resumes an app and leaves it up. Nothing can say "run this once on that wake, then sleep." `notification_process` is empty. `run_even_when_sleep` is stored and never read. `ulp_add_alarm_from_main` and `ulp_add_timer_from_main` log and return.

`wake_listen(name, reason, fn)` is the missing call. The function runs in the wake path and returns. It does not start a task and it does not wait. When the list is done, if nobody set `stay_awake`, the CPU sleeps. The ULP stays a clock. It already raises the reason. It does not learn the list.

`wake_subscribe` stays the other call. Use it when the app should come back and stay up. Do not use it for a fragment or a sample.

## The service

- [ ] `wake_listen` / `wake_unlisten` beside `wake_sub`. Same wake reasons. A listener is a name and a function, not an app.
- [ ] `wake_dispatch` runs listeners first, then the resume list.
- [ ] After both lists, sleep unless `stay_awake` is set. Light sleep is still never entered. This is the path that enters it.
- [ ] A listener that blocks or creates a task is a bug.

## Who needs a listen

- [ ] **LoRa send.** One `Y1` fragment on `WAKE_REASON_PERIODIC` (the ULP's fifth-minute tick). Arm `DIO1`, start TX, sleep until the radio finishes. Do not spin in `lora1262_send`. Do not put the radio on the ULP.
- [ ] **LoRa receive.** The same tick calls `yap_poll` once. A finished frame goes to `yap_on_recv`. Then sleep.
- [ ] **Notifications.** Honor `run_even_when_sleep`. A posted alarm or timer is a listener, not a log line. `notification_process` becomes that dispatch, or it is deleted and the listen list is the only one.
- [ ] **Buzzer.** A notification that asks for a beep listens, calls `audio_tone`, and returns. Not a task.
- [ ] **ULP alarms and timers.** The bits already exist (`ULP_WAKE_ALARM`, `ULP_WAKE_TIMER`). The main-side functions those bits call are the stubs above.
- [ ] **Heart rate.** One `hr_live` sample on a periodic wake while the health app is not open. The app, when it is open, still reads the samples. It does not have to be the thing that takes them.
- [ ] **Shake.** `WAKE_REASON_SENSOR_PING` can listen (record the hit, maybe beep) without resuming an app. Resuming the app stays `wake_subscribe`.
- [ ] **BLE heartbeat.** `ble_link` already wants a notify and a long interval, and the timer only runs while the CPU is awake. The heartbeat is a listener on the periodic wake. The link stays compiled out until `CONFIG_BT_ENABLED`.
- [ ] **Charge beep.** `CHARGE_BEEP` is `GPIO_NUM_NC` and the status pins are not routed. A listener is the firmware half. It waits on the board spin. Do not pretend the pin exists.

## Not a listen

These wake the chip, but they mean "stay up," which is already `wake_subscribe`.

- Button and encoder. Input has to keep running.
- An app opened from the menu, or by a shake the user wanted to answer.
- HTTP yap. That is a send while already awake. It is not a sleep event.
- CC1101. No driver. A listen on `COMM_SUBG` would fire into `ESP_ERR_NOT_SUPPORTED`.

## Still blocking a real boot

Not event work. Still open, in this order.

- [ ] Idle policy is the sleep half of the list above. No timeout, no measured current.
- [ ] Loader: scan `/sdcard/apps/<name>/`, read `app.json`, call `app_load_orp`. A bad file unloads and returns to the menu.
- [ ] One door. `on_syscall` is never called. The VM has its own opcodes. A GPIO write that skips `claim_gpio` still works.
- [ ] ST7789 probe is a stub that returns not-found on a critical row, so a probe pass can enter rescue. First hardware run has not happened.
