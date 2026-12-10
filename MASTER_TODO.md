# Master checklist

The event list is the hole. `wake_subscribe` resumes an app and leaves it up. Nothing can say "run this once on that wake, then sleep." `notification_process` is empty. `run_even_when_sleep` is stored and never read. `ulp_add_alarm_from_main` and `ulp_add_timer_from_main` log and return.

`wake_listen(name, reason, fn)` is the missing call. The function runs in the wake path and returns. It does not start a task and it does not wait. When the list is done, if nobody set `stay_awake`, the CPU sleeps. The ULP stays a clock. It already raises the reason. It does not learn the list.

`wake_subscribe` stays the other call. Use it when the app should come back and stay up. Do not use it for a fragment or a sample.

## The service

- [x] `wake_listen` / `wake_unlisten` beside `wake_sub`. Listeners run before the resume list, on every matching wake.
- [x] `wake_service_return` dispatches, then light-sleeps unless `wake_request_stay` or `force_wake`. It is not called from boot and not from the frame loop. Nothing enters the first sleep yet.
- [x] Listeners registered from `wake_services_init` at the end of dplbs optional.

## Who needs a listen

- [x] **LoRa send.** `yap_send` queues. The periodic listener arms one piece with `lora1262_send_arm` and does not spin. `DIO1` is a wake source only while a piece is in flight.
- [x] **LoRa receive.** The same kick calls `yap_poll` once.
- [x] **Notifications.** `notification_process` fires a stored note that asked to run during sleep, and beeps if it asked. Alarm and timer writes go to the ULP RTC fields when those symbols are linked.
- [x] **Buzzer.** That beep is `audio_tone`. It does not block.
- [x] **Heart rate.** One `max30102_wake_sample` on the periodic wake, skipped while a live session is running. The LED is shut down after the drain.
- [x] **Shake.** Logs the motion sample and beeps if it is moving. Does not resume an app.
- [x] **BLE heartbeat.** `ble_link_heartbeat` on the periodic wake. No-op while BT is compiled out.
- [x] **Charge beep.** The listener is in. `CHARGE_BEEP` is `GPIO_NUM_NC`, so it logs once and does nothing.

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
