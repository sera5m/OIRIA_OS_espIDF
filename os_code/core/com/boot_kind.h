#pragma once
/* Why this boot happened. Periodic stays under the state machine.
   A periodic deep wake samples and sleeps again. It does not restore apps.
   Light sleep never reaches here as a reset. The return path uses the
   same enum so the two stays are one switch. */
#include "boot_mode_select.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BOOT_KIND_COLD = 0,
    BOOT_KIND_PERIODIC_DEEP,
    BOOT_KIND_PERIODIC_LIGHT,
    BOOT_KIND_NORMAL_DEEP,
    BOOT_KIND_NORMAL_LIGHT
} boot_kind_t;

/* Remember a running app across a hibernate. Eight names. */
void boot_note_app(const char* name);
void boot_forget_app(const char* name);

/* Deep sleep that should reopen those apps on a normal wake.
   Does not sleep. The caller enters deep sleep after this. */
void boot_mark_hibernate(void);
void boot_clear_hibernate(void);

/* from_light is 1 on the light-sleep return path, 0 on a reset.
   button_held turns a periodic wake into the normal kind. */
boot_kind_t boot_classify(int from_light, const wake_check_t* w, int button_held);
int boot_button_held(void);

/* The switch under the state machine.
   Periodic deep samples and deep-sleeps again. It does not return.
   Periodic light runs listeners only, unless the button is held.
   Normal deep and cold return so the caller can enter dplbs.
   Normal light dispatches apps and returns. */
boot_kind_t boot_on_wake(int from_light);

/* 1 only after a normal deep boot that was marked hibernate. */
int boot_wants_restore(void);
int boot_app_count(void);
const char* boot_app_name(int i);

const char* boot_kind_name(boot_kind_t k);

#ifdef __cplusplus
}
#endif
