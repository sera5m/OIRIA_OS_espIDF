#pragma once
/* An app names a wake reason. When that reason is seen, the kernel calls
   the resume hook with the app name. The hook is registered by rshell.
   This file does not start a task and does not know what an app is.
   A reason seen before any app exists is kept. A later subscribe to it
   delivers it once. */
#include "boot_mode_select.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*wake_resume_fn)(const char* app, wake_reason_t reason);

void wake_set_resume(wake_resume_fn fn);
/* ESP_OK, or ESP_ERR_NO_MEM if the list is full. Same app and reason again
   is ESP_OK. Requires the name to fit. */
esp_err_t wake_subscribe(const char* app, wake_reason_t reason);
void wake_unsubscribe(const char* app);
/* Records the wake and resumes every subscriber of the primary reason or
   of a bit in reasons. A null hook logs the name and does not drop the
   record. */
void wake_dispatch(const wake_check_t* why);
wake_check_t wake_last(void);
/* After light sleep returns. Reads the cause the same way boot does, then
   dispatches it. */
void wake_on_cpu_return(void);

#ifdef __cplusplus
}
#endif
