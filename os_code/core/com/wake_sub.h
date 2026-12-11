#pragma once
/* An app names a wake reason. When that reason is seen, the kernel calls
   the resume hook with the app name. The hook is registered by rshell.
   This file does not start a task and does not know what an app is.
   A reason seen before any app exists is kept. A later subscribe to it
   delivers it once. */
#include "boot_mode_select.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*wake_resume_fn)(const char* app, wake_reason_t reason);
/* Runs in the wake path and returns. Must not start a task or block. */
typedef void (*wake_listen_fn)(wake_reason_t reason, void* user);

void wake_set_resume(wake_resume_fn fn);
esp_err_t wake_subscribe(const char* app, wake_reason_t reason);
void wake_unsubscribe(const char* app);
/* A service, not an app. Same name and reason replaces the previous listen.
   Fires on every matching wake, not once. */
esp_err_t wake_listen(const char* name, wake_reason_t reason, wake_listen_fn fn, void* user);
void wake_unlisten(const char* name);
/* A listener sets this when the CPU must stay up after the list. Cleared
   at the start of the next dispatch. force_wake on the reason also stays. */
void wake_request_stay(int on);
int wake_wants_sleep(void);
void wake_dispatch(const wake_check_t* why);
/* Listeners only. A periodic light wake uses this so apps are not resumed. */
void wake_dispatch_listeners(const wake_check_t* why);
wake_check_t wake_last(void);
/* Light sleep if nobody asked to stay and no radio is up.
   ESP_ERR_SLEEP_REJECT means a pin was already active. That resets the idle clock. */
esp_err_t wake_sleep_if_idle(void);
void wake_on_cpu_return(void);
/* Dispatch, then light-sleep if nobody asked to stay. Not used at boot. */
void wake_service_return(void);
void wake_after_light(void);

#ifdef __cplusplus
}
#endif
