/* Host test for the resource table and wake subscribe.
   cc -std=gnu11 -Wall -Wextra -I hardware/drivers/lcd/fb/host_test/stubs -I.
      os_code/core/com/host_test/test_wake_res.c
      os_code/core/com/res_table.c os_code/core/com/wake_sub.c
      -o /tmp/wake_res_test && /tmp/wake_res_test
*/
#include "os_code/core/com/res_table.h"
#include "os_code/core/com/wake_sub.h"
#include <stdio.h>
#include <string.h>

int host_log_errors;

static int fails;
static int resumed;
static char resumed_name[32];
static wake_reason_t resumed_reason;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "fail %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

const char* wake_reason_name(wake_reason_t r)
{
    return r == WAKE_REASON_SENSOR_PING ? "shake" :
           r == WAKE_REASON_TIMER ? "timer" : "other";
}

static wake_check_t scripted;

wake_check_t boot_check_why_awake(void)
{
    return scripted;
}

static void on_resume(const char* app, wake_reason_t reason)
{
    resumed++;
    snprintf(resumed_name, sizeof(resumed_name), "%s", app);
    resumed_reason = reason;
}

int main(void)
{
    char owner[24];
    char dump[256];
    wake_check_t w;

    CHECK(res_claim("alpha", RES_GPIO, 4) == ESP_OK);
    CHECK(res_claim("alpha", RES_GPIO, 4) == ESP_OK);
    CHECK(res_claim("beta", RES_GPIO, 4) == ESP_ERR_INVALID_STATE);
    CHECK(res_owner(RES_GPIO, 4, owner, sizeof(owner)) == 1);
    CHECK(strcmp(owner, "alpha") == 0);
    CHECK(res_claim("beta", RES_GPIO, 5) == ESP_OK);
    CHECK(res_claim("alpha", RES_WIRELESS, 0) == ESP_OK);
    CHECK(res_claim("beta", RES_WIRELESS, 0) == ESP_ERR_INVALID_STATE);
    CHECK(res_claim("alpha", RES_POOL, 1) == ESP_OK);
    CHECK(res_claim("beta", RES_POOL, 1) == ESP_OK);
    CHECK(res_dump(dump, sizeof(dump)) == 5);
    res_release_app("alpha");
    CHECK(res_owner(RES_GPIO, 4, owner, sizeof(owner)) == 0);
    res_release("beta", RES_GPIO, 5);
    CHECK(res_owner(RES_GPIO, 4, owner, sizeof(owner)) == 0);
    CHECK(res_claim("beta", RES_SD, 0) == ESP_OK);
    CHECK(res_claim("alpha", RES_SD, 0) == ESP_OK);
    res_release("beta", RES_SD, 0);
    CHECK(res_owner(RES_SD, 0, owner, sizeof(owner)) == 1);
    CHECK(strcmp(owner, "alpha") == 0);
    CHECK(res_claim(NULL, RES_GPIO, 1) == ESP_ERR_INVALID_ARG);

    wake_set_resume(on_resume);
    memset(&w, 0, sizeof(w));
    w.primary = WAKE_REASON_SENSOR_PING;
    w.reasons = WAKE_MSG_SHAKE;
    wake_dispatch(&w);
    CHECK(resumed == 0);

    CHECK(wake_subscribe("alpha", WAKE_REASON_SENSOR_PING) == ESP_OK);
    CHECK(resumed == 1 && strcmp(resumed_name, "alpha") == 0);
    CHECK(resumed_reason == WAKE_REASON_SENSOR_PING);
    CHECK(wake_subscribe("alpha", WAKE_REASON_SENSOR_PING) == ESP_OK);
    CHECK(resumed == 1);

    resumed = 0;
    w.primary = WAKE_REASON_TIMER;
    w.reasons = WAKE_MSG_TIMER;
    wake_dispatch(&w);
    CHECK(resumed == 0);
    CHECK(wake_subscribe("beta", WAKE_REASON_TIMER) == ESP_OK);
    CHECK(resumed == 1 && strcmp(resumed_name, "beta") == 0);

    resumed = 0;
    wake_unsubscribe("beta");
    wake_dispatch(&w);
    CHECK(resumed == 0);

    scripted = w;
    wake_on_cpu_return();
    CHECK(resumed == 0);
    CHECK(wake_subscribe("beta", WAKE_REASON_TIMER) == ESP_OK);
    CHECK(resumed == 1);

    CHECK(wake_subscribe(NULL, WAKE_REASON_TIMER) == ESP_ERR_INVALID_ARG);
    CHECK(wake_subscribe("x", WAKE_REASON_UNKNOWN) == ESP_ERR_INVALID_ARG);

    {
        static int heard;
        static wake_reason_t heard_why;
        void on_lsn(wake_reason_t why, void* user) {
            (void)user;
            heard++;
            heard_why = why;
        }
        heard = 0;
        CHECK(wake_listen("tick", WAKE_REASON_TIMER, on_lsn, 0) == ESP_OK);
        w.primary = WAKE_REASON_TIMER;
        w.reasons = WAKE_MSG_TIMER;
        wake_dispatch(&w);
        CHECK(heard == 1 && heard_why == WAKE_REASON_TIMER);
        wake_unlisten("tick");
        wake_dispatch(&w);
        CHECK(heard == 1);
        CHECK(wake_listen(0, WAKE_REASON_TIMER, on_lsn, 0) == ESP_ERR_INVALID_ARG);
    }

    if (fails) {
        fprintf(stderr, "%d failed\n", fails);
        return 1;
    }
    printf("wake/res checks passed\n");
    return 0;
}
