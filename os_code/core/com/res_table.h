#pragma once
/* What each running app holds. The app manager records a row on claim and
   drops that app's rows on stop. GPIO and wireless are exclusive: a second
   app is refused. Pools and pipes are recorded, not exclusive.
   The kernel does not own the objects. It only records the name. */
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RES_POOL = 1,
    RES_PIPE,
    RES_GPIO,       /* id is the pin. exclusive */
    RES_WIRELESS,   /* id 0. exclusive */
    RES_SD,         /* id 0. recorded, not exclusive */
    RES_WAKE        /* id is wake_reason_t. not exclusive */
} res_kind_t;

/* ESP_OK, or ESP_ERR_INVALID_STATE if an exclusive row is held by someone
   else, or ESP_ERR_NO_MEM if the table is full. The same app claiming the
   same row again is ESP_OK. */
esp_err_t res_claim(const char* app, res_kind_t kind, int id);
void res_release_app(const char* app);
/* Drop one row. Other rows for the same name stay. */
void res_release(const char* app, res_kind_t kind, int id);
/* 1 and the owner's name if an exclusive row is held. 0 if free. */
int res_owner(res_kind_t kind, int id, char* name, size_t n);
/* Writes one line per row into out. Returns the number of rows. */
int res_dump(char* out, size_t n);

#ifdef __cplusplus
}
#endif
