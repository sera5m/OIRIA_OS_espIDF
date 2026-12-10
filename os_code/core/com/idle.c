#include "idle.h"
#include "esp_timer.h"

static int64_t s_last;
static int s_primed;

void idle_note(void)
{
    s_last = esp_timer_get_time();
    s_primed = 1;
}

uint32_t idle_ms(void)
{
    if (!s_primed) {
        idle_note();
        return 0;
    }
    int64_t d = esp_timer_get_time() - s_last;
    if (d < 0) d = 0;
    return (uint32_t)(d / 1000);
}
