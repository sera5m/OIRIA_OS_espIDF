#pragma once
#include <stdint.h>
/* Last touch, key, or encoder event. The menu idle clock reads this. */
void idle_note(void);
/* Milliseconds since the last note. The first call notes "now" and returns 0. */
uint32_t idle_ms(void);
